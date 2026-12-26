// @flags /O2 /GL-
// Havok (third-party physics library): setting a capsule from a description. It is one of the callbacks in
// g_havok_capsule_callback_table.
#include <xmmintrin.h>
#include "havok_capsule_type_set_description.h"

// the description of a capsule: its user value, its radius and, from field_10 on, its two end points
struct s_havok_capsule_input
{
	long field_0;
	long field_4;
	char field_8[8];
	__m128 field_10;
	__m128 field_20;
};

// The two end points follow the base, whose user value and radius are at offsets 8 and 0xc.
class c_havok_capsule_target_view
{
public:
	char field_0[0x10];
	__m128 field_10;
	__m128 field_20;

	void havok_capsule_set_description(s_havok_capsule_input const *description);
};

// Sets the user value and both end points. The radius goes only into the fourth term of each end point, not
// into the shape's own radius.
// @retail 0x2df300
void __cdecl havok_capsule_type_set_description(c_havok_capsule_target_view *capsule, s_havok_capsule_input const *description)
{
	capsule->havok_capsule_set_description(description);
}
