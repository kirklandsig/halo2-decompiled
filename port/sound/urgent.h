/* On Windows the sound's two threads ask for higher priorities. One
   mixes every 10 ms by default (mixer.c) and the other hands the mix to
   the sound card (host_output.c). Drawing or shader threads on a busy
   PC could hold the sound up for longer than the card has in hand,
   which is heard as a gap. The card's thread asks for the higher priority.

   On Linux the port leaves their priorities alone. The outputs ask for
   a 100 ms buffer (sound_host_reserve in host_output.h). */
#ifndef PORT_SOUND_URGENT_H
#define PORT_SOUND_URGENT_H

enum { sound_mixer_priority = 2, sound_card_priority = 15 }; /* Windows' own numbers, 0 being the ordinary one */

#ifdef _WIN32
#include <dlfcn.h>
/* Tries to set the calling thread's priority. Looks up the Windows function
   by name because the runtime answers a game call of the same name
   (port/runtime/clock_threads.c). If the lookup fails, the priority stays
   as it is. */
static void sound_thread_first(int priority)
{
    void *system = dlopen("kernel32.dll", RTLD_NOW | RTLD_LOCAL);
    if (!system)
        return;
    void *(__stdcall *self)(void) = dlsym(system, "GetCurrentThread");
    int (__stdcall *set)(void *, int) = dlsym(system, "SetThreadPriority");
    if (self && set)
        set(self(), priority);
}
#else
static void sound_thread_first(int priority)
{
    (void)priority;
}
#endif

#endif
