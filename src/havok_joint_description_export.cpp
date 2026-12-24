// @flags /O2 /Ob1 /GL-
#include "joint_descriptions_312920.h"
#include "havok_constraint_aggregate.h"

// Mutable registration records are initially zero; neighbouring records are
// 0x28 bytes apart. These accessors do not inspect their internal fields.
struct s_havok_joint_class_record { unsigned char opaque[0x28]; };
s_havok_joint_class_record g_havok_ragdoll_type;
s_havok_joint_class_record g_havok_limited_hinge_type;
s_havok_joint_class_record g_havok_hinge_type;

// @retail 0x3128f0
void *c_havok_ragdoll::v3() { return &g_havok_ragdoll_type; }
// @retail 0x313310
void *c_havok_limited_hinge::v3() { return &g_havok_limited_hinge_type; }
// @retail 0x313b20
void *c_havok_hinge::v3() { return &g_havok_hinge_type; }

// Returns the memory of a constraint to the physics allocator using its stored size.
// @retail 0x312900
void __cdecl havok_constraint_free_storage(void *object)
{
	g_havok_block_allocator->release_block(object, ((c_havok_constraint *)object)->flags, 0x27);
}

// @retail 0x312ab0
void c_havok_ragdoll::export_description(s_havok_ragdoll_description *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
	description->twist_b = plane_a;
	description->plane_b = plane_b;
	description->twist_a = twist_a;
	description->plane_a = twist_b;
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
	description->perp_b = perp_b;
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
	description->axle_a = axle_a;
	description->perpendicular_a = perpendicular_a;
	description->axle_b = axle_b;
}

// Copies ragdoll pivots, axes, swing and twist limits and friction into a description.
// @retail 0x3128d0
void __cdecl havok_ragdoll_export_description(c_havok_ragdoll const *object, s_havok_ragdoll_description *description)
{
	object->export_description(description);
}
// Copies the hinge pivots, axes, reference, angular limits and friction into a description.
// @retail 0x3132f0
void __cdecl havok_limited_hinge_export(c_havok_limited_hinge const *object, s_havok_limited_hinge_description *description)
{
	object->export_description(description);
}
// Copies the hinge pivots, axles and perpendicular direction into a description.
// @retail 0x313b00
void __cdecl havok_hinge_export_description(c_havok_hinge const *object, s_havok_hinge_description *description)
{
	object->export_description(description);
}

// Refresh the owner's solver storage when friction changes its row count.
// @retail 0x312b80
void c_havok_ragdoll::set_strength(float strength)
{
	if (owner)
	{
		s_havok_constraint_info sizes;
		info(&sizes);
		((s_havok_constraint_owner *)owner)->remove((s_havok_contact_constraint_prefix *)this,
			(s_havok_constraint_sizes const *)&sizes);
		friction = strength;
		info(&sizes);
		((s_havok_constraint_owner *)owner)->add((s_havok_contact_constraint_prefix *)this,
			(s_havok_constraint_sizes const *)&sizes);
	}
	else
		friction = strength;
}
