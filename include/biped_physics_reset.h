/* Returns a biped to its default physics mode, also after it has been a ragdoll.
   biped_restore_default_physics is BirchWoodGod's decompilation. */

#ifndef BIPED_PHYSICS_RESET_H
#define BIPED_PHYSICS_RESET_H

/* The default is walking (1), flying (2) or, for a dead biped, the physics of a fallen body. */
void __fastcall biped_restore_default_physics(long object_index);

/* Ends the ragdoll of a biped that is brought back to life and restores its movement. Bit 6 of the word at
   +0xc0 tells whether its body is in the physics world; if not, the body is added. */
void __fastcall biped_on_reanimation(long biped_object_index);

#endif
