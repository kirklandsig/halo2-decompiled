/* Contacts found by a physics query. Each side keeps the outermost body in the parent chain
   and the shape key of the part the query reports. */

#ifndef PHYSLIB_CONTACT_ARRAY_H
#define PHYSLIB_CONTACT_ARRAY_H

#include <xmmintrin.h>
#include "physlib_growable_array.h"
#include "layout_checks.h"

#define k_query_contact_entry_size 0x30

struct s_physlib_collidable_link;
struct s_physlib_found_contact;

struct s_physlib_stored_contact
{
	__m128 position;
	__m128 normal;
	s_physlib_collidable_link *first_root_body;
	long first_shape_key;
	s_physlib_collidable_link *second_root_body;
	long second_shape_key;
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_stored_contact_array, s_physlib_stored_contact);

/* A view of c_query_array_collector in physlib_query_collector.h that exposes its entry array.
   Appending a contact follows both parent chains to find the root bodies. */
class c_physlib_contact_array_writer
{
public:
	char unknown0[0x10];
	s_physlib_stored_contact_array entries;

	void physlib_contact_array_append(s_physlib_found_contact const *source);
};

CHECK_SIZE(s_physlib_stored_contact, k_query_contact_entry_size);
CHECK_OFFSET(c_physlib_contact_array_writer, entries, 0x10);

#endif
