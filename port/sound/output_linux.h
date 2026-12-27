/* How pulse.c and alsa.c load their system library. */
#ifndef PORT_SOUND_OUTPUT_LINUX_H
#define PORT_SOUND_OUTPUT_LINUX_H

#include "../runtime/host_settings.h"
#include <dlfcn.h>

/* Returns the handle of the library named by SETTING, or the USUAL library
   if the setting is absent. Returns NULL if the load fails.
   The speaker query saves the result in LIBRARY and sets KEPT, even
   after a failed load. The next call clears KEPT and returns that result.
   Usually this is the call that opens the output. If the output is
   skipped, another speaker query can reuse the result. */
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
