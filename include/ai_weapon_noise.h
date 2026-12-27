/* Lets the actors around a unit hear its shots. */

#ifndef AI_WEAPON_NOISE_H
#define AI_WEAPON_NOISE_H

/* Report a unit's weapon noise to nearby actors. Do nothing while AI is inactive.
   A biped reports its own shot. Each attached biped reports a vehicle's shot.
   Ignore NONE and nonpositive loudness. The firing unit keeps the timer. Equal or lower priorities
   must wait more than one second. Priority selects the stimulus and loudness selects the sound type. */
void __fastcall ai_report_weapon_noise(long unit_index, long priority, long loudness);

#endif
