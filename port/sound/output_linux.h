/* How pulse.c and alsa.c load their system library. */
#ifndef PORT_SOUND_OUTPUT_LINUX_H
#define PORT_SOUND_OUTPUT_LINUX_H

#include "../runtime/host_settings.h"
#include <dlfcn.h>

/* The library's handle, or NULL: the file that SETTING names, or the USUAL one.
   An output's question for the speakers comes just before its open, and the
   two share one load, also one that failed: the question keeps the handle in
   LIBRARY and sets KEPT. The open then gets LIBRARY back, and KEPT is
   cleared. */
static inline void *sound_load_library(const char *setting, const char *usual, void *library, int *kept)
{
    const char *path = port_setting(setting);
    if (*kept) {
        *kept = 0;
        return library;
    }
    return dlopen(path ? path : usual, RTLD_NOW | RTLD_LOCAL);
}

#endif
