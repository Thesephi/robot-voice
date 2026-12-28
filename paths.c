// paths.c — executable path helper (macOS only).
//
// Resolves the directory containing the running executable so callers can place
// output files next to the binary instead of relative to the (unpredictable)
// working directory.

#include <mach-o/dyld.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

// Writes the absolute directory containing the running executable into `buf`
// (NUL-terminated). Returns the number of bytes written (excluding the NUL),
// or 0 on failure. `buf_len` must be at least PATH_MAX.
long long robot_exe_dir(unsigned char *buf, unsigned long long buf_len) {
    if (buf == NULL || buf_len < PATH_MAX) return 0;

    char path[PATH_MAX];
    uint32_t size = (uint32_t)sizeof(path);
    if (_NSGetExecutablePath(path, &size) != 0) return 0;

    // Resolve symlinks so the directory is canonical; fall back to the raw path.
    char *resolved = realpath(path, NULL);
    const char *src = (resolved != NULL) ? resolved : path;

    // Copy into a scratch buffer so we can truncate at the last '/'.
    size_t src_len = strlen(src);
    if (src_len + 1 > PATH_MAX) { free(resolved); return 0; }
    char tmp[PATH_MAX];
    memcpy(tmp, src, src_len + 1);

    char *slash = strrchr(tmp, '/');
    if (slash == NULL) { free(resolved); return 0; }

    size_t dir_len;
    if (slash == tmp) {
        // Executable sits at the filesystem root; its directory is "/".
        if (buf_len < 2) { free(resolved); return 0; }
        buf[0] = '/';
        buf[1] = '\0';
        dir_len = 1;
    } else {
        *slash = '\0';
        dir_len = (size_t)(slash - tmp);

        // Running from inside a .app bundle (…/Foo.app/Contents/MacOS)? Return the
        // bundle's parent directory so output files land next to the .app instead
        // of inside it.
        static const char suffix[] = "/Contents/MacOS";
        size_t suffix_len = sizeof(suffix) - 1;
        if (dir_len > suffix_len &&
            memcmp(tmp + dir_len - suffix_len, suffix, suffix_len) == 0) {
            dir_len -= suffix_len;              // …/Foo.app
            tmp[dir_len] = '\0';
            char *bundle_slash = strrchr(tmp, '/');
            if (bundle_slash == NULL) {
                dir_len = 0;
            } else if (bundle_slash == tmp) {
                free(resolved);                 // .app at filesystem root; parent is "/"
                if (buf_len < 2) return 0;
                buf[0] = '/';
                buf[1] = '\0';
                return 1;
            } else {
                dir_len = (size_t)(bundle_slash - tmp);
                tmp[dir_len] = '\0';
            }
        }

        if (dir_len + 1 > buf_len) { free(resolved); return 0; }
        memcpy(buf, tmp, dir_len + 1);
    }

    free(resolved);
    return (long long)dir_len;
}