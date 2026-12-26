// @flags /O2 /GL- /GX
// Havok treats type descriptors like other objects. Their callbacks create them from plain records
// and write their fields back to those records.
#include "havok_type_descriptor.h"
#include "havok_type_descriptor_callbacks.h"

// The export callback writes the same eight-word record that the creation callback
// reads as s_havok_type_descriptor_settings. The field names are in havok_type_descriptor_export.cpp.
struct s_havok_type_description
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
	long field_10;
	long field_14;
	long field_18;
	long field_1c;
};

class c_havok_type_descriptor_values
{
public:
	long field_0;
	long field_4;
	long field_8;
	long field_c;
	long field_10;
	long field_14;
	long field_18;
	long field_1c;
	long field_20;
	long field_24;

	void get(s_havok_type_description *out) const;
};

// The declared item list and count in the output record stay untouched.
// @retail 0x2da000
void __cdecl havok_type_descriptor_get_description(c_havok_type_descriptor_values const *object, s_havok_type_description *out)
{
	object->get(out);
}

// @retail 0x2da070
c_havok_type_descriptor *__cdecl havok_type_descriptor_create(s_havok_type_descriptor_settings const &values)
{
	return new c_havok_type_descriptor(values);
}
