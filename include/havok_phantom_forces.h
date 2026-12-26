/* Phantom shapes change the linear and angular velocities of overlapping bodies according to
   the rules in the physics model. Machine functions can read whether the forces are enabled,
   the component's activity and its speed ratio. */

#ifndef HAVOK_PHANTOM_FORCES_H
#define HAVOK_PHANTOM_FORCES_H

struct s_havok_component;

/* Applies phantom forces to overlapping bodies and updates the component's activity and speed ratio.
   Only components with phantom shapes or replacement bodies participate. The scale multiplies acceleration
   and alignment strength. A magnitude below 0.0001 disables forces. On the first enabled tick even sleeping
   pairs qualify. Each response measures incoming speed along its direction against its limit.
   The highest qualifying ratio sets the target. With forces disabled, activity and speed ratio decay. */
void __stdcall havok_component_apply_phantom_forces(s_havok_component *component, float force_scale);

/* Machine functions use this view of s_havok_component to read whether phantom forces
   are enabled, their activity or their speed ratio. */
struct s_component_property_view
{
	byte unknown00[4];
	dword flags;
	byte unknown08[0x1a - 8];
	byte phantom_activity;
	byte phantom_speed_ratio;

	/* Reads a phantom property and returns true if the key is recognized.
	   Writes 1 or 0 for the enabled state, or a value from 0 to 1 for activity or speed ratio.
	   Sets positive if the value is above zero and clears it otherwise.
	   An unknown key returns false and leaves both outputs unchanged. */
	bool havok_component_query_phantom_activity(long key, bool *positive, real *value) const;
};

#endif
