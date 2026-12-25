/* Lets the actors around a unit hear its shots. */

#ifndef AI_WEAPON_NOISE_H
#define AI_WEAPON_NOISE_H

/* Sends out the noise of a shot by a unit, with the priority as the kind of stimulus and the loudness as
   the type of sound. */
void __fastcall ai_report_weapon_noise(long unit_index, long priority, long loudness);

#endif
