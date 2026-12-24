#ifndef GAME_TIME_DELAY_H
#define GAME_TIME_DELAY_H

#include "base_definitions.h"

/* the game time globals' tick (+8) plus a delay in seconds converted to
   ticks at their tick rate (+2), rounded: the tick a delay ends on
   (inlined in vocalization_get_repeat_weight and garbage_create) */
PRIVATE __forceinline long game_time_get_delayed_tick(byte const *arg_0, real arg_1)
{
    long local_0 = *(long const *)(arg_0 + 8);
    real local_1 = *(short const *)(arg_0 + 2) * arg_1;
    long local_2;
    __asm
    {
        fld local_1
        fistp local_2
    }
    return local_0 + local_2;
}

#endif
