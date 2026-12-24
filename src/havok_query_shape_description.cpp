// @flags /O2 /GL-
// Havok (third-party physics library): an object placed by a transform set
// from a description: the settings of its base, then the transform when it
// moved by more than a small tolerance.
#include "placed_shape_312800.h"
#include "unknown_1cec30.h"

// @retail 0x312790
void placed_shape_312800::function_312790(description_315ba0 const *description)
{
	((class_312430 *)this)->function_3124c0(description);
	if (!description->transform.equal_within(transform, 1e-4f).value)
	{
		((hkRigidBody *)this)->pose_write((hkTransform const &)description->transform);
	}
}

#include "listened_object_315950.h"

class class_30b700 : public class_315950
{
public:
	virtual ~class_30b700();
};

class class_3127d0 : public class_30b700
{
};

// @retail 0x3127d0 deleting class_3127d0

struct object_480af0;
object_480af0 *__cdecl function_315b70();
struct s_class_descriptor_315b40;
s_class_descriptor_315b40 *__cdecl function_315b90();

void *overlapped_312800::v3()
{
	return function_315b70();
}

void *placed_shape_312800::v3()
{
	return function_315b90();
}

#if GAME_BUILD // the slots placed_shape_312800.h declares for the whole game
void function_175f40();

void overlapped_312800::slot_9()
{
	function_175f40();
}

void placed_shape_312800::get_bounds(__m128 *out) const
{
	function_312760((bounds_312800 *)out);
}
#endif
