/* Contacts found by a physics query. Each side keeps the outermost body in the parent chain
   and the shape key of the part the query reports. */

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

/* A view of c_query_array_collector in havok_query_collector.h that exposes its entry array.
   Appending a contact follows both parent chains to find the root bodies. */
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
