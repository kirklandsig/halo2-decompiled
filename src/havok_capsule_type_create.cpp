// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating a capsule on the heap from its description. It is one of the
// callbacks in g_havok_capsule_callback_table.
#include "havok_shape_base.h"
#include "havok_capsule_type_create.h"

// Construction stores the radius in the rounded shape base and in the fourth term of both ends.
#if GAME_BUILD
#include "havok_allocated_capsule.h"
#else
class c_havok_allocated_capsule : public c_havok_rounded_shape_base
{
public:
	HAVOK_REFERENCED_NEW(0x22)

	__m128 first;
	__m128 second;

	c_havok_allocated_capsule(s_havok_rounded_primitive_settings const &info);
};
#endif

// The new capsule starts with one reference, which belongs to the caller.
// @retail 0x2df320
c_havok_allocated_capsule *__cdecl havok_capsule_type_create(s_havok_rounded_primitive_settings const &description)
{
	return new c_havok_allocated_capsule(description);
}
