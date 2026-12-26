/* The shape kind selects a collision test and a name for diagnostics. Sphere and triangle tests
   share limits for local geometry and contacts. */

#ifndef HAVOK_SHAPE_TYPE_NAMES_H
#define HAVOK_SHAPE_TYPE_NAMES_H

/* The dispatcher selects handlers by the two shape types. */
enum
{
	_havok_shape_type_sphere = 4,
	_havok_shape_type_triangle = 5,
	_havok_shape_type_box = 6,
	_havok_shape_type_capsule = 7,
	k_havok_child_wrapper_kind = 0x14
};

/* Shape kinds whose children the dimension and ray queries visit. */
enum
{
	k_havok_collection_kind = 2,
	k_havok_list_kind = 10,
	k_havok_triangle_collection_kind = 11
};

enum { _havok_shape_kind_contact_listener = 0x16 };

/* Sphere and triangle agents cache four barycentric terms from the three corners.
   A multisphere agent keeps one contact ID per sphere. An unused ID is 0xffff. */
enum
{
	k_havok_multisphere_capacity = 8,
	k_havok_triangle_corner_count = 3,
	k_havok_triangle_term_count = 4,
	k_havok_contact_id_none = 0xffff
};

/* Return "HK_SHAPE_ALL" for the wildcard -1. Unlisted values, including the welding wrapper
   type 20, return "unknown". */
char const *__cdecl havok_shape_type_get_name(long type);

#endif
