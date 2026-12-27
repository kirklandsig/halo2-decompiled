/* port/macos/sound/music_names.h: translates Linux's libavcodec names to
   Homebrew's for music_linux.c. build.py includes it with -include.
   Names that do not start with libavcodec.so. pass through unchanged, including custom paths with other prefixes. */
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
    for (unsigned i = 0; !found && i < sizeof(folders) / sizeof(folders[0]); ++i) {
        char path[256];
        snprintf(path, sizeof(path), "%slibavcodec.%s.dylib", folders[i], name + sizeof(linux_name) - 1);
        found = dlopen(path, mode);
    }
    return found;
}
#define dlopen port_music_dlopen
