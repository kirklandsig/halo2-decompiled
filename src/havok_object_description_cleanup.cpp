// @flags /O2 /GL-
#include "havok_transform_query_volume.h"
// Havok (third-party physics library): calls a game object's method as a
// free function.

struct s_havok_body_property_storage
{
	unsigned char field_0[0xc];
	void *field_c;
	long field_10;
	unsigned long field_14;

	void havok_body_properties_release();
};

// Releases the property array of a physics object description if the description owns it.
// @retail 0x30b6f0
void __cdecl havok_description_release_properties(s_havok_body_property_storage *object)
{
	object->havok_body_properties_release();
}

// its destructor, which is the listened object's
// @retail 0x30b700 destructor c_havok_transform_volume_base
