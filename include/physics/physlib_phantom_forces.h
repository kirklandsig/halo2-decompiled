/* Phantom shapes change the linear and angular velocities of overlapping bodies according to
   the rules in the physics model. A machine object can use three properties of its physics
   component as function values. They give the enabled state, activity and speed ratio. */

#ifndef PHYSLIB_PHANTOM_FORCES_H
#define PHYSLIB_PHANTOM_FORCES_H

struct s_physlib_component;

/* Applies phantom forces to overlapping bodies and updates the component's activity and speed ratio.
   Only components with phantom shapes or replacement bodies participate. The scale multiplies acceleration
   and alignment strength. A magnitude below 0.0001 disables forces. The first enabled tick includes sleeping pairs.
   A rule can push a body along the line to a marker, along the shortest line to its forward axis or along
   that axis. These are the point, radial and forward responses. Alignment turns the body toward a marker's
   orientation.
   Each response measures incoming speed along its direction or around its turn axis as a fraction of its
   speed limit. Point and radial responses count toward activity and speed ratio only at or beyond the
   target distance. Activity rises when any response counts. The highest fraction, capped at one, sets the
   component's target speed ratio. Otherwise both levels decay, as they do when forces are disabled. */
void __stdcall physlib_component_apply_phantom_forces(s_physlib_component *component, float force_scale);

/* machine_query_function_value uses this view of s_physlib_component to read whether
   phantom forces are enabled, their activity or their speed ratio. */
struct s_component_property_view
{
	byte fields_before_flags[4];
	dword flags;
	byte fields_before_phantom_activity[0x1a - 8];
	byte phantom_activity;
	byte phantom_speed_ratio;

	/* Reads a phantom property and returns true if the key is recognized. The keys are the
	   _phantom_function constants in physlib_components.cpp.
	   Writes 1 or 0 for the enabled state, or a value from 0 to 1 for activity or speed ratio.
	   Sets positive if the value is above zero and clears it otherwise.
	   An unknown key returns false and leaves both outputs unchanged. */
	bool physlib_component_query_phantom_activity(long key, bool *positive, real *value) const;
};

#endif
