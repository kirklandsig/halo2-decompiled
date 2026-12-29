/* Lets the actors around a unit hear its shots. */

#ifndef AI_WEAPON_NOISE_H
#define AI_WEAPON_NOISE_H

/* Reports a unit's weapon noise to the actors near it. A biped reports its own shot. For a vehicle, each biped
   attached to it reports the shot.
   priority is also the stimulus that the actors react to, one of the _ai_stimulus_ values in ai_dialogue_requests.h.
   A shot has _ai_stimulus_gunfire. loudness is the sound type of actor_rate_audibility. Types 1 to 4 multiply
   the hearing range by 45%, 100%, 70% and 20%, respectively. Other factors can reduce it further.
   The unit in unit_index, even a vehicle, remembers the priority and time of its last report.
   A report of equal or lower priority must wait more than one second after it.
   Does nothing while the AI is inactive, for a unit_index of NONE or for a loudness of zero or less. */
void __fastcall ai_report_weapon_noise(long unit_index, long priority, long loudness);

#endif
