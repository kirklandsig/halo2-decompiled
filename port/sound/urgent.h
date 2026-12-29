/* On Windows the sound's two threads go before ordinary threads: the one that
   mixes every 10 ms by default (mixer.c) and the one that hands the mix to the sound
   card (host_output.c). Both work for a moment and sleep again, and the
   card has 0.1 s in hand.

   On Windows threads of one priority take turns on a busy processor, for
   some tens of milliseconds each. A few drawing or shader threads on every
   processor could so hold the sound up for longer than the card has, which
   is heard as a gap. The mixer therefore goes before all ordinary threads,
   and the card's thread, which feeds the card, before those too.

   On Linux only an administrator can raise a thread. The scheduler mostly
   lets one that slept go first. host_output.h, at sound_host_period, has how
   long the card's thread can be held up on a busy PC. */
#ifndef PORT_SOUND_URGENT_H
#define PORT_SOUND_URGENT_H

enum { sound_mixer_priority = 2, sound_card_priority = 15 }; /* Windows' own numbers, 0 being the ordinary one */

#ifdef _WIN32
#include <dlfcn.h>
/* Tries to set the calling thread's priority. Looks up the Windows function
   by name because the runtime answers a game call of the same name
   (port/runtime/host_windows.h). If the lookup fails, the priority stays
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
