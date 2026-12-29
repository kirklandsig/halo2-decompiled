/* The types of collision shapes. The type selects a collision test and a name for diagnostics.
   A second enum has the sizes that the capsule, triangle and multisphere tests share, and the unused contact ID. */

#ifndef PHYSLIB_SHAPE_TYPE_NAMES_H
#define PHYSLIB_SHAPE_TYPE_NAMES_H

/* The dispatcher selects handlers by the two shape types. The dimension and ray queries visit the children
   of collections, lists and triangle collections. A MOPP stores a collision tree as a sequence of commands.
   The dispatcher can use the general tree handlers for a MOPP. A multiray is a set of line segments.
   A contact listener reports when a rigid body enters or leaves a phantom.
   A child wrapper holds a collision tree for the welding agents. */
enum e_physlib_shape_type
{
	_physlib_shape_type_all = -1,
	_physlib_shape_type_convex = 1,
	_physlib_shape_type_collection = 2,
	_physlib_shape_type_tree = 3,
	_physlib_shape_type_sphere = 4,
	_physlib_shape_type_triangle = 5,
	_physlib_shape_type_box = 6,
	_physlib_shape_type_capsule = 7,
	_physlib_shape_type_convex_hull = 8,
	_physlib_shape_type_multisphere = 9,
	_physlib_shape_type_list = 10,
	_physlib_shape_type_triangle_collection = 11,
	_physlib_shape_type_multiray = 12,
	_physlib_shape_type_height_field = 13,
	_physlib_shape_type_sampled_height_field = 14,
	_physlib_shape_type_triangle_patch = 15,
	_physlib_shape_type_sphere_rep = 16,
	_physlib_shape_type_bounding_volume = 17,
	_physlib_shape_type_plane = 18,
	_physlib_shape_type_mopp = 19,
	_physlib_shape_type_child_wrapper = 20,
	_physlib_shape_type_transform = 21,
	_physlib_shape_type_contact_listener = 22,
	_physlib_shape_type_convex_sweep = 23,
	/* The physics library reserves eight types for the game. Surface and empty use slots 0 and 3. */
	_physlib_shape_type_surface = 24,
	_physlib_shape_type_user1 = 25,
	_physlib_shape_type_user2 = 26,
	_physlib_shape_type_empty = 27,
	_physlib_shape_type_user4 = 28,
	_physlib_shape_type_user5 = 29,
	_physlib_shape_type_user6 = 30,
	_physlib_shape_type_user7 = 31
};

/* A capsule has two end points. Sphere and triangle agents cache four barycentric terms
   from the three corners to determine where a point lies on the triangle.
   A multisphere agent keeps one contact ID per sphere. An unused ID is 0xffff. */
enum
{
	k_capsule_endpoint_count = 2,
	k_physlib_multisphere_capacity = 8,
	k_physlib_triangle_corner_count = 3,
	k_physlib_triangle_term_count = 4,
	k_physlib_contact_id_none = 0xffff
};

/* Returns the diagnostic name of a shape type, including "HK_SHAPE_ALL" for the wildcard -1.
   Types 24 through 31 have names from "HK_SHAPE_USER0" through "HK_SHAPE_USER7".
   Types without a diagnostic name return "unknown". These include type 20, which wraps
   a collision tree for welding agents that discard contacts hidden by neighboring shapes. */
char const *__cdecl physlib_shape_type_get_name(long type);

#endif
