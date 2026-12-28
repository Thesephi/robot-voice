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

typedef struct {
    float *buf;
    unsigned long long capacity;
    unsigned bytes_per_frame;
    volatile unsigned long long filled;
    volatile int done;
} MicState;

// Set by mic_stop_request() (push-to-talk release) and mic_quit() (app shutdown).
// mic_stop_clear() resets the stop flag before a new recording starts; the quit
// flag is never cleared. mic_record polls both in its wait loop.
static volatile int g_mic_stop = 0;
static volatile int g_mic_quit = 0;

void mic_stop_clear(void) { g_mic_stop = 0; }
void mic_stop_request(void) { g_mic_stop = 1; }
void mic_quit(void) { g_mic_quit = 1; }

static void mic_input_cb(void *in_user_data, AudioQueueRef in_aq, AudioQueueBufferRef in_buffer,
                         const AudioTimeStamp *in_start_time, UInt32 in_num_packets,
                         const AudioStreamPacketDescription *in_packet_descs) {
    (void)in_start_time;
    (void)in_packet_descs;
    MicState *st = (MicState *)in_user_data;
    unsigned long long frames = (unsigned long long)in_num_packets;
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

    MicState st;
    st.buf = buf;
    st.capacity = len;
    st.bytes_per_frame = 4; // float32 mono, as requested below
    st.filled = 0;
    st.done = 0;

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