/* An actor can start a burst wide of the target and sweep the shots back toward it. */

#ifndef ACTOR_BURST_AIM_H
#define ACTOR_BURST_AIM_H

struct s_firing_pattern;
struct s_character_weapon_settings;

/* Chooses the barrel, duration, spread and damage scale for a burst.
   Saves the duration in ticks, the starting offset and the aim step per tick. For an unseen prop,
   a positive scatter_distance can shift the world point used to compute the offsets.
   Each tick of the burst starts from the aim position saved before scatter. */
void __fastcall actor_prepare_burst_aim(
	long actor_index, s_firing_pattern const *pattern, s_character_weapon_settings const *weapon_settings);

#endif
