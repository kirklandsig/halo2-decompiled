/* An actor can start a burst wide of the target and sweep the shots back toward it. */

#ifndef ACTOR_BURST_AIM_H
#define ACTOR_BURST_AIM_H

#include "base_definitions.h"

/* Chooses the barrel, duration, spread and damage scale for a burst.
   firing_pattern points to s_combat_blend_values and weapon_settings to s_character_weapon_settings.
   Saves the duration in ticks, the starting offset and the aim step per tick. For an unseen target,
   scatter can shift the initial world point used to compute the offsets. The saved aim base stays put. */
void __fastcall actor_prepare_burst_aim(long actor_index, byte const *firing_pattern, byte const *weapon_settings);

#endif
