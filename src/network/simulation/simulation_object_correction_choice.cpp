// @flags /O2 /arch:SSE /Gr
/* Decides how an object is brought to a position that came over the network: at once, by its physics, or not at all.
   simulation_object_choose_correction makes the choice, and simulation_object_correct_motion in
   simulation_object_motion.cpp carries it out.
   The file also has the destructor of the counted objects that the physics shapes are built on. The choice needs one such
   shape, a capsule, for a single test. */

#include "map_physics_shapes.h"
#include "object_kinds.h"
#include "object_tag_definitions.h"
#include "physlib_shape_type_names.h"
#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "physlib_object_base.h"
#include "counted_reference_objects.h"
#include "simulation_object_correction_choice.h"
#include "simulation_entity_create.h"
#include "game_physlib_world.h"
#include "simulation_objects.h"
#include "game_loop.h"
#include "unit_record.h"
#include "shape_query_base.h"
#include "physics_model_body_assembly.h"
#include "physics_part_tables.h"
#include "value_limits.h"

// The parts of size_and_flags in c_reference_object: whether the physics library has a name for the object, and its size.
enum
{
	k_registered_name_flag = 0x8000,
	k_reference_size_mask = 0x7fff
};

// These limits measure the difference between the current and reported positions in world units.
// An error up to the small limit can select steering for a biped, vehicle or crate.
// A locally controlled unit accepts the host's position only beyond its large limit.
// The host rejects a player's reported position beyond the large limit for that object.
#define k_small_error 0.2f
#define k_nonsteering_biped_small_error 0.8f
#define k_lethal_hit_small_error 1.5f
#define k_large_error 2.0f
#define k_vehicle_large_error 5.0f
#define k_local_unit_large_error 3.0f
#define k_local_vehicle_large_error 8.0f

// @retail 0xa9f20 deleting c_reference_object

// Takes the object out of the physics library's registry of names if it has a name.
// @retail 0xdc370
c_reference_object::~c_reference_object()
{
	if (size_and_flags & k_registered_name_flag)
	{
		size_and_flags &= (long)k_reference_size_mask;
		((c_physlib_object_base *)(void *)this)->c_physlib_object_base::set_name(false);
	}
}

// Destroys the temporary capsule. It owns nothing. Its base takes care of the name.
c_physlib_temporary_capsule::~c_physlib_temporary_capsule()
{
}

// Builds the object's world transform for the contact test.
// The function is declared inline to match the original's code.
inline transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);

/* The biped definition supplies the shapes for the contact test. part_table covers the start of biped.physics in
   s_biped_definition (object_tag_definitions.h), up to the end of its three lists of shapes. */
struct s_biped_shapes_definition_view
{
	byte unknown000[offsetof(s_biped_definition, biped.physics)];
	s_tag_shape_table part_table;
};

