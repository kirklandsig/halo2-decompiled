/* Changes a biped to the physics of a fallen body (mode 3), when it dies or is knocked down. */

#ifndef BIPED_DEATH_PHYSICS_H
#define BIPED_DEATH_PHYSICS_H

/* For an airborne biped, also clears the ticks on the ground (+0x3f8) and in contact (+0x3f9) of the
   ragdoll state. The change of the mode has already cleared both. */
void __fastcall biped_set_death_physics(long object_index);

#endif
