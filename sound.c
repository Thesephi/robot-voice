// sound.c — short confirmation sound for the GUI's success phase.
//
// Plays an embedded CC0 sound (Kenney "Interface Sounds" confirmation_001)
// through AudioServices. The WAV bytes live in sound_data.h; on first play they
// are written to a private temp file so AudioServices can load them, and the
// resulting SystemSoundID is cached for later plays. Playback is asynchronous,
// so the call never blocks the UI thread. Any failure degrades to a silent
// no-op.

#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "sound_data.h"

static SystemSoundID g_tick_sound = 0;

// Writes the embedded WAV to a fresh temp file and returns its path (malloc'd),
// or NULL on failure. mkstemp creates the file uniquely with owner-only
// permissions; it is then renamed with a .wav extension so AudioServices
// recognises the format. The file is left on disk for the process lifetime —
// it is tiny and /tmp is cleared at reboot.
static char *write_temp_wav(void) {
    char tmpl[] = "/tmp/robot_voice_tick_XXXXXX";
    int fd = mkstemp(tmpl);
    if (fd < 0) return NULL;
    size_t off = 0;
    while (off < robot_tick_wav_len) {
        ssize_t n = write(fd, robot_tick_wav + off, robot_tick_wav_len - off);
        if (n <= 0) { close(fd); unlink(tmpl); return NULL; }
        off += (size_t)n;
    }
    close(fd);

    size_t cap = strlen(tmpl) + 8;
    char *path = malloc(cap);
    if (path == NULL) { unlink(tmpl); return NULL; }
    snprintf(path, cap, "%s.wav", tmpl);
    if (rename(tmpl, path) != 0) { free(path); unlink(tmpl); return NULL; }
    return path;
}

void robot_play_tick(void) {
    if (g_tick_sound != 0) {
        AudioServicesPlaySystemSound(g_tick_sound);
        return;
    }
    char *path = write_temp_wav();
    if (path == NULL) return;

    CFStringRef cf_path = CFStringCreateWithCString(kCFAllocatorDefault, path, kCFStringEncodingUTF8);
    if (cf_path == NULL) { free(path); return; }
    CFURLRef url = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, cf_path, kCFURLPOSIXPathStyle, false);
    CFRelease(cf_path);
    if (url == NULL) { free(path); return; }

    OSStatus err = AudioServicesCreateSystemSoundID(url, &g_tick_sound);
    CFRelease(url);
    if (err != noErr) {
        g_tick_sound = 0;
        unlink(path);
        free(path);
        return;
    }
    free(path);
    AudioServicesPlaySystemSound(g_tick_sound);
}