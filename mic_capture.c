// mic_capture.c — minimal macOS microphone capture via AudioQueue.
//
// Records mono float32 frames from the default input device into a caller-owned
// buffer. The wait loop polls for an Enter keypress so the caller can stop early;
// otherwise recording runs until the buffer is full.
//
// GUI callers use mic_stop_clear()/mic_stop_request() for push-to-talk: clear on
// press, request on release. mic_quit() unblocks any in-flight recording when the
// app is shutting down; it is never cleared, so it cannot race with a clear.

#include <AudioToolbox/AudioToolbox.h>
#include <sys/select.h>
#include <unistd.h>
#include <string.h>
#include <time.h>
#include <math.h>

typedef struct {
    float *buf;
    unsigned long long capacity;
    unsigned bytes_per_frame;
    volatile unsigned long long filled;
    volatile int done;
    double sample_rate; // needed by the Goertzel band analysis in the callback
} MicState;

// Set by mic_stop_request() (push-to-talk release) and mic_quit() (app shutdown).
// mic_stop_clear() resets the stop flag before a new recording starts; the quit
// flag is never cleared. mic_record polls both in its wait loop.
static volatile int g_mic_stop = 0;
static volatile int g_mic_quit = 0;

// Real-time input level (RMS of the most recent audio buffer), written by the
// AudioQueue callback thread and read by mic_level() on the UI thread. A plain
// volatile float is fine here: the GUI only needs an approximate, slightly-stale
// value to drive its audio-reactive blob, so no locking is required.
static volatile float g_mic_level = 0.0f;

// Real-time spectral band energies [low, mid, high] of the most recent buffer,
// written by the callback and read by mic_band() on the UI thread. Same loose
// thread-safety reasoning as g_mic_level.
static volatile float g_mic_band[3] = {0.0f, 0.0f, 0.0f};

// Estimated fundamental frequency (F0, Hz) of the most recent buffer, or 0 when
// the signal is unvoiced. Drives the blob's rotation. Written by the callback.
static volatile float g_mic_pitch = 0.0f;

// Decaying onset envelope (0..1): spikes to 1 when the level jumps above its
// running average, then decays each callback. Drives the blob's "pop" bounce.
static volatile float g_mic_onset = 0.0f;

// Callback-local running average of the level, used as the baseline for onset
// detection. Only the (serial) AudioQueue callback touches this, so no locking.
static float g_energy_avg = 0.0f;

void mic_stop_clear(void) { g_mic_stop = 0; }
void mic_stop_request(void) { g_mic_stop = 1; }
void mic_quit(void) { g_mic_quit = 1; }

// Current microphone input level (RMS, roughly 0..1 for typical voice). Read by
// the GUI while recording to animate the blob; safe to call from any thread.
float mic_level(void) { return g_mic_level; }

// Spectral band energy (0=low, 1=mid, 2=high) of the most recent buffer. Read by
// the GUI while recording to shape the blob's dance by frequency; safe to call
// from any thread. Returns 0 for an out-of-range index.
float mic_band(int index) {
    if (index < 0 || index > 2) return 0.0f;
    return g_mic_band[index];
}

// Estimated pitch (F0, Hz) of the most recent buffer, or 0 when unvoiced. Read by
// the GUI to rotate the blob with the voice's pitch; safe to call from any thread.
float mic_pitch(void) { return g_mic_pitch; }

// Decaying onset envelope (0..1) of the most recent buffer. Read by the GUI to
// "pop" the blob on syllable attacks; safe to call from any thread.
float mic_onset(void) { return g_mic_onset; }

