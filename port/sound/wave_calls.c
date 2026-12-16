/* Loads a Windows host's multimedia library at run time, finds its wave
   calls by name, and keeps it loaded for the rest of the process (see
   wave_calls.h). Windows only. */
#ifdef _WIN32
#include "wave_calls.h"
#include <dlfcn.h>
#include <pthread.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* Each call's place in the table and its name in the library. */
static const struct {
    size_t place;
    const char *name;
} names[] = {
    {offsetof(struct sound_wave_calls, out_open), "waveOutOpen"},
    {offsetof(struct sound_wave_calls, out_prepare), "waveOutPrepareHeader"},
    {offsetof(struct sound_wave_calls, out_unprepare), "waveOutUnprepareHeader"},
    {offsetof(struct sound_wave_calls, out_write), "waveOutWrite"},
    {offsetof(struct sound_wave_calls, out_reset), "waveOutReset"},
    {offsetof(struct sound_wave_calls, out_close), "waveOutClose"},
    {offsetof(struct sound_wave_calls, out_pause), "waveOutPause"},
    {offsetof(struct sound_wave_calls, out_restart), "waveOutRestart"},
    {offsetof(struct sound_wave_calls, in_open), "waveInOpen"},
    {offsetof(struct sound_wave_calls, in_prepare), "waveInPrepareHeader"},
    {offsetof(struct sound_wave_calls, in_unprepare), "waveInUnprepareHeader"},
    {offsetof(struct sound_wave_calls, in_add), "waveInAddBuffer"},
    {offsetof(struct sound_wave_calls, in_start), "waveInStart"},
    {offsetof(struct sound_wave_calls, in_reset), "waveInReset"},
    {offsetof(struct sound_wave_calls, in_close), "waveInClose"},
};

/* The libraries loaded so far, by the name they were asked for. Four is
   more than the port needs: the system's, and a test's stand-in or two. */
enum { most_libraries = 4 };
static struct {
    char *name;
    struct sound_wave_calls calls;
} loaded[most_libraries];
static unsigned count;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

const struct sound_wave_calls *sound_wave_calls(const char *library)
{
    const char *name = library && *library ? library : "winmm.dll";
    const struct sound_wave_calls *found = NULL;
    pthread_mutex_lock(&lock);
    for (unsigned i = 0; i < count && !found; ++i)
        if (!strcmp(loaded[i].name, name))
            found = &loaded[i].calls;
    if (!found && count < most_libraries) {
        char *copy = malloc(strlen(name) + 1);
        void *handle = copy ? dlopen(name, RTLD_NOW | RTLD_LOCAL) : NULL;
        if (handle) {
            /* never closed: see wave_calls.h */
            strcpy(copy, name);
            loaded[count].name = copy;
            for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
                /* copied as bytes, since C has no conversion from an
                   object's pointer to a function's */
                void *call = dlsym(handle, names[i].name);
                memcpy((char *)&loaded[count].calls + names[i].place, &call, sizeof(call));
            }
            found = &loaded[count++].calls;
        } else {
            free(copy);
        }
    }
    pthread_mutex_unlock(&lock);
    return found;
}

#endif
