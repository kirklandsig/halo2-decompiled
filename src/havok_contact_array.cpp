// @flags /O2 /GL-
// Havok (third-party physics library): appends an entry of two vectors and the
// outermost owners of two linked objects to an array.
#include <xmmintrin.h>
#include "growable_array_2d91d0.h"

struct s_havok_collidable_link
{
	long unknown0;
	long field_4;
	long unknown8;
	s_havok_collidable_link *parent;
};

struct s_havok_found_contact
{
	__m128 field_0;
	__m128 field_10;
	s_havok_collidable_link *field_20;
	s_havok_collidable_link *field_24;
};

struct s_havok_stored_contact
{
	__m128 field_0;
	__m128 field_10;
	s_havok_collidable_link *field_20;
	long field_24;
	s_havok_collidable_link *field_28;
	long field_2c;
};

static inline s_havok_collidable_link *outermost_2df020(s_havok_collidable_link *link)
{
	while (link->parent != 0)
	{
		link = link->parent;
	}
	return link;
}

ELEMENTS_2D91D0_ALIGNED(s_havok_stored_contact_array, s_havok_stored_contact);

class c_havok_contact_array_writer
{
public:
	char unknown0[0x10];
	s_havok_stored_contact_array entries;

	void havok_contact_array_append(s_havok_found_contact const *source);
};

// Appends a contact, with the outermost body and the shape key of both sides.
// @retail 0x2df020
void c_havok_contact_array_writer::havok_contact_array_append(s_havok_found_contact const *source)
{
	s_havok_stored_contact &entry = entries.next_slot();
	entry.field_0 = source->field_0;
	entry.field_10 = source->field_10;
	entry.field_20 = outermost_2df020(source->field_20);
	entry.field_24 = source->field_20->field_4;
	entry.field_28 = outermost_2df020(source->field_24);
	entry.field_2c = source->field_24->field_4;
}
