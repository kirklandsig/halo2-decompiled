// @flags /O2 /GL-
// The physics library's type descriptors use these callbacks to initialize world settings and to
// export and apply rigid body settings. Only export copies the body's pose.
#include <new>
#include "physlib_motion_description.h"
#include "physlib_world_and_body_callbacks.h"
#include "physlib_world_settings.h"

// Initializes the default world settings in storage supplied by the caller.
// @retail 0x3112a0
void __cdecl physlib_world_settings_initialize(void *block)
{
	new (block) s_physlib_world_settings;
}

// Copies the rigid body's properties and motion into its description, including its transform,
// velocities, mass and deactivation mode. The destination property list must start empty.
// @retail 0x3112b0
void __cdecl physlib_body_export_description(c_physlib_body_motion_view const *object, s_physlib_body_motion_description *description)
{
	object->physlib_body_get_description(description);
}

// Applies the description's properties and motion settings to an existing rigid body.
// The body keeps its shape, broad phase type, position and rotation.
// @retail 0x3112c0
void __cdecl physlib_body_import_description(c_physlib_body_motion_view *object, s_physlib_body_motion_description const *description)
{
	object->physlib_body_set_description(description);
}
