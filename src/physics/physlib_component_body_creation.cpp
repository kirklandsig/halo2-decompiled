// @flags /O2 /arch:SSE /Gr
// Creates rigid bodies for a physics component. Start with physlib_component_build_model_body for a group
// of shapes in a physics model. Use physlib_component_add_character_body for the single body of a living
// or fallen character. Keyframed bodies follow prescribed motion.
#include "object_kinds.h"
#include "base_definitions.h"
#include "physlib_components.h"
#include "layout_checks.h"
#include "physlib_matrix_compare.h"
#include "physlib_multisphere_query.h"
#include "physlib_reference.h"
#include <string.h>
#include "physlib_component_body_creation.h"
#include "physics_model_body_assembly.h"
#include "physics_part_tables.h"
#include "object_model_transforms.h"
#include "object_tag_definitions.h"
#include "physlib_rigid_body_factory.h"
#include "physlib_component_shape_sweeps.h"
#include "character_physics_walking.h"
#include "simulation_entity_create.h"
#include "bipeds.h"
#include "unit_record.h"
#include "object_datum.h"
#include "character_physics_records.h"
#include "biped_lunge_and_ragdoll.h"

#define k_physlib_component_sweep_width_fraction 0.85f

/* s_physics_rigid_body::flags_word. Only the first body of the group is tested here. */
#define k_rigid_body_unknown_flag_0 1
/* Bit 1 forces the group into the override layer (2). The world filter disables
   collisions between this layer and bipeds, vehicles, crates and machines.
   It also excludes the unassigned layer (13) and the creature layer (15). */
#define k_rigid_body_override_layer_bit 1

/* s_biped_movement::flags. */
#define k_character_physics_without_body_bit 5
#define k_character_physics_fallen_layer_bit 6

// The character has no entry in a physics model. The body list reads this byte as -1.
#define k_physlib_no_model_body 0xff

/* The flags or type in an object's s_object_header_datum. The sum of bytes matches the original's code. */
#define OBJECT_HEADER_BYTE(object_index, field) g_object_headers->data[((object_index) & k_object_pool_index_mask) * \
	(long)sizeof(s_object_header_datum) + (long)offsetof(s_object_header_datum, field)]

struct s_physics_model_owner;
struct s_physics_body_groups;
struct s_physlib_shape_wrapper;
class c_physlib_rigid_body;

