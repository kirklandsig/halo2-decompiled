// @flags /O2 /Ob1 /GL-
// Hinge and ragdoll joints export their current pivots, axes and limits for the game to save.
#include "havok_joint_descriptions.h"
#include "havok_contact_constraint_sizes.h"
#include "havok_joint_description_export.h"

enum
{
	k_joint_class_record_size = 0x28
};

// At startup, havok_class_descriptors.cpp constructs each joint's type descriptor in this storage.
struct s_havok_joint_class_record
{
	unsigned char opaque[k_joint_class_record_size];
};

s_havok_joint_class_record g_havok_ragdoll_type;
s_havok_joint_class_record g_havok_limited_hinge_type;
s_havok_joint_class_record g_havok_hinge_type;

// @retail 0x3128f0
void *c_havok_ragdoll::get_type_descriptor()
{
	return &g_havok_ragdoll_type;
}

// @retail 0x313310
void *c_havok_limited_hinge::get_type_descriptor()
{
	return &g_havok_limited_hinge_type;
}

// @retail 0x313b20
void *c_havok_hinge::get_type_descriptor()
{
	return &g_havok_hinge_type;
}

// Returns the memory of a constraint to the physics allocator using its stored size.
// @retail 0x312900
void __cdecl havok_constraint_free_storage(void *object)
{
	g_havok_block_allocator->release_block(object,
		((c_havok_constraint *)object)->size_and_flags, c_havok_constraint::block_category);
}

// @retail 0x312ab0
void c_havok_ragdoll::export_description(s_havok_ragdoll_description *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
	description->twist_axis_a = twist_axis_a;
	description->twist_axis_b = twist_axis_b;
	description->plane_axis_a = plane_axis_a;
	description->plane_axis_b = plane_axis_b;
	description->cone_limit = cone_limit;
	description->plane_low = plane_low;
	description->plane_high = plane_high;
	description->twist_low = twist_low;
	description->twist_high = twist_high;
	description->friction = friction;
}

// @retail 0x3134a0
void c_havok_limited_hinge::export_description(s_havok_limited_hinge_description *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
	description->axle_a = axle_a;
	description->axle_b = axle_b;
	description->perp_a = perp_a;
	description->reference_a = reference_a;
	description->reference_b = reference_b;
	description->angle_min = angle_min;
	description->angle_max = angle_max;
	description->friction = friction;
}

// @retail 0x313c50
void c_havok_hinge::export_description(s_havok_hinge_description *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
	description->first_perpendicular_a = first_perpendicular_a;
	description->second_perpendicular_a = second_perpendicular_a;
	description->axle_b = axle_b;
}

// @retail 0x3128d0
void __cdecl havok_ragdoll_export_description(c_havok_ragdoll const *object, s_havok_ragdoll_description *description)
{
	object->export_description(description);
}

// @retail 0x3132f0
void __cdecl havok_limited_hinge_export(c_havok_limited_hinge const *object, s_havok_limited_hinge_description *description)
{
	object->export_description(description);
}

// @retail 0x313b00
void __cdecl havok_hinge_export_description(c_havok_hinge const *object, s_havok_hinge_description *description)
{
	object->export_description(description);
}

// Any nonzero friction reserves three extra solver results. Remove the old sizes from the
// owner's totals before changing friction, then add the new sizes.
// @retail 0x312b80
void c_havok_ragdoll::set_strength(float strength)
{
	if (owner)
	{
		s_havok_constraint_info sizes;
		info(&sizes);
		((s_havok_constraint_owner *)owner)->remove((s_havok_contact_constraint_prefix *)this,
			(s_havok_constraint_info const *)&sizes);
		friction = strength;
		info(&sizes);
		((s_havok_constraint_owner *)owner)->add((s_havok_contact_constraint_prefix *)this,
			(s_havok_constraint_info const *)&sizes);
	}
	else
		friction = strength;
}
