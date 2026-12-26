/* port/macos/sound/music_names.h: put in front of music_linux.c by build.py
   (-include). The Linux names of FFmpeg's library become those of Homebrew's;
   any other name, as HALO2_PORT_SOUND_MUSIC_LIBRARY gives one, stays. */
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