// Builds one rigid body from the model parts that move together, fills result and returns true.
// physics_model_build_group_shape follows links that still hold after damage and pass the motion tests.
// It skips neighbors without bodies, those already visited and those whose first body is keyframed.
// Marks the nodes visited. NONE selects bodies without a node. An empty group gives no body and returns false.
// For crates the group's highest body level helps select the collision layer.
// @retail 0x1d5bf0
bool physlib_component_build_model_body(s_physlib_component *component, s_physics_model_owner *owner, char const *motion_kinds,
	bool uses_sweep, long node_index, long *highest_level, dword *visited_nodes, s_physics_body_groups *body_groups, s_physlib_model_body_result *result)
{
	bool is_built = false;
	char body_indices[k_maximum_model_rigid_bodies];
	long body_count = 0;
	bool is_anchored = false, records_impacts = true, has_phantom = false;
	real mass;
	s_physlib_vector4 mass_center;
	s_physlib_rotation inertia;
	c_physlib_reference_counted *shape = physics_model_build_group_shape(component, owner, motion_kinds, body_indices, &body_count,
		body_groups, node_index, visited_nodes, &mass, &mass_center, &inertia, &is_anchored, highest_level, &records_impacts, &has_phantom);
	if (shape)
	{
		// The model owner supplies the root pose and the matrices of its animated nodes.
		s_physics_model_tag *physics_model = ((s_physics_node_matrices *)owner)->physics_model_data;
		long first_body_index = body_indices[0];
		// Indexing the array directly changes the generated code for this group.
		s_physics_rigid_body *first_definition = (s_physics_rigid_body *)((byte *)physics_model->rigid_bodies +
			first_body_index * (long)sizeof(s_physics_rigid_body));
		// The first body sets the requested motion (2 to 5 movable, 6 keyframed, 7 fixed) unless a link to the
		// world fixes the group. The starting pose comes from its node or, without a node, the owner.
		long motion_kind = is_anchored ? (long)_physlib_motion_kind_fixed : motion_kinds[first_body_index];
		long collision_layer = physlib_component_select_collision_layer(component, motion_kind, owner, *highest_level, first_body_index);
		long first_node_index = first_definition->node_index;
		transform4x3f *node_matrix = first_node_index == NONE ? &((s_physics_node_matrices *)owner)->root_matrix :
			((s_physics_node_matrices *)owner)->bone_transforms + first_node_index;
		s_physlib_pose transform;
		transform.m_rotation.m_col0.set(node_matrix->forward.i, node_matrix->forward.j, node_matrix->forward.k);
		transform.m_rotation.m_col1.set(node_matrix->left.i, node_matrix->left.j, node_matrix->left.k);
		transform.m_rotation.m_col2.set(node_matrix->up.i, node_matrix->up.j, node_matrix->up.k);
		s_physlib_vector4 translation;
		translation.set(node_matrix->position.x, node_matrix->position.y, node_matrix->position.z);
		transform.m_translation = translation;

		word definition_flags = first_definition->flags_word;
		// This tests bit 0 of the first model body's flags or whether the object is a vehicle.
		// The meaning of bit 0 is unknown. The result is never read.
		// It is written this way to match the original's code.
		volatile bool is_flagged_or_vehicle;
		if ((definition_flags & k_rigid_body_unknown_flag_0) ||
			((1 << OBJECT_HEADER_BYTE(component->object_index, type)) & k_object_vehicle_flag))
			is_flagged_or_vehicle = true;
		else is_flagged_or_vehicle = false;

		// The body gets friction 1 and restitution 0. If the model has only one body, the factory can fold the
		// placement of a transform shape into the body's pose. The factory keeps the search tree when the
		// requested motion is fixed or keyframed.
		// uses_sweep then requests a sweep, which tests the space the body crosses during a physics step.
		// The factory returns a c_physlib_rigid_body. Components see it as a c_physlib_rigid_body_view.
		c_physlib_rigid_body_view *body = (c_physlib_rigid_body_view *)physlib_component_create_rigid_body(
			component, (s_physlib_shape_wrapper *)shape,
			physics_model->body_count == 1, motion_kind == _physlib_motion_kind_fixed || motion_kind == _physlib_motion_kind_keyframed,
			&mass_center, 1.0f, 0.0f,
			&inertia, mass, motion_kind, &transform, collision_layer, (bool)((definition_flags >> k_rigid_body_override_layer_bit) & 1),
			first_definition->linear_drag, first_definition->angular_drag);
		physlib_reference_remove(shape);
		if (uses_sweep)
			body = physlib_component_enable_body_sweep(body, (s_physlib_sweep_builder *)component, k_physlib_component_sweep_width_fraction);
		result->rigid_body = body;
		memcpy(result->model_body_indices, body_indices, body_count);
		result->can_record_impacts = records_impacts;
		result->model_body_count = body_count;
		is_built = true;
		// A phantom is a volume that tracks the objects overlapping it and can push them.
		if (has_phantom) component->flags |= k_physlib_component_has_phantom_flag;
	}
	return is_built;
}

/* The capsule or placed sphere of a character. Only shape_kind is called here. The functions before it keep
   its place in the virtual function table. */
class c_physlib_character_shape
{
public:
	virtual void unused_destructor_slot() = 0;
	virtual void unused_copy_name_slot() = 0;
	virtual void unused_set_name_slot() = 0;
	virtual void unused_get_type_descriptor_slot() = 0;
	virtual void unused_add_referenced_object_slot() = 0;
	virtual long shape_kind() = 0;
};

/* The motion of a character's body, for one call. The functions before set_inverse_inertia keep its place in
   the virtual function table of c_motion_dispatch in physlib_motion_base.h. */
class c_physlib_character_motion
{
public:
	virtual void unused_destructor_slot() = 0;
	virtual void unused_integrate_slot() = 0;
	virtual void unused_apply_accumulated_slot() = 0;
	virtual void unused_write_state_slot() = 0;
	virtual void unused_read_state_slot() = 0;
	virtual void unused_output_size_slot() = 0;
	virtual void unused_kind_code_slot() = 0;
	virtual void unused_set_mass_slot() = 0;
	virtual void unused_set_inverse_mass_slot() = 0;
	virtual void unused_get_inertia_local_slot() = 0;
	virtual void unused_inertia_in_world_space_slot() = 0;
	virtual void unused_set_inertia_slot() = 0;
	virtual void set_inverse_inertia(s_physlib_rotation *) = 0;
};

/* The result of the lookup below. */
struct s_character_shape_reference
{
	c_physlib_character_shape *living_collider;
};

