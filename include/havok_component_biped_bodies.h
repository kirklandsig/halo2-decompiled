/* The rigid bodies of a biped's physics component: the many bodies of a ragdoll, or one body for the whole
   character. */

#ifndef HAVOK_COMPONENT_BIPED_BODIES_H
#define HAVOK_COMPONENT_BIPED_BODIES_H

struct s_havok_component;

/* A fallen biped (mode 3 at +0x3dc) tries a ragdoll if it has a physics model (+0x24) and either the
   ragdoll is active (state 1 at +0x34b) or definition bit 11 is set. */
void __fastcall havok_component_build_biped_bodies(s_havok_component *component);

#endif
