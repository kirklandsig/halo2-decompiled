// @flags /O2 /GL-
// Havok (third-party physics library): storing the contacts that a query finds. The collectors of the game's
// contact queries keep their results through this function.
#include <xmmintrin.h>
#include "havok_contact_array.h"

// One side of a contact, the first four fields of s_havok_contact_body_link in havok_components.h.
// A shape inside another points to it through parent. The outermost one has no parent.
struct s_havok_collidable_link
{
	void const *shape;
	long shape_key;
	void const *placement;
	s_havok_collidable_link *parent;
};

// A contact as the query reports it.
struct s_havok_found_contact
{
	__m128 position;
	__m128 normal;
	s_havok_collidable_link *first_body;
	s_havok_collidable_link *second_body;
};

// Returns the outermost body of a shape that sits inside others.
static inline s_havok_collidable_link *havok_contact_get_root_collidable(s_havok_collidable_link *link)
{
	while (link->parent != 0)
	{
		link = link->parent;
	}
	return link;
}

// Appends a contact with the outermost body of both sides. A shape key identifies a child inside a compound
// shape. The stored keys are those of the sides themselves, not of their outermost bodies.
// @retail 0x2df020
void c_havok_contact_array_writer::havok_contact_array_append(s_havok_found_contact const *source)
{
	s_havok_stored_contact &entry = entries.next_slot();
	entry.position = source->position;
	entry.normal = source->normal;
	entry.first_root_body = havok_contact_get_root_collidable(source->first_body);
	entry.first_shape_key = source->first_body->shape_key;
	entry.second_root_body = havok_contact_get_root_collidable(source->second_body);
	entry.second_shape_key = source->second_body->shape_key;
}
