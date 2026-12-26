/* An actor can start a burst wide of the target and sweep the shots back toward it. */

#ifndef ACTOR_BURST_AIM_H
#define ACTOR_BURST_AIM_H

#include "base_definitions.h"

/* firing_pattern points to s_combat_blend_values and weapon_settings to s_character_weapon_settings.
   Chooses the barrel, duration, spread and damage scale. Saves the duration in ticks, the starting offset
   and the aim step per tick. An unseen target can shift the starting point at random. */
void __fastcall actor_prepare_burst_aim(long actor_index, byte const *firing_pattern, byte const *weapon_settings);

#endif
