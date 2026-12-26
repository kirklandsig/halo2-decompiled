/* Phantom shapes change the linear and angular velocities of overlapping bodies according to
   the rules in the physics model. */

#ifndef HAVOK_PHANTOM_FORCES_H
#define HAVOK_PHANTOM_FORCES_H

struct s_havok_component;

/* Only components with phantom shapes or replacement bodies participate. The scale multiplies acceleration
   and alignment strength. A magnitude below 0.0001 disables forces. On the first enabled tick even sleeping
   pairs qualify. Each response measures incoming speed along its direction against its limit.
   The highest qualifying ratio sets the target. With forces disabled, activity and speed ratio decay. */
void __stdcall havok_component_apply_phantom_forces(s_havok_component *component, float force_scale);

/* This view of s_havok_component answers for a named machine function. */
struct s_component_property_view
{
	byte unknown00[4];
	dword flags;
	byte unknown08[0x1a - 8];
	byte phantom_activity;
	byte phantom_speed_ratio;

	/* Returns false for a key that it does not know. positive tells whether the value is above zero. */
	bool havok_component_query_phantom_activity(long key, bool *positive, real *value) const;
};

#endif