// Goertzel algorithm: magnitude of the signal's energy at frequency `f` (Hz).
// Cheaper than a full FFT when only a handful of frequencies are needed, which
// is exactly the case for a few voice band energies.
static float goertzel_mag(const float *x, unsigned n, double sr, float f) {
    float coeff = (float)(2.0 * cos(2.0 * 3.14159265358979323846 * (double)f / sr));
    float s1 = 0.0f, s2 = 0.0f;
    for (unsigned i = 0; i < n; i++) {
        float s0 = x[i] + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return sqrtf(s1 * s1 + s2 * s2 - coeff * s1 * s2);
}

// Estimate the fundamental frequency (F0, Hz) by autocorrelation, or 0 when the
// signal is too quiet or not clearly periodic (unvoiced / noise). Uses at most
// ~34 ms of signal — enough to resolve ~80 Hz — to keep the real-time callback
// cheap. The peak must reach a clear fraction of the mean square to be trusted.
static float estimate_pitch(const float *x, unsigned n, double sr) {
    unsigned win = n < 1500u ? n : 1500u;
    if (win < 256 || sr <= 0.0) return 0.0f;
    int min_lag = (int)(sr / 400.0);   // 400 Hz ceiling
    int max_lag = (int)(sr / 80.0);    // 80 Hz floor
    if (min_lag < 1) min_lag = 1;
    if (max_lag >= (int)win) max_lag = (int)win - 1;
    if (max_lag <= min_lag) return 0.0f;
    double ms = 0.0;
    for (unsigned i = 0; i < win; i++) ms += (double)x[i] * (double)x[i];
    ms /= (double)win;
    if (ms < 1e-6) return 0.0f;  // silence
    float best = 0.0f;
    int best_lag = 0;
    for (int lag = min_lag; lag <= max_lag; lag++) {
        float corr = 0.0f;
        unsigned count = win - (unsigned)lag;
        for (unsigned i = 0; i < count; i++) corr += x[i] * x[i + (unsigned)lag];
        corr /= (float)count;  // normalize so short overlaps aren't favored
        if (corr > best) { best = corr; best_lag = lag; }
    }
    if (best_lag == 0 || (double)best < ms * 0.30) return 0.0f;  // not periodic enough
    return (float)(sr / (double)best_lag);
}

static void mic_input_cb(void *in_user_data, AudioQueueRef in_aq, AudioQueueBufferRef in_buffer,
                         const AudioTimeStamp *in_start_time, UInt32 in_num_packets,
                         const AudioStreamPacketDescription *in_packet_descs) {
    (void)in_start_time;
    (void)in_packet_descs;
    MicState *st = (MicState *)in_user_data;
    unsigned long long frames = (unsigned long long)in_num_packets;
    // Real-time input level for the GUI's audio-reactive blob: RMS of this buffer.
    if (frames > 0) {
        const float *samples = (const float *)in_buffer->mAudioData;
        double sum_sq = 0.0;
        for (unsigned long long i = 0; i < frames; i++) {
            double s = (double)samples[i];
            sum_sq += s * s;
        }
        g_mic_level = (float)sqrt(sum_sq / (double)frames);
        // Spectral band energies (low/mid/high) via Goertzel, each averaged over
        // two frequencies so a band is a small range rather than a single tone.
        double sr = st->sample_rate;
        if (sr > 0.0) {
            unsigned n = (unsigned)frames;
            float lo = (goertzel_mag(samples, n, sr, 150.0f) + goertzel_mag(samples, n, sr, 250.0f)) * 0.5f;
            float mid = (goertzel_mag(samples, n, sr, 700.0f) + goertzel_mag(samples, n, sr, 1200.0f)) * 0.5f;
            float hi = (goertzel_mag(samples, n, sr, 3000.0f) + goertzel_mag(samples, n, sr, 5000.0f)) * 0.5f;
            g_mic_band[0] = lo;
            g_mic_band[1] = mid;
            g_mic_band[2] = hi;
        }
        // Pitch (F0) for the blob's rotation; 0 when the signal is unvoiced.
        g_mic_pitch = estimate_pitch(samples, (unsigned)frames, st->sample_rate);
        // Onset envelope: spike when the level jumps above its running average,
        // then decay — gives the blob a rhythmic bounce on syllable attacks.
        g_energy_avg = g_energy_avg * 0.92f + g_mic_level * 0.08f;
        if (g_mic_level > g_energy_avg * 1.8f && g_mic_level > 0.02f) {
            g_mic_onset = 1.0f;
        } else {
            g_mic_onset *= 0.75f;
        }
    }
    if (st->filled + frames <= st->capacity) {
        memcpy(st->buf + st->filled, in_buffer->mAudioData, (size_t)(frames * st->bytes_per_frame));
        st->filled += frames;
        if (st->filled >= st->capacity) {
            st->done = 1;
        }
    } else {
        // This buffer would overflow: keep the part that fits, then stop.
        unsigned long long room = st->capacity - st->filled;
        memcpy(st->buf + st->filled, in_buffer->mAudioData, (size_t)(room * st->bytes_per_frame));
        st->filled += room;
        st->done = 1;
    }
    (void)AudioQueueEnqueueBuffer(in_aq, in_buffer, 0, NULL);
}

static int enter_pressed(void) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(0, &fds);
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 50000;
    int r = select(1, &fds, NULL, NULL, &tv);
    if (r > 0) {
        char c;
        ssize_t n = read(0, &c, 1);
        if (n > 0 && (c == '\n' || c == '\r')) return 1;
    }
    return 0;
}

