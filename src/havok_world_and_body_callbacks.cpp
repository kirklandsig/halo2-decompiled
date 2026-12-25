// @flags /O2 /GL-
// The Havok type descriptors use these callbacks to initialize world settings and copy
// properties and motion between a rigid body and its description.
#include <new>
#include "havok_motion_description.h"
#include "havok_world_and_body_callbacks.h"

struct s_havok_world_settings
{
	s_havok_world_settings();
};

// The caller supplies the storage for the default world settings.
// @retail 0x3112a0
void __cdecl havok_world_settings_initialize(void *block)
{
	new (block) s_havok_world_settings;
}

// The description includes the body's transform, velocities, mass and deactivation mode.
// @retail 0x3112b0
void __cdecl havok_body_export_description(c_havok_body_motion_view const *object, s_havok_body_motion_description *description)
{
	object->havok_body_get_description(description);
}

// @retail 0x3112c0
void __cdecl havok_body_import_description(c_havok_body_motion_view *object, s_havok_body_motion_description const *description)
{
	object->havok_body_set_description(description);
}
