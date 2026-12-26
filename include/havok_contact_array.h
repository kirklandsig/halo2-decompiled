/* A stored contact pairs each root body with the shape key of the part that touched. */

#ifndef HAVOK_CONTACT_ARRAY_H
#define HAVOK_CONTACT_ARRAY_H

#include <xmmintrin.h>
#include "havok_growable_array.h"
#include "layout_checks.h"

#define k_query_contact_entry_size 0x30

struct s_havok_collidable_link;
struct s_havok_found_contact;

struct s_havok_stored_contact
{
	__m128 position;
	__m128 normal;
	s_havok_collidable_link *first_root_body;
	long first_shape_key;
	s_havok_collidable_link *second_root_body;
	long second_shape_key;
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_stored_contact_array, s_havok_stored_contact);

class c_havok_contact_array_writer
{
public:
	char unknown0[0x10];
	s_havok_stored_contact_array entries;

	void havok_contact_array_append(s_havok_found_contact const *source);
};

CHECK_SIZE(s_havok_stored_contact, k_query_contact_entry_size);
CHECK_OFFSET(c_havok_contact_array_writer, entries, 0x10);

#endif
