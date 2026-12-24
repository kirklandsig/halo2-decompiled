// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates an object of 0xa0 bytes from
// its description.
#include "havok_body_motion_entity.h"

typedef char assert_body_size[sizeof(c_havok_rigid_body) == 0xa0 ? 1 : -1];

// Creates a rigid body with the supplied shape, motion and mass properties.
// @retail 0x3112e0
c_havok_rigid_body *__cdecl havok_rigid_body_create(const s_havok_body_description *description)
{
	return new c_havok_rigid_body(description);
}
