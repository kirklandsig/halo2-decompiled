/* Functions loaded by name for the music decoder and the sound server. */
#ifndef PORT_SOUND_LIBRARY_CALLS_H
#define PORT_SOUND_LIBRARY_CALLS_H

#include <dlfcn.h>
#include <stddef.h>
#include <string.h>

/* Each entry names a library function. call points to the function
   pointer variable that receives its address. */
struct sound_library_call { void *call; const char *name; };

/* Looks up the COUNT calls in WANTED and stores each address in its
   function pointer. Returns 1 if all calls are present. At the first
   missing call it returns 0 and leaves the earlier addresses in place. */
static inline int sound_load_calls(void *library, const struct sound_library_call *wanted, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        void *found = dlsym(library, wanted[i].name);
        if (!found)
            return 0;
        memcpy(wanted[i].call, &found, sizeof(found)); /* C converts no object's pointer to a function's */
    }
    return 1;
}

#endif
