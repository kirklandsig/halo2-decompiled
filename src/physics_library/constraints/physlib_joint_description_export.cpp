// @flags /O2 /Ob1 /GL-
// Hinge and ragdoll joints export their current pivots, axes and any limits into descriptions.
// Each joint type has a descriptor that points to its export function.
// This file also handles changes to ragdoll friction and releases constraint storage.
#include "physlib_joint_descriptions.h"
#include "physlib_contact_constraint_sizes.h"
#include "physlib_joint_description_export.h"

s_physlib_type_descriptor_storage g_physlib_ragdoll_type;
s_physlib_type_descriptor_storage g_physlib_limited_hinge_type;
s_physlib_type_descriptor_storage g_physlib_hinge_type;

// @retail 0x3128f0
void *c_physlib_ragdoll::get_type_descriptor()
{
	return &g_physlib_ragdoll_type;
}

// @retail 0x313310
void *c_physlib_limited_hinge::get_type_descriptor()
{
	return &g_physlib_limited_hinge_type;
}

// @retail 0x313b20
void *c_physlib_hinge::get_type_descriptor()
{
	return &g_physlib_hinge_type;
}

// If construction fails, the compiler calls operator delete to free the constraint.
// This function matches that operator and uses the stored block size.
// @retail 0x312900
void __cdecl physlib_constraint_free_storage(void *object)
{
	g_physlib_block_allocator->release_block(object,
		((c_physlib_constraint *)object)->size_and_flags, c_physlib_constraint::block_category);
}

// Copies both body pointers, priority, pivots, twist and plane axes, angular limits and friction.
// @retail 0x312ab0
void c_physlib_ragdoll::export_description(s_physlib_ragdoll_description *description) const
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

// Copies the hinge frames, angle limits and friction along with the body pointers and priority.
// @retail 0x3134a0
void c_physlib_limited_hinge::export_description(s_physlib_limited_hinge_description *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
	description->axle_a = axle_a;
	description->axle_b = axle_b;
	description->perpendicular_a = perpendicular_a;
	description->reference_a = reference_a;
	description->reference_b = reference_b;
	description->angle_min = angle_min;
	description->angle_max = angle_max;
	description->friction = friction;
}

// Copies both body pointers, priority, pivots and axes of a free hinge.
// @retail 0x313c50
void c_physlib_hinge::export_description(s_physlib_hinge_description *description) const
{
	export_base(description);
	description->pivot_a = pivot_a;
	description->pivot_b = pivot_b;
	description->first_perpendicular_a = first_perpendicular_a;
	description->second_perpendicular_a = second_perpendicular_a;
	description->axle_b = axle_b;
}

// @retail 0x3128d0
void __cdecl physlib_ragdoll_export_description(c_physlib_ragdoll const *object,
	s_physlib_ragdoll_description *description)
{
	object->export_description(description);
}

// @retail 0x3132f0
void __cdecl physlib_limited_hinge_export(c_physlib_limited_hinge const *object, s_physlib_limited_hinge_description *description)
{
	object->export_description(description);
}

// @retail 0x313b00
void __cdecl physlib_hinge_export_description(c_physlib_hinge const *object, s_physlib_hinge_description *description)
{
	object->export_description(description);
}

// Sets the ragdoll joint's friction. If the joint has an owner, also updates the owner's solver storage totals.
// The owner is the simulation island, a group of bodies that the solver handles together.
// Any nonzero friction reserves three extra solver results. Only positive friction uses them.
// @retail 0x312b80
void c_physlib_ragdoll::set_friction(float friction_strength)
{
	if (owner)
	{
		// The owner takes the same constraint prefix for joints and contacts.
		s_physlib_constraint_info sizes;
		info(&sizes);
		((s_physlib_constraint_owner *)owner)->remove((s_physlib_contact_constraint_prefix *)this,
			&sizes);
		friction = friction_strength;
		info(&sizes);
		((s_physlib_constraint_owner *)owner)->add((s_physlib_contact_constraint_prefix *)this,
			&sizes);
	}
	else
		friction = friction_strength;
}
