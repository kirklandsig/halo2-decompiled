// @flags /O2 /GL-
// These names identify collision shape types in diagnostic text.

#include "physlib_shape_type_names.h"

// Returns the diagnostic name of a collision shape type.
// Returns "unknown" for unlisted types, including _physlib_shape_type_child_wrapper.
// This shape wraps a collision tree for the welding agents.
// These agents discard contacts hidden by neighboring shapes.
// @retail 0x2e6220
char const *__cdecl physlib_shape_type_get_name(long type)
{
	switch (type)
	{
	case _physlib_shape_type_all: return "HK_SHAPE_ALL";
	case _physlib_shape_type_convex: return "HK_SHAPE_CONVEX";
	case _physlib_shape_type_collection: return "HK_SHAPE_COLLECTION";
	case _physlib_shape_type_tree: return "HK_SHAPE_BV_TREE";
	case _physlib_shape_type_sphere: return "HK_SHAPE_SPHERE";
	case _physlib_shape_type_triangle: return "HK_SHAPE_TRIANGLE";
	case _physlib_shape_type_box: return "HK_SHAPE_BOX";
	case _physlib_shape_type_capsule: return "HK_SHAPE_CAPSULE";
	case _physlib_shape_type_convex_hull: return "HK_SHAPE_CONVEX_VERTICES";
	case _physlib_shape_type_multisphere: return "HK_SHAPE_MULTI_SPHERE";
	case _physlib_shape_type_list: return "HK_SHAPE_LIST";
	case _physlib_shape_type_triangle_collection: return "HK_SHAPE_TRIANGLE_COLLECTION";
	case _physlib_shape_type_multiray: return "HK_SHAPE_MULTI_RAY";
	case _physlib_shape_type_height_field: return "HK_SHAPE_HEIGHT_FIELD";
	case _physlib_shape_type_sampled_height_field: return "HK_SHAPE_SAMPLED_HEIGHT_FIELD";
	case _physlib_shape_type_sphere_rep: return "HK_SHAPE_SPHERE_REP";
	case _physlib_shape_type_triangle_patch: return "HK_SHAPE_TRI_PATCH";
	case _physlib_shape_type_bounding_volume: return "HK_SHAPE_BV";
	case _physlib_shape_type_plane: return "HK_SHAPE_PLANE";
	case _physlib_shape_type_mopp: return "HK_SHAPE_MOPP";
	case _physlib_shape_type_transform: return "HK_SHAPE_TRANSFORM";
	case _physlib_shape_type_contact_listener: return "HK_SHAPE_PHANTOM_CALLBACK";
	case _physlib_shape_type_convex_sweep: return "HK_SHAPE_UTILITY_CONVEX_SWEEP";
	// Diagnostics identify user types by slot, so even surface and empty use their generic names.
	case _physlib_shape_type_surface: return "HK_SHAPE_USER0";
	case _physlib_shape_type_user1: return "HK_SHAPE_USER1";
	case _physlib_shape_type_user2: return "HK_SHAPE_USER2";
	case _physlib_shape_type_empty: return "HK_SHAPE_USER3";
	case _physlib_shape_type_user4: return "HK_SHAPE_USER4";
	case _physlib_shape_type_user5: return "HK_SHAPE_USER5";
	case _physlib_shape_type_user6: return "HK_SHAPE_USER6";
	case _physlib_shape_type_user7: return "HK_SHAPE_USER7";
	}
	return "unknown";
}
