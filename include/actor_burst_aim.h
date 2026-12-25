/* The aim of a burst: how long an actor fires, how far beside its target the fire starts, and how the aim
   then moves until the burst ends. */

#ifndef ACTOR_BURST_AIM_H
#define ACTOR_BURST_AIM_H

#include "base_definitions.h"

/* Picks a duration and a random side of the target, then stores the starting offset and aim step per tick.
   A prop out of sight can shift the target point before these offsets apply. */
void __fastcall actor_prepare_burst_aim(long actor_index, byte const *pattern_data, byte const *entry_bytes);

#endif
