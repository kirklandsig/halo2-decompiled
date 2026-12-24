// @flags /O2 /GL-
// Havok (third-party physics library): setting an object from a description,
// as a free function.
#include <xmmintrin.h>

struct s_havok_capsule_input
{
	long field_0;
	long field_4;
	char field_8[8];
	__m128 field_10;
	__m128 field_20;
};

class c_havok_capsule_target_view
{
public:
	char field_0[0x10];
	__m128 field_10;
	__m128 field_20;

	void havok_capsule_set_description(s_havok_capsule_input const *arg_0);
};

// Sets a capsule from a description, as an operation of its type descriptor.
// @retail 0x2df300
void __cdecl havok_capsule_type_set_description(c_havok_capsule_target_view *object, s_havok_capsule_input const *description)
{
	object->havok_capsule_set_description(description);
}
