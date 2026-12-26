/* Phantom shapes change the velocity and orientation of overlapping bodies according to their physics
   model rules. */

#ifndef HAVOK_PHANTOM_FORCES_H
#define HAVOK_PHANTOM_FORCES_H

struct s_havok_component;

/* Only components with phantom shapes or replacement bodies participate. The scale multiplies acceleration
   and alignment strength. A magnitude below 0.0001 disables forces. On the first enabled tick even sleeping
   pairs qualify. The component tracks activity and the highest fraction of a speed limit reached. */
void __stdcall havok_component_apply_phantom_forces(s_havok_component *component, float force_scale);

#endif
