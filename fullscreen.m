#include <AppKit/AppKit.h>

/// Returns 1 when the app's key window is in native macOS full screen
/// (NSWindowStyleMaskFullScreen), 0 otherwise. The Blood engine's fullscreen
/// command is a blind toggle and exposes no state query, so the GUI asks
/// AppKit directly before exiting. Must be called on the main thread.
uint64_t robot_is_fullscreen(void) {
    @autoreleasepool {
        NSWindow *w = [NSApp keyWindow];
        if (!w) return 0;
        return ((w.styleMask & NSWindowStyleMaskFullScreen) != 0) ? 1 : 0;
    }
}