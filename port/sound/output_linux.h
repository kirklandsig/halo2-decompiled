/* The speaker query and the open share one library load, even if it fails.
   Each output keeps its own result until the open consumes it. */
#ifndef PORT_SOUND_OUTPUT_LINUX_H
#define PORT_SOUND_OUTPUT_LINUX_H

#include "../runtime/host_settings.h"
#include <dlfcn.h>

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