// Records up to `len` mono float32 frames from the default input device at
// `sample_rate` Hz. When `stop_on_enter` is nonzero the call returns early as
// soon as the user presses Enter. Returns the number of frames recorded, or a
// negative OSStatus when the input queue could not run.
long long mic_record(float *buf, unsigned long long len, double sample_rate, int stop_on_enter) {
    if (buf == NULL || len == 0 || sample_rate <= 0.0) return -1;

    g_mic_level = 0.0f; // start each take from silence so the blob begins calm
    g_mic_band[0] = 0.0f;
    g_mic_band[1] = 0.0f;
    g_mic_band[2] = 0.0f;
    g_mic_pitch = 0.0f;
    g_mic_onset = 0.0f;
    g_energy_avg = 0.0f;

    MicState st;
    st.buf = buf;
    st.capacity = len;
    st.bytes_per_frame = 4; // float32 mono, as requested below
    st.filled = 0;
    st.done = 0;
    st.sample_rate = sample_rate;

    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    asbd.mSampleRate = sample_rate;
    asbd.mFormatID = kAudioFormatLinearPCM;
    asbd.mFormatFlags = kLinearPCMFormatFlagIsFloat | kLinearPCMFormatFlagIsPacked;
    asbd.mBytesPerPacket = 4;
    asbd.mFramesPerPacket = 1;
    asbd.mBytesPerFrame = 4;
    asbd.mChannelsPerFrame = 1;
    asbd.mBitsPerChannel = 32;

    AudioQueueRef aq = NULL;
    OSStatus err = AudioQueueNewInput(&asbd, mic_input_cb, &st, NULL, NULL, 0, &aq);
    if (err != noErr) return (long long)err;

    const UInt32 k_num_buffers = 3;
    UInt32 buffer_frames = (UInt32)(sample_rate * 0.05); // 50 ms per buffer
    AudioQueueBufferRef buffers[3];
    for (UInt32 i = 0; i < k_num_buffers; i++) {
        err = AudioQueueAllocateBuffer(aq, buffer_frames * 4, &buffers[i]);
        if (err != noErr) { AudioQueueDispose(aq, true); return (long long)err; }
        err = AudioQueueEnqueueBuffer(aq, buffers[i], 0, NULL);
        if (err != noErr) { AudioQueueDispose(aq, true); return (long long)err; }
    }

    err = AudioQueueStart(aq, NULL);
    if (err != noErr) { AudioQueueDispose(aq, true); return (long long)err; }

    // Track real elapsed time: each iteration also blocks up to 50 ms in select().
    struct timespec t_start, t_now;
    clock_gettime(CLOCK_MONOTONIC, &t_start);
    double max_wait_s = (double)len / sample_rate + 10.0;
    while (!st.done) {
        if (g_mic_stop || g_mic_quit) break;
        if (stop_on_enter && enter_pressed()) break;
        clock_gettime(CLOCK_MONOTONIC, &t_now);
        double elapsed = (double)(t_now.tv_sec - t_start.tv_sec)
                       + (double)(t_now.tv_nsec - t_start.tv_nsec) / 1e9;
        if (elapsed >= max_wait_s) break;
        usleep(20000);
    }

    AudioQueueStop(aq, true);
    AudioQueueDispose(aq, true);
    return (long long)st.filled;
}