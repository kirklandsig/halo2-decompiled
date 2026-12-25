/* Phantom shapes change the velocity and orientation of overlapping bodies according to their physics
   model rules. */

#ifndef HAVOK_PHANTOM_FORCES_H
#define HAVOK_PHANTOM_FORCES_H

struct s_havok_component;

/* The force scale controls acceleration. */
void __stdcall havok_component_apply_phantom_forces(s_havok_component *component, float force_scale);

#endif
