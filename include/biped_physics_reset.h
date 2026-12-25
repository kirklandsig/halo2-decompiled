/* Returns a biped to its default physics mode, also after it has been a ragdoll.
   biped_restore_default_physics is BirchWoodGod's decompilation. */

#ifndef BIPED_PHYSICS_RESET_H
#define BIPED_PHYSICS_RESET_H

// Restore walking, flight or the physics of a fallen body.
void __fastcall biped_restore_default_physics(long object_index);

// End the ragdoll and return the revived biped to the physics world.
void __fastcall biped_on_reanimation(long biped_object_index);

#endif
