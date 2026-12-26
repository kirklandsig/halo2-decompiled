/* Lets the actors around a unit hear its shots. */

#ifndef AI_WEAPON_NOISE_H
#define AI_WEAPON_NOISE_H

/* While AI is active, report a biped's shot or a vehicle's shot through each attached biped.
   Ignore NONE and nonpositive loudness. The firing unit keeps the timer. Equal or lower priorities
   must wait more than one second. Priority selects the stimulus and loudness selects the sound type. */
void __fastcall ai_report_weapon_noise(long unit_index, long priority, long loudness);

#endif
