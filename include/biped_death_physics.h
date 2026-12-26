/* Changes a biped to the physics of a fallen body, when it dies or is knocked down. */

#ifndef BIPED_DEATH_PHYSICS_H
#define BIPED_DEATH_PHYSICS_H

/* Enters ragdoll mode. If the biped is airborne, also clears the ground and contact timers. */
void __fastcall biped_set_death_physics(long object_index);

#endif
