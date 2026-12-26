/* Choosing between a ragdoll and a single collision body for a biped. */

#ifndef HAVOK_COMPONENT_BIPED_BODIES_H
#define HAVOK_COMPONENT_BIPED_BODIES_H

struct s_havok_component;

/* A fallen biped tries its physics model if the ragdoll is active or definition bit 11 is set.
   If that creates no bodies, it falls back to one body on the fallen layer. */
void __fastcall havok_component_build_biped_bodies(s_havok_component *component);

#endif
