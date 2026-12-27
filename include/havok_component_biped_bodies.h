/* Choosing between a ragdoll and a single collision body for a biped. */

#ifndef HAVOK_COMPONENT_BIPED_BODIES_H
#define HAVOK_COMPONENT_BIPED_BODIES_H

struct s_havok_component;

/* Builds a biped's ragdoll bodies or requests a single character body.
   A fallen biped tries its physics model if the ragdoll is active or definition bit 11 is set.
   That bit also prevents an active ragdoll from starting. If the model yields no bodies, the
   fallback requests the ordinary fallen layer (10) even when frozen. A frozen biped that
   skips the model requests the depleted biped layer (11). */
void __fastcall havok_component_build_biped_bodies(s_havok_component *component);

#endif
