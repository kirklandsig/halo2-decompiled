/* Changes a biped to the physics of a fallen body, when it dies or is knocked down. */

#ifndef BIPED_DEATH_PHYSICS_H
#define BIPED_DEATH_PHYSICS_H

/* Enters fallen-body physics and resets grounded_ticks and contact_ticks, even if the biped is
   already in that mode. An airborne biped clears both counters again after the mode change.
   The full ragdoll, a limp body of jointed parts, can start later. */
void __fastcall biped_set_death_physics(long object_index);

#endif
