// @flags /O2 /GL-
// Havok (third-party physics library): constructing a world description in
// a block, when there is one.
#include <new>
#include "motion_description_3115a0.h"

struct s_havok_world_settings
{
	s_havok_world_settings();
};

// Constructs a default world description in the supplied storage.
// @retail 0x3112a0
void __cdecl havok_world_settings_initialize(void *block)
{
	new (block) s_havok_world_settings;
}

// Fills a description with the body properties, transform, motion and deactivation mode.
// @retail 0x3112b0
void __cdecl havok_body_export_description(c_havok_body_motion_view const *object, s_havok_body_motion_description *description)
{
	object->havok_body_get_description(description);
}

// Applies the supplied properties and motion settings to an existing rigid body.
// @retail 0x3112c0
void __cdecl havok_body_import_description(c_havok_body_motion_view *object, s_havok_body_motion_description const *description)
{
	object->havok_body_set_description(description);
}
