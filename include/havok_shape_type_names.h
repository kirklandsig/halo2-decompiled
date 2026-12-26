/* The shape kind selects a collision test and a name for diagnostics. Sphere and triangle tests
   share limits for local geometry and contacts. */

#ifndef HAVOK_SHAPE_TYPE_NAMES_H
#define HAVOK_SHAPE_TYPE_NAMES_H

/* Shape kinds whose children the dimension and ray queries visit. */
enum
{
	k_havok_collection_kind = 2,
	k_havok_list_kind = 10,
	k_havok_triangle_collection_kind = 11
};

/* Sphere and triangle queries store the local geometry and one contact ID per sphere. */
enum
{
	k_havok_multisphere_capacity = 8,
	k_havok_triangle_corner_count = 3,
	k_havok_triangle_term_count = 4,
	k_havok_contact_id_none = 0xffff
};

/* Type -1 matches all shapes. Unlisted values return "unknown". */
char const *__cdecl havok_shape_type_get_name(long type);

#endif
