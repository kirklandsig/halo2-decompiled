// @flags /O2 /GL- /GX
// Havok (third-party physics library): copying an object's values out, and
// building the eight-value object from a structure.
#include "havok_type_descriptor.h"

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

// Copies the values of a type descriptor out to a plain record.
// @retail 0x2da000
void __cdecl havok_type_descriptor_get_description(c_havok_type_descriptor_values const *object, s_havok_type_description *out)
{
	object->get(out);
}

// Creates a type descriptor from a plain record.
// @retail 0x2da070
c_havok_type_descriptor *__cdecl havok_type_descriptor_create(s_havok_type_descriptor_settings const &values)
{
	return new c_havok_type_descriptor(values);
}