// Chooses what to do with a motion that arrived for an object: ignore it, move the object at once or steer it there with
// its physics. Returns an e_motion_correction. motion_source tells whose motion it is (e_motion_source).
// @retail 0xa9f70
long __stdcall simulation_object_choose_correction(long object_index, long motion_source, point3f const *position)
{
	s_object_view *object = ((s_simulation_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
	bool above_large_limit = false;
	bool above_small_limit = false;
	point3f current;
	object_get_world_position(object_index, &current);
	bool is_vehicle = (bool)(((dword)(1 << object->type) >> _object_kind_vehicle) & 1);

	if (position)
	{
		real small_limit = k_small_error;
		// Allow more drift for a biped that cannot be steered: one that is dead on the ground, plays a death animation
		// or was hit in a lethal region.
		if (biped_skips_steering(object_index))
		{
			s_unit_record *unit = (s_unit_record *)OBJECT_DATUM_AT(object_index);
			small_limit = field_bit_test(unit->state_flags, _unit_hit_lethal_region_bit) ?
				k_lethal_hit_small_error : k_nonsteering_biped_small_error;
		}

		// Tolerate larger errors on vehicles and on units controlled here.
		real large_limit;
		if (motion_source == _motion_for_local_unit)
		{
			large_limit = is_vehicle ? k_local_vehicle_large_error : k_local_unit_large_error;
		}
		else
		{
			large_limit = is_vehicle ? k_vehicle_large_error : k_large_error;
		}

		// The position difference is computed twice to match the original's code.
		// An error exactly at either limit is within it.
		vector3f delta;
		vector3d_from_points3d(&current, position, &delta);
		above_large_limit = delta.i * delta.i + delta.j * delta.j + delta.k * delta.k > large_limit * large_limit;
		vector3d_from_points3d(&current, position, &delta);
		above_small_limit = delta.i * delta.i + delta.j * delta.j + delta.k * delta.k > small_limit * small_limit;
	}

	// Attached objects follow their parents. Otherwise the source of the motion determines which errors to accept.
	long selection;
	bool check_steering_support = false;
	if (object->parent_index == NONE)
	{
		switch (motion_source)
		{
		// Move the object to the host's position at once if the error exceeds the small limit.
		case _motion_from_host:
			if (!above_small_limit)
			{
				check_steering_support = true;
			}
			else
			{
				selection = _correction_move_at_once;
			}
			break;
		// Accept only large corrections from the host for a locally controlled unit.
		case _motion_for_local_unit:
			selection = above_large_limit ? _correction_move_at_once : _correction_ignore;
			break;
		// Reject large jumps reported by the controlling player.
		case _motion_from_controlling_player:
			if (above_large_limit)
			{
				selection = _correction_ignore;
			}
			else if (!above_small_limit)
			{
				check_steering_support = true;
			}
			else
			{
				selection = _correction_move_at_once;
			}
			break;
		default:
			__assume(0);
		}
	}
	else
	{
		selection = _correction_ignore;
	}

	// A small error is steered away, and a missing position counts as no error. Only bipeds, vehicles and crates can steer.
	// Other objects move at once. simulation_object_correct_motion does nothing for a choice to steer if both velocities are
	// absent or biped_skips_steering returns true.
	if (check_steering_support)
	{
		s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
		dword mask = 1 << header->type;
		selection = _correction_steer;
		if (!((mask & k_object_unit_mask) || (mask & k_object_crate_flag)))
		{
			selection = _correction_move_at_once;
		}
	}

	// A client of a distributed game, in which the host decides, skips this test. Every other machine
	// tests an immediate biped move if the first shape is a capsule. Contact at
	// the proposed position changes the choice to steering. The test excludes the biped itself.
	if (g_current_game->simulation_mode != _simulation_distributed_client && position)
	{
		if (((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].type == _object_kind_biped &&
			selection == _correction_move_at_once)
		{
			// The contact test looks up the biped again to match the original's code.
			s_object_common_datum *biped = OBJECT_DATUM_AT(object_index);
			s_biped_shapes_definition_view *definition =
				(s_biped_shapes_definition_view *)g_tag_instances[biped->definition_index & k_tag_index_mask].bytes;
			c_shape_query_base *shape = (c_shape_query_base *)definition->part_table.get_shape(0);
			if (shape->shape_kind() == _physlib_shape_type_capsule)
			{
				c_physlib_temporary_capsule const *capsule_shape = (c_physlib_temporary_capsule const *)shape;
				real margin = g_physlib_contact_margin + k_capsule_clearance;
				bool hit;
				{
					c_physlib_temporary_capsule capsule(&capsule_shape->first_point, &capsule_shape->second_point,
						MAX(g_physlib_contact_margin, capsule_shape->radius - margin));
					transform4x3f matrix;
					object_compute_world_transform(object_index, &matrix);
					matrix.position = *position;
					hit = physlib_shape_has_contact(&matrix, &capsule,
						biped->physlib_component_index, _collision_layer_biped);
				}
				if (hit)
				{
					selection = _correction_steer;
				}
			}
		}
	}
	return selection;
}
