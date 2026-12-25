/* Force-included for music_linux.c: its Linux library names become the names
   of Homebrew's FFmpeg. HALO2_PORT_SOUND_MUSIC_LIBRARY still passes as is. */
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

static inline void *port_music_dlopen(const char *name, int mode)
{
    static const char linux_name[] = "libavcodec.so.";
    if (strncmp(name, linux_name, sizeof(linux_name) - 1))
        return dlopen(name, mode);
    static const char *const folders[] = {"/opt/homebrew/opt/ffmpeg/lib/", ""};
    void *found = NULL;
    for (unsigned i = 0; !found && i < 2; ++i) {
        char path[256];
        snprintf(path, sizeof(path), "%slibavcodec.%s.dylib", folders[i], name + sizeof(linux_name) - 1);
        found = dlopen(path, mode);
    }
    return found;
}
#define dlopen port_music_dlopen
