/* Choosing between a ragdoll and a single collision body for a biped. A ragdoll represents
   the character as several rigid bodies connected by joints. */

#ifndef PHYSLIB_COMPONENT_BIPED_BODIES_H
#define PHYSLIB_COMPONENT_BIPED_BODIES_H

struct s_physlib_component;

/* Builds a biped's ragdoll bodies or requests a single character body.
   A biped that has not fallen always requests the single body. A fallen biped is one in the physics mode
   _biped_physics_fallen. A frozen one stays in its pose. The collision layer determines which other
   bodies a body can hit.
   A fallen biped with a physics model tries it if the ragdoll is active or definition bit 11
   (_biped_definition_disable_ragdoll_bit) is set.
   That bit also prevents an active ragdoll from starting. If the model yields no bodies, the
   fallback requests the ordinary fallen layer (10) even when frozen. A frozen biped that
   skips the model requests the depleted biped layer (11). Other fallen bipeds that skip
   the model request layer 10. Bit 6 of s_biped_movement::flags forces layer 10 for the
   single body, even for a living biped. */
void __fastcall physlib_component_build_biped_bodies(s_physlib_component *component);

#endif