// Returns the collision shape for a standing or crouched living character.
// Entry 0 is the standing shape and entry 1 the crouched shape.
// Capsules take precedence over the corresponding transformed spheres.
PRIVATE __forceinline s_character_shape_reference character_physics_get_living_shape(
	s_biped_movement *character_movement_settings, long is_crouched)
{
	long shape_index = (byte)is_crouched != 0;
	s_character_shape_reference reference;
	// The tag arrays hold untyped addresses. Both kinds expose the same shape_kind slot.
	// Indexing either array directly changes the code generated for the character body.
	if (character_movement_settings->pill_shapes.count)
		reference.living_collider = (c_physlib_character_shape *)
			((byte *)character_movement_settings->pill_shapes.address + shape_index * (long)sizeof(s_physics_capsule_element) +
				(long)offsetof(s_physics_capsule_element, capsule));
	else reference.living_collider = (c_physlib_character_shape *)
		((byte *)character_movement_settings->sphere_shapes.address + shape_index * (long)sizeof(s_physics_transformed_sphere) +
			(long)offsetof(s_physics_transformed_sphere, placement));
	return reference;
}

// Returns true when the body follows a point supplied by the animation.
// Both the animation and vertical animation modes use that point.
PRIVATE __forceinline bool character_physics_is_point_tracked(long physics_mode)
{
	return physics_mode == _biped_physics_animation || physics_mode == _biped_physics_vertical_animation;
}

// The same space after the motion header holds the fallen state or the point an animation moves.
struct s_character_body_state
{
	s_character_motion_header header;
	union
	{
		s_biped_ragdoll_state fallen;
		point3f tracked_point;
	};
};
CHECK_OFFSET(s_character_body_state, fallen, 0x10);
CHECK_OFFSET(s_character_body_state, tracked_point, 0x10);

