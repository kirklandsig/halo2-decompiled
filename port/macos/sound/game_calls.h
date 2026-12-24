/* port/macos/sound/game_calls.h: what the sound code needs where the game keeps 4 bytes of an address (macOS arm64). */
#ifndef PORT_MACOS_SOUND_GAME_CALLS_H
#define PORT_MACOS_SOUND_GAME_CALLS_H
#include <stdint.h>
#include "../pass/guest_bias.h"

/* An object of the window's that the game hands back as 4 bytes, where the port's lists hold the whole address: given
   the window's base by host_bias.cpp's rule (only an address with an empty upper half is the game's). Needed wherever
   one is compared; reaching through it needs nothing. */
#define PORT_MAC_OBJECT(p) \
    ((__typeof__(p))((uintptr_t)(p) - 1 < 0xffffffffu ? GUEST_BIAS | (uintptr_t)(p) : (uintptr_t)(p)))

/* The game calls a slot through the program's second mapping (window.c's mirror), where a variable named directly has a
   second address: a lock taken there is, to the system's waits, not the lock the other threads hold. The slot holds
   NAME##_slot, which leaves at once for the original through a pointer the loader of the program filled with its own
   address. As a call through a pointer it also gets the whole address of each of the game's pointers (host_bias.cpp). */
#define PORT_MAC_SLOT(result, name, parameters, arguments)          \
    static result (METHOD *volatile name##_original) parameters = name; \
    static result METHOD name##_slot parameters                     \
    {                                                               \
        return name##_original arguments;                           \
    }
#endif
