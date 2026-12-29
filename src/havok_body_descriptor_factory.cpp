// @flags /O2 /GL- /GX
// The create callback in g_havok_rigid_body_callback_table builds a rigid body from its description.
// Havok is a third-party physics library.
#include "havok_body_motion_entity.h"
#include "havok_body_descriptor_factory.h"
#include "layout_checks.h"

// The class must have its full size here, because operator new allocates and records it.
CHECK_SIZE(c_havok_rigid_body, 0xa0);

// @retail 0x3112e0
c_havok_rigid_body *__cdecl havok_rigid_body_create(const s_havok_body_description *description)
{
	return new c_havok_rigid_body(description);
}