// Builds the single body of a living or fallen character and adds it to the component. The component requests
// contact tracking, but a fixed body gets no contact listener. The body does not turn.
// Only fallen characters have friction.
// The body has no restitution and no linear or angular drag, and it does not use the override layer.
// k_character_physics_fallen_layer_bit puts both states in the layer of fallen characters (10).
// With k_character_physics_without_body_bit there is no body and the component's main body index becomes NONE.
// @retail 0x1d6d00
void __stdcall physlib_component_add_character_body(s_physlib_component *component, s_biped_movement *character_movement_settings, byte *physics_state,
	long living_layer, long fallen_layer, bool is_crouched, bool is_fallen)
{
	// Living characters ignore pushes from moving surfaces.
	if (!is_fallen) component->flags |= k_physlib_component_ignores_surface_velocity_flag;
	else component->flags &= ~k_physlib_component_ignores_surface_velocity_flag;
	dword physics_flags = character_movement_settings->flags;
	if ((bool)((physics_flags >> k_character_physics_fallen_layer_bit) & 1))
		fallen_layer = living_layer = _physlib_collision_layer_biped_fallen;
	if ((bool)((physics_flags >> k_character_physics_without_body_bit) & 1))
	{
		component->main_rigid_body_index = (char)NONE;
		return;
	}
	long owner_object_index = component->object_index;
	// In the active set the body requests mean velocity motion (5), which advances it with the solver's
	// mean velocities. Outside the active set the header's active flag (bit 0) is clear, which adds 2 and gives
	// fixed motion (7). The object's own flag can still force fixed motion.
	long motion_kind = (~((long)OBJECT_HEADER_BYTE(owner_object_index, flags) << 1) & 2) |
		(long)_physlib_motion_kind_mean_velocity;
	transform4x3f matrix = *g_real_math_identity_matrix4x3;
	byte no_model_body = k_physlib_no_model_body;
	s_physlib_vector4 working_vector;
	working_vector.set(0.0f, 0.0f, 0.0f);
	c_physlib_character_shape *shape;
	// The fallen state selects a sphere from the dead_sphere_shapes tag array.
	if (is_fallen) shape = (c_physlib_character_shape *)
		&((s_physics_transformed_sphere *)character_movement_settings->dead_sphere_shapes.address)[
			((s_character_body_state *)physics_state)->fallen.sphere_shape_index].placement;
	else shape = character_physics_get_living_shape(character_movement_settings, is_crouched).living_collider;
	s_physlib_rotation zero_inverse_inertia;
	zero_inverse_inertia.m_col0 = working_vector;
	zero_inverse_inertia.m_col1 = working_vector;
	zero_inverse_inertia.m_col2 = working_vector;

	// Living characters skip the component's gravity. Walking applies its own.
	if (!is_fallen) component->flags |= k_physlib_component_ignores_gravity_flag;
	else component->flags &= ~k_physlib_component_ignores_gravity_flag;
	component->flags |= k_physlib_component_tracks_contacts_flag | k_physlib_component_rotation_locked_flag |
		k_physlib_component_single_root_body_flag;
	// While an animation moves the character, the mode's state begins with the point that the body follows.
	if (character_physics_is_point_tracked(((s_character_body_state *)physics_state)->header.mode)) component->flags |= k_physlib_component_point_tracked_flag;
	else component->flags &= ~k_physlib_component_point_tracked_flag;
	if (character_physics_is_point_tracked(((s_character_body_state *)physics_state)->header.mode))
		matrix.position = ((s_character_body_state *)physics_state)->tracked_point;
	else
	{
		object_get_world_position(owner_object_index, &matrix.position);
		if ((1 << OBJECT_HEADER_BYTE(owner_object_index, type)) & k_object_biped_flag)
		{
			real lunge_offset;
			if (biped_get_lunge_height_offset(component->object_index, &lunge_offset)) matrix.position.z -= lunge_offset;
		}
	}
	s_physlib_pose transform;
	transform.m_rotation.m_col0.m_quad.m128_f32[0] = matrix.forward.i;
	transform.m_rotation.m_col0.m_quad.m128_f32[1] = matrix.forward.j;
	transform.m_rotation.m_col0.m_quad.m128_f32[2] = matrix.forward.k;
	transform.m_rotation.m_col1.m_quad.m128_f32[0] = matrix.left.i;
	transform.m_rotation.m_col1.m_quad.m128_f32[1] = matrix.left.j;
	transform.m_rotation.m_col1.m_quad.m128_f32[2] = matrix.left.k;
	transform.m_rotation.m_col2.m_quad.m128_f32[0] = matrix.up.i;
	transform.m_rotation.m_col2.m_quad.m128_f32[1] = matrix.up.j;
	transform.m_rotation.m_col2.m_quad.m128_f32[2] = matrix.up.k;
	working_vector.set(matrix.position.x, matrix.position.y, matrix.position.z);
	transform.m_rotation.m_col0.m_quad.m128_f32[3] = 0.0f;
	transform.m_rotation.m_col1.m_quad.m128_f32[3] = 0.0f;
	transform.m_rotation.m_col2.m_quad.m128_f32[3] = 0.0f;
	transform.m_translation = working_vector;
	// The shape kind selects the fields that give the center of mass. A capsule uses its midpoint,
	// a transformed shape its translation, and other shapes the origin.
	if (shape->shape_kind() == _physlib_shape_type_capsule)
	{
		__m128 half = _mm_set_ss(0.5f);
		working_vector.m_quad = _mm_mul_ps(_mm_shuffle_ps(half, half, k_physlib_splat_x),
			_mm_add_ps(((c_physics_capsule_shape *)shape)->endpoint_a, ((c_physics_capsule_shape *)shape)->endpoint_b));
	}
	else if (shape->shape_kind() == _physlib_shape_type_transform)
		working_vector.m_quad = ((c_physics_transform_shape *)shape)->transform[k_physlib_transform_translation_column];
	else
	{
		working_vector.m_quad.m128_f32[0] = g_real_math_origin3d->x;
		working_vector.m_quad.m128_f32[1] = g_real_math_origin3d->y;
		working_vector.m_quad.m128_f32[2] = g_real_math_origin3d->z;
		working_vector.m_quad.m128_f32[3] = 0.0f;
	}
	long collision_layer;
	real friction;
	if (is_fallen) { collision_layer = fallen_layer; friction = 1.0f; }
	else { collision_layer = living_layer; friction = 0.0f; }
	// The factory does not fold a sphere's placement into the body's pose. The option to keep a search tree
	// makes no difference here, since character shapes have none. The pose keeps its identity rotation, so the factory
	// also uses that matrix for the initial inertia.
	c_physlib_rigid_body_view *body = (c_physlib_rigid_body_view *)physlib_component_create_rigid_body(component, (s_physlib_shape_wrapper *)shape, false, false,
		&working_vector, friction, 0.0f, &transform.rotation_part(), character_movement_settings->mass,
		motion_kind, &transform, collision_layer, false, 0.0f, 0.0f);
	// Zero inverse inertia prevents collisions from turning the body.
	if (!body->m_fixed) ((c_physlib_character_motion *)body->m_motion)->set_inverse_inertia(&zero_inverse_inertia);

	// Bodies that follow an animation point skip the sweep. The width fraction sets its speed threshold.
	if (!(bool)((component->flags >> k_physlib_component_point_tracked_bit) & 1))
		body = physlib_component_enable_body_sweep(
			body, (s_physlib_sweep_builder *)component, k_physlib_component_sweep_width_fraction);
	physlib_component_rigid_body_add(body, component, &no_model_body, 1, true);
	component->main_rigid_body_index = 0;
}
