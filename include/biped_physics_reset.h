/* Restores a biped's default physics mode. When a biped comes back to life, biped_on_reanimation
   first ends its ragdoll mode, in which physics moves the limp body.
   biped_restore_default_physics is BirchWoodGod's decompilation. */

#ifndef BIPED_PHYSICS_RESET_H
#define BIPED_PHYSICS_RESET_H

/* Sets the biped's default physics mode. A living biped walks or flies according to its definition.
   A dead biped uses the physics of a fallen body. */
void __fastcall biped_restore_default_physics(long object_index);

/* Ends the ragdoll, restores the default mode and adds the biped back to the physics world if needed. */
void __fastcall biped_on_reanimation(long biped_object_index);

#endif
