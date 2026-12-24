/* The sound's two threads go before the program's others: the one that
   mixes every 10 ms (mixer.c) and the one that hands the mix to the sound
   card (host_output.c). Both work for a moment and sleep again, and the
   card has 0.1 s in hand.

   On Windows threads of one priority take turns on a busy processor, for
   some tens of milliseconds each. A few drawing or shader threads on every
   processor could so hold the sound up for longer than the card has, which
   is heard as a gap. The mixer therefore goes before all ordinary threads,
   and the card's thread, which only copies, before those too.

   On Linux only an administrator can raise a thread, and nothing needs it:
   the scheduler lets a thread that slept go first. With three busy threads
   to a processor one like these woke 12 ms late at most and was done with
   its work 34 ms late at most. */
#ifndef PORT_SOUND_URGENT_H
#define PORT_SOUND_URGENT_H

enum { sound_mixer_priority = 2, sound_card_priority = 15 };

#ifdef _WIN32
#include <dlfcn.h>
/* Looked up by name: the game has a call of the same name, which is the
   runtime's (port/runtime/host_windows.h). */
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
