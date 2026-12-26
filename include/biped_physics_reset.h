/* Returns a biped to its default physics mode, also after it has been a ragdoll.
   biped_restore_default_physics is BirchWoodGod's decompilation. */

#ifndef BIPED_PHYSICS_RESET_H
#define BIPED_PHYSICS_RESET_H

/* A living biped walks or flies according to its definition. Death overrides either choice
   with the physics of a fallen body. */
void __fastcall biped_restore_default_physics(long object_index);

/* Ends the ragdoll, restores the default mode and adds the biped back to the physics world if needed. */
void __fastcall biped_on_reanimation(long biped_object_index);

#endif
