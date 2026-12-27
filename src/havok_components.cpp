// @flags /O2 /Ob1 /arch:SSE /Gr
// The game's Havok components, one for each object that has rigid bodies in Havok (a third-party physics
// library): how they are made and freed, how the game reads, moves and pushes their bodies, and how it keeps
// their joints, contacts and overlaps with phantoms (volumes that can push other bodies).
// The contact listener calls havok_component_refresh_pair_contacts after the solver points change.
// Keyframed bodies follow prescribed motion. Restitution determines how much a contact bounces.
// Start at havok_component_new, then havok_component_build_for_object.
// havok_component_update_node_matrices copies body poses to the model's nodes.
// havok_component_find_clear_position searches for a place where a body fits.
// havok_phantom_compute_velocity_change controls the push or turn from a phantom.
// havok_body_update_surface_velocity combines conveyor speeds for a body touching several surfaces.
#include "layout_checks.h"
#include "havok_matrix_compare.h"
#include "havok_floating_point.h"
#include "angles.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "scratch_pose.h"
#include "havok_body_motion_control.h"
#include "object_datum.h"
#include "slot_handler.h"
#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "data_array.h"
#include "havok_body_mass.h"
#include "havok_components.h"
#include "havok_node_states.h"
#include "physics_model_body_groups.h"
#include "havok_transform_query_volume.h"
#include <string.h>
#include <math.h>
#include <new>
#include <float.h>
#include "havok_reference.h"
#include "boundary_overlap_listener.h"
#include "havok_swept_shape.h"
#include "physics_model_body_assembly.h"
#include "havok_closest_hit_collector.h"
#include "model_tag.h"
#include "physics_allocator.h"
#include "map_tags_and_load_progress.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "havok_joint_types.h"
#include "havok_joint_descriptions.h"

#include "x87_round.h"
#include "havok_growable_array.h"
#include "bipeds.h"
#include "matrix_products.h"
#include "object_transforms.h"
#include "record_pool.h"
#include "havok_scenery_map.h"
#include "havok_component_removal.h"
#include "havok_component_model_bodies.h"
#include "havok_component_biped_bodies.h"
#include "game_havok_world.h"
#include "havok_component_insertion.h"
#include "havok_contact_properties.h"
#include "havok_body_drive_to_pose.h"
#include "matrix4x3.h"
#include "breakable_surface_groups.h"
#include "structure_surface_velocity.h"
#include "game_state_module_callbacks.h"
#include "impacts.h"
#include "object_memory_and_update.h"
#include "vehicles.h"
#include "havok_world_body_access.h"
#include "havok_component_body_creation.h"
#include "collision_queries.h"
#include "structure_location.h"
#include "object_tag_definitions.h"
#include "creature_datum.h"
#include "havok_quaternions.h"
#include "havok_component_constraints.h"
#include "havok_phantom_forces.h"
#include "havok_bounded_ray.h"
#include "value_limits.h"
#include "havok_bsp_surface_keys.h"
#include "havok_shape_extents.h"
#include "havok_collection_agent.h"
#include "havok_world_object.h"
#include "unit_record.h"
#include "physics_globals.h"
#include "havok_component_query_volumes.h"
#include "object_queries.h"
#include "vector_magnitudes.h"
#include "float_rounding.h"
#include "port_differences.h"

enum
{
	k_havok_component_alignment_bits = 4,

	k_maximum_component_contacts = 28,
	k_conveyor_material_limit = 3,

	_phantom_function_active = 0xa000693,
	_phantom_function_speed_ratio = 0xd000691,
	_phantom_function_activity = 0xd000692,

	_surface_velocity_none = 0,
	_surface_velocity_direct = 1,
	_surface_velocity_supported = 2,

	_character_physics_fallen = 3
};

#define k_havok_small_bytes_initial_capacity_and_flags 0x80000004
#define k_havok_cache_tag_memory_base 0x80061000

#define k_havok_component_machine_flag 0x80
#define k_havok_component_has_movable_body_flag 0x8000
#define k_havok_component_built_active_flag 0x20000
#define k_havok_component_has_replacement_body_flag 0x80000
#define k_havok_component_using_replacement_body_flag 0x100000

#define k_phantom_rule_exclude_players_flag 8
#define k_phantom_rule_exclude_non_players_flag 16
#define k_phantom_rule_exclude_depleted_bipeds_flag 0x08000000
#define k_phantom_rule_object_type_bit_offset 5

#define k_havok_contact_moving_surface_bit 5
#define k_havok_contact_moving_surface_flag (1 << k_havok_contact_moving_surface_bit)

#define k_havok_orientation_size_shift 5
CHECK_SIZE(rigid_transform_scaled, 1 << k_havok_orientation_size_shift);

#define k_placement_direction_count 27
#define k_placement_downward_direction_count 9

#define k_object_skip_physics_bounds_flag 2
#define k_crate_low_body_level_flag 1
#define k_phantom_byte_maximum 255.0f
#define k_phantom_zero_threshold 0.001f
#define k_conveyor_support_dot 0.25f
#define k_conveyor_speed_scale 2.5f
#define k_havok_bounds_margin 0.001f
#define k_havok_maximum_linear_speed 100.0f
#define k_havok_maximum_angular_speed 50.0f
#define k_collision_damage_impulse_threshold 0.4f
#define k_conveyor_push_speed_fraction 0.6f
#define k_conveyor_push_minimum_speed_squared 0.0000010000001f
#define k_conveyor_push_impulse_fraction 0.2f

// Appends a joint to the component's constraint list with no linked impact.
// Read the type and definition index through their addresses to match the original build.
// @retail 0x1d0150
void havok_component_add_constraint(s_havok_component *component, s_havok_constraint_entities *constraint, short constraint_type, short definition_index)
{
	short const *constraint_type_reference = &constraint_type;
	short const *kept_definition_index = &definition_index;
	s_havok_component_constraint entry;
	entry.constraint_type = *constraint_type_reference;
	entry.definition_index = *kept_definition_index;
	entry.impact_index = NONE;
	entry.constraint = constraint;
	s_havok_component_constraint_array *array = &component->constraints;
	if (array->size == (array->capacity_and_flags & k_havok_array_capacity_mask))
		havok_array_double_capacity(array, sizeof(entry));
	s_havok_component_constraint *destination = &array->data[array->size++];
	*destination = entry;
}

// The object header leads to the object, its definition and then its model tags.
// These lookups stay written out to match the original's code.
struct s_component_object_transform_view
{
	long definition_index;
};

struct s_component_transform_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_component_object_transform_view *object;
};

struct s_component_transform_definition
{
	byte unknown00[0x38];
	long model_index;
};

struct s_component_transform_node
{
	byte unknown00[0x28];
	transform4x3f transform;
	byte unknown5c[4];
};

struct s_component_transform_render_model
{
	byte unknown00[0x4c];
	s_component_transform_node *nodes;
};

void havok_component_body_to_object(s_havok_component *component, transform4x3f const *matrix, transform4x3f *result);

// Writes the object's world matrix. Uses the main body's matrix when available and the object's
// world matrix otherwise. Both pass through havok_component_body_to_object.
// @retail 0x1d4360
void havok_component_object_matrix_get(s_havok_component *component, transform4x3f *result)
{
	transform4x3f matrix;
	short rigid_body_index = havok_component_main_rigid_body_index_get(component);
	if (rigid_body_index != NONE)
	{
		component->rigid_body_matrix_get(rigid_body_index, &matrix);
	}
	else
	{
		object_compute_world_transform(component->object_index, &matrix);
	}
	havok_component_body_to_object(component, &matrix, result);
}

// Converts a body matrix to the object's world matrix. For a single root body, adds the biped's
// lunge height offset if available. Otherwise, if the main body has a model node, applies that
// node's transform. With neither adjustment, copies the input matrix unchanged.
// @retail 0x1d43d0
void havok_component_body_to_object(s_havok_component *component, transform4x3f const *matrix, transform4x3f *result)
{
	// The indirect read of the output pointer matches the original's code.
	transform4x3f *const *result_reference = &result;
	result = *result_reference;
	if (TEST_FIELD_BIT(component->is_single_root_body))
	{
		*result = *matrix;
		long object_index = component->object_index;
		if ((1 << ((s_component_transform_header *)g_object_headers->data)[
			object_index & k_record_pool_index_mask].type) & k_object_biped_flag)
		{
			real lunge_offset;
			if (biped_get_lunge_height_offset(object_index, &lunge_offset))
				result->position.z += lunge_offset;
		}
	}
	else if (havok_component_main_rigid_body_index_get(component) != NONE)
	{
		*result = *matrix;
		if (component->main_body_node_index != NONE)
		{
			s_component_object_transform_view *object =
				((s_component_transform_header *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
			s_component_transform_definition *definition =
				(s_component_transform_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
			s_model_tag_view *model =
				(s_model_tag_view *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes;
			s_component_transform_render_model *render_model =
				(s_component_transform_render_model *)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
			matrix4x3_concatenate(result, &render_model->nodes[component->main_body_node_index].transform, result);
		}
	}
	else
	{
		*result = *matrix;
	}
}

// Initialization takes the contact ID as a signed short and the surface flags as a char.
struct s_component_contact_view
{
	short contact_id;
	byte unknown02[2];
	long shape_key;
	long impact_index;
	long surface_index;
	short material_a;
	short material_b;
	long component_b;
	long object_index_b;
	byte position_normal_and_separation[0x38 - 0x1c];
	real impulse;
	real friction;
	real restitution;
	char surface_flags;
	char rigid_body_index_a;
	char rigid_body_index_b;
	byte unknown47;
};

// Starts a contact between entity_a and entity_b with no impact or impulse. The physics library supplies
// contact_id, and a key of NONE selects object_index.
// @retail 0x1cf400
void havok_component_contact_initialize(s_component_contact_view *entry, short contact_id, long surface_index, long key,
	hkEntity *entity_a, hkEntity *entity_b, long object_index, char surface_flags, real friction, real restitution,
	short material_a, short material_b)
{
	entry->contact_id = contact_id;
	entry->shape_key = key;
	entry->impact_index = NONE;
	entry->surface_index = surface_index;
	entry->material_a = material_a;
	entry->material_b = material_b;
	entry->component_b = havok_entity_property_get(entity_b, HAVOK_PROPERTY_COMPONENT_INDEX);
	long owner_index;
	if (key != NONE)
	{
		long mapped_index = NONE;
		long key_index = key & k_level_key_index_mask;
		// The top three bits select the shape key kind. Scenery keys map to objects through g_havok_scenery_map.
		long shape_key_kind = (dword)key >> k_level_key_kind_shift;
		if (shape_key_kind == _level_key_kind_physics_scenery || shape_key_kind == _level_key_kind_collision_scenery)
			mapped_index = g_havok_scenery_map[key_index];
		owner_index = mapped_index;
	}
	else
		owner_index = object_index;
	entry->object_index_b = owner_index;
	entry->impulse = 0.0f;
	entry->friction = friction;
	entry->restitution = restitution;
	entry->surface_flags = surface_flags;
	entry->rigid_body_index_a = (char)havok_entity_property_get(entity_a, HAVOK_PROPERTY_RIGID_BODY_INDEX);
	entry->rigid_body_index_b = (char)havok_entity_property_get(entity_b, HAVOK_PROPERTY_RIGID_BODY_INDEX);
}

// Returns true if the key selects a phantom setting and writes its value. The setting is the on/off
// state, speed ratio or activity. All three range from 0 to 1. positive tells whether the value
// exceeds zero. An unknown key returns false and leaves both outputs unchanged.
// @retail 0x1d3550
bool s_component_property_view::havok_component_query_phantom_activity(long key, bool *positive, real *value) const
{
	bool found = true;
	real result;
	switch (key)
	{
	case _phantom_function_active:
		result = (flags & k_havok_component_phantoms_active_flag) ? 1.0f : 0.0f;
		*value = result;
		break;
	// The speed ratio and activity use the full byte range, from 0 to 255.
	case _phantom_function_speed_ratio:
		result = phantom_speed_ratio * (1.0f / k_phantom_byte_maximum);
		*value = result;
		break;
	case _phantom_function_activity:
		result = phantom_activity * (1.0f / k_phantom_byte_maximum);
		*value = result;
		break;
	default:
		found = false;
		break;
	}
	if (found)
	{
		*positive = *value > 0.0f;
	}
	return found;
}

// Writes the contact, body, joint and phantom byte counts separately and returns their sum.
// Contacts count only live entries. The other arrays count reserved space, including extra lists
// of model bodies rounded up to four bytes each.
// @retail 0x1d3880
long havok_component_memory_usage_get(s_havok_component const *component, long *contact_bytes, long *body_bytes, long *constraint_bytes, long *phantom_bytes)
{
	*contact_bytes = component->contacts.size * sizeof(s_havok_component_contact);
	*constraint_bytes = (component->constraints.capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_component_constraint);
	s_havok_component_phantom_overlap_array *overlaps = component->phantom_overlaps;
	// A missing overlap array contributes zero bytes.
	long phantom_capacity = (long)overlaps;
	if (overlaps)
		phantom_capacity = overlaps->capacity_and_flags & k_havok_array_capacity_mask;
	*phantom_bytes = phantom_capacity * sizeof(s_havok_component_phantom_overlap);
	*body_bytes = (component->rigid_bodies.capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_component_rigid_body);
	for (long i = 0; i < component->rigid_bodies.size; i++)
	{
		long model_body_count = component->rigid_bodies.data[i].model_body_count;
		if (model_body_count > k_havok_model_body_inline_count)
			*body_bytes += ((model_body_count + 3) >> 2) * 4;
	}
	long contact_total = *contact_bytes;
	long bodies_size = *body_bytes;
	long constraint_total = *constraint_bytes;
	long phantom_total = *phantom_bytes;
	return contact_total + bodies_size + constraint_total + phantom_total;
}

// Returns true if the entity has a property with this key. A property can hold zero, so testing
// its value cannot distinguish an absent key.
// The setters pass the existing word by value through s_havok_property_word to match the original's code.
inline bool havok_entity_property_exists(hkEntity const *entity, dword key)
{
	long i;

	for (i = 0; i < entity->m_property_count; i++)
	{
		if (entity->m_properties[i].key == key)
		{
			return true;
		}
	}
	return false;
}

// Allocates the pool of physics components.
// @retail 0x1cec30
void havok_components_initialize(void)
{
	g_havok_components = data_new_inlined("havok components", k_havok_component_maximum_count, sizeof(s_havok_component), k_havok_component_alignment_bits, g_memory_virtual_allocator);
}

// Returns the component index stored on the entity, or zero if the property is absent.
// @retail 0x1cf280
long havok_entity_component_index_get(hkEntity const *entity)
{
	return havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
}

// Sets the body's component index. The property list accepts only new keys.
// @retail 0x1cf2b0
void havok_entity_component_index_set(hkEntity *entity, long component_index)
{
	if (havok_entity_property_exists(entity, HAVOK_PROPERTY_COMPONENT_INDEX))
	{
		entity->entity_property_erase(HAVOK_PROPERTY_COMPONENT_INDEX);
	}
	entity->entity_property_put(HAVOK_PROPERTY_COMPONENT_INDEX, *(s_havok_property_word const *)&component_index);
}

// Returns the body's index in its component, or zero if the property is absent.
// @retail 0x1cf300
long havok_entity_rigid_body_index_get(hkEntity const *entity)
{
	return havok_entity_property_get(entity, HAVOK_PROPERTY_RIGID_BODY_INDEX);
}

// Replaces the body's index within its component.
// @retail 0x1cf330
void havok_entity_rigid_body_index_set(hkEntity *entity, s_havok_property_word rigid_body_index)
{
	if (havok_entity_property_exists(entity, HAVOK_PROPERTY_RIGID_BODY_INDEX))
	{
		entity->entity_property_erase(HAVOK_PROPERTY_RIGID_BODY_INDEX);
	}
	entity->entity_property_put(HAVOK_PROPERTY_RIGID_BODY_INDEX, rigid_body_index);
}

// Returns the address of the velocity supplied by a moving surface, or zero if there is none.
// @retail 0x1cf380
long __cdecl havok_entity_surface_velocity_pointer_get(hkEntity const *entity)
{
	return havok_entity_property_get(entity, HAVOK_PROPERTY_SURFACE_VELOCITY_POINTER);
}

// Replaces the pointer to the surface velocity. Zero clears the velocity.
// @retail 0x1cf3b0
void havok_entity_surface_velocity_pointer_set(hkEntity *entity, long surface_velocity_pointer)
{
	if (havok_entity_property_exists(entity, HAVOK_PROPERTY_SURFACE_VELOCITY_POINTER))
	{
		entity->entity_property_erase(HAVOK_PROPERTY_SURFACE_VELOCITY_POINTER);
	}
	entity->entity_property_put(HAVOK_PROPERTY_SURFACE_VELOCITY_POINTER, *(s_havok_property_word const *)&surface_velocity_pointer);
}

// Sets up an empty component. The last impact lies 0.35 seconds before the start of the game, so that it does
// not count as a recent one.
// @retail 0x1cf950
void s_havok_component::initialize(long object_index)
{
	s_havok_component *component = this;

	component->flags = 0;
	component->object_index = object_index;
	component->unknown0c = NONE;
	component->last_impact_time = -real_to_long(g_game_time_globals->ticks_per_second * k_havok_recent_impact_seconds);
	component->main_rigid_body_index = NONE;
	component->main_body_node_index = NONE;
	component->impact_list_index = NONE;
	component->recent_impact_speed = 0.0f;
	component->phantom_activity = 0;
	component->phantom_speed_ratio = 0;
	component->maximum_body_level = false;
	s_havok_component_rigid_body_array *bodies = &component->rigid_bodies;
	bodies->data = NULL;
	bodies->size = 0;
	bodies->capacity_and_flags = k_havok_array_unowned_flag;
	s_havok_component_constraint_array *constraints = &component->constraints;
	constraints->data = NULL;
	constraints->size = 0;
	constraints->capacity_and_flags = k_havok_array_unowned_flag;
	s_havok_component_contact_array *contacts = &component->contacts;
	contacts->data = NULL;
	contacts->size = 0;
	contacts->capacity_and_flags = k_havok_array_unowned_flag;
	component->phantom_overlaps = NULL;
	component->query_shape_volume = NULL;
	component->query_bounds_volume = 0;
}

// Moves the time of the last impact back so that it counts as recent (within 0.35 seconds) only in this tick.
// @retail 0x1cfe30
void havok_component_expire_last_impact(s_havok_component *component)
{
	long game_time = g_game_time_globals->game_time;
	long recent_window_ticks = real_to_long(g_game_time_globals->ticks_per_second * k_havok_recent_impact_seconds);
	component->last_impact_time = game_time - recent_window_ticks + 1;
}

// Creates an empty physics component for the object and returns its index.
// Store the index in the object's havok_component_index before calling havok_component_build_for_object.
// Each new body gets its component index from the object.
// The object counts toward g_havok_object_count even before it has bodies.
// @retail 0x1cf0b0
long havok_component_new(long object_index)
{
	s_record_pool *components = g_havok_components;
	long component_index = record_pool_allocate(components);
	s_havok_component *component =
		&((s_havok_component *)components->data)[component_index & k_record_pool_index_mask];
	if (component)
	{
		component->initialize(object_index);
	}
	s_havok_object *havok_object = havok_object_get(object_index);
	if (!TEST_FIELD_BIT(havok_object->havok_flag))
	{
		havok_object->havok_flag = 1;
		(*g_havok_object_count)++;
	}
	return component_index;
}

/* These views expose the vehicle fields that havok_component_friction_get checks. */
struct s_havok_vehicle_definition
{
	byte unknown000[0x1ec];
	dword unknown1ec_0 : 19;
	dword disables_friction_when_driven : 1;
	dword unknown1ec_20 : 12;
};

struct s_havok_vehicle
{
	long definition_index;
	byte unknown004[0x134 - 0x4];
	dword unknown134_0 : 1;
	dword is_directly_controlled : 1;
	dword unknown134_2 : 30;
	byte unknown138[0x248 - 0x138];
	long driver_index;
};

struct s_havok_component_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_havok_vehicle *object;
};

struct s_havok_friction
{
	real impulse;
	byte unknown04[4];
	real friction;
	long restitution;
};

// Copies the component's stored contact coefficients into the solver's contact properties. A vehicle
// whose definition says so has no friction while it has a driver or is directly controlled.
// @retail 0x1cf8b0
void havok_component_friction_get(s_havok_friction *result, long component_index, s_havok_component_contact const *contact)
{
	s_havok_component *component =
		&((s_havok_component *)g_havok_components->data)[component_index & k_record_pool_index_mask];
	s_havok_component_object_header *header =
		&((s_havok_component_object_header *)g_object_headers->data)[component->object_index & k_record_pool_index_mask];
	real friction;

	if (((1 << header->type) & k_object_vehicle_flag) &&
		TEST_FIELD_BIT(((s_havok_vehicle_definition *)g_tag_instances[
			header->object->definition_index & k_tag_index_mask].bytes)->disables_friction_when_driven) &&
		(header->object->driver_index != NONE || TEST_FIELD_BIT(header->object->is_directly_controlled)))
	{
		friction = 0.0f;
	}
	else
	{
		friction = contact->friction;
	}
	result->friction = friction;
	// Restitution passes to the solver as a 32-bit integer, preserving all the float bits.
	result->restitution = contact->restitution_bits;
}

// Takes the component out of the world and releases its bodies and phantom overlaps.
// @retail 0x1cf9f0
s_havok_component::~s_havok_component()
{
	if (flags & k_havok_component_in_world_flag)
	{
		havok_component_remove_from_world(this);
	}
	havok_component_release_bodies(this);
	if (phantom_overlaps)
	{
		delete phantom_overlaps;
		phantom_overlaps = NULL;
	}
}

// Destroys every allocated physics component and marks the pool invalid.
// @retail 0x1cec80
void havok_components_dispose(void)
{
	s_record_pool_iterator iterator;

	iterator.data = g_havok_components;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		havok_component_get(iterator.datum_index)->~s_havok_component();
	}
	g_havok_components->valid = false;
}

// Frees a component and takes its object out of g_havok_object_count.
// @retail 0x1cf220
void havok_component_delete(long component_index)
{
	s_havok_component *component = havok_component_get(component_index);
	long object_index = component->object_index;
	s_havok_object *object;

	component->~s_havok_component();
	record_pool_release(g_havok_components, component_index);
	object = havok_object_get(object_index);
	if (TEST_FIELD_BIT(object->havok_flag))
	{
		object->havok_flag = 0;
		(*g_havok_object_count)--;
	}
}

// Moves the vehicle's friction point query volume, if there is one, to a matrix.
// The volume must already be in the world.
// @retail 0x1cfac0
void havok_component_transform_set(s_havok_component *component, transform4x3f const *matrix)
{
	c_havok_placed_query_shape *query_shape_volume = component->query_shape_volume;

	if (query_shape_volume)
	{
		hkTransform transform;
		hkVector4 translation;

		transform.m_rotation.m_col0.set(matrix->forward.i, matrix->forward.j, matrix->forward.k);
		transform.m_rotation.m_col1.set(matrix->left.i, matrix->left.j, matrix->left.k);
		transform.m_rotation.m_col2.set(matrix->up.i, matrix->up.j, matrix->up.k);
		translation.set(matrix->position.x, matrix->position.y, matrix->position.z);
		transform.m_translation = translation;
		query_shape_volume->query_shape_set_transform(transform);
	}
}

/* havok_component_build_for_object reads the object's type and passes its velocities to
   havok_object_set_velocity. */
struct s_havok_component_owner
{
	byte unknown000[0x88];
	byte linear_velocity[sizeof(vector3f)];
	byte angular_velocity[sizeof(vector3f)];
	byte scale_and_placement_before_type[0xaa - 0xa0];
	char type;
};

CHECK_OFFSET(s_havok_component_owner, angular_velocity, 0x94);
CHECK_OFFSET(s_havok_component_owner, type, 0xaa);

struct s_havok_component_owner_header
{
	short identifier;
	byte is_in_active_set : 1;
	byte flags1 : 7;
	byte type;
	byte unknown04[4];
	s_havok_component_owner *object;
};

void havok_component_build_crate_bodies(s_havok_component *component);
void havok_component_build_vehicle_bodies(s_havok_component *component);
void havok_component_build_creature_body(s_havok_component *component);

// Builds the rigid bodies for the object's type and tries to copy its velocities if any body is awake.
// Marks the component to track contacts, tags machines, and records whether the object was active.
// @retail 0x1cf120
void havok_component_build_for_object(long component_index)
{
	s_havok_component *component = havok_component_get(component_index);
	s_havok_component_owner_header *header =
		&((s_havok_component_owner_header *)g_object_headers->data)[component->object_index & k_record_pool_index_mask];
	s_havok_component_owner *object = header->object;
	bool was_in_active_set = TEST_FIELD_BIT(header->is_in_active_set);

	long object_type = object->type;
	switch (object_type)
	{
	case _object_kind_crate:
		havok_component_build_crate_bodies(component);
		break;
	case _object_kind_biped:
		havok_component_build_biped_bodies(component);
		break;
	case _object_kind_creature:
		havok_component_build_creature_body(component);
		break;
	case _object_kind_machine:
		component->flags |= k_havok_component_machine_flag;
		component->maximum_body_level = havok_component_build_from_model(component, false, true, false);
		break;
	case _object_kind_vehicle:
		havok_component_build_vehicle_bodies(component);
		break;
	default:
		__assume(0);
	}
	havok_object_set_velocity(component->object_index, object->linear_velocity, object->angular_velocity, false);
	component->flags |= k_havok_component_tracks_contacts_flag;
	if (was_in_active_set)
	{
		component->flags |= k_havok_component_built_active_flag;
	}
	else
	{
		component->flags &= ~k_havok_component_built_active_flag;
	}
}

// Sets the three coordinates of a game vector.
static inline void make_vector3f(vector3f *vector, real i, real j, real k)
{
	vector->i = i;
	vector->j = j;
	vector->k = k;
}

// Copies the first three Havok coordinates into a game vector. Points and vectors share these
// coordinates. The conversions omit Havok's fourth lane.
static inline void vector3d_from_havok(vector3f *vector, hkVector4 const *havok)
{
	make_vector3f(vector, (*havok)(0), (*havok)(1), (*havok)(2));
}

// Copies the game vector and clears the fourth component.
static inline void havok_from_vector3d(hkVector4 *havok, vector3f const *vector)
{
	havok->set(vector->i, vector->j, vector->k);
}

// Wakes a sleeping body in the world if its island is not fixed.
// An island is a group of bodies that wake together.
static inline void havok_rigid_body_activate(hkRigidBody *rigid_body)
{
	if (!rigid_body->body_is_simulating().m_bool && rigid_body->m_simulation_island)
	{
		rigid_body->activate();
	}
}

// Writes the body's world matrix with a scale of 1. Applies the component's own transform when
// transformed is set.
// @retail 0x1d08e0
void s_havok_component::rigid_body_matrix_get(long rigid_body_index, transform4x3f *matrix)
{
	hkTransform transform;

	transform.set(havok_component_rigid_body_get(rigid_body_index, this)->m_motion->m_transform);

	if (TEST_FIELD_BIT(transformed))
	{
		transform.transform_compose_in_place(this->transform);
	}
	matrix->scale = 1.0f;
	vector3d_from_havok(&matrix->forward, &transform.m_rotation.m_col0);
	vector3d_from_havok(&matrix->left, &transform.m_rotation.m_col1);
	vector3d_from_havok(&matrix->up, &transform.m_rotation.m_col2);
	vector3d_from_havok((vector3f *)&matrix->position, &transform.m_translation);
}

// Reads a rigid body's world position, applying the component transform when transformed is set.
// @retail 0x1d0870
void havok_component_rigid_body_position_get(long rigid_body_index, s_havok_component *component, point3f *position)
{
	if (TEST_FIELD_BIT(component->transformed))
	{
		transform4x3f matrix;

		component->rigid_body_matrix_get(rigid_body_index, &matrix);
		*position = matrix.position;
	}
	else
	{
		vector3d_from_havok((vector3f *)position, &havok_component_rigid_body_get(rigid_body_index, component)->m_motion->m_transform.m_translation);
	}
}

/* Read a body's linear or angular velocity, giving the zero vector for a fixed body.
   These are the inline forms of the two velocity functions below. */
static inline void rigid_body_linear_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity)
{
	hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		vector3d_from_havok(velocity, &rigid_body->m_motion->m_linear_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

static inline void rigid_body_angular_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity)
{
	hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		vector3d_from_havok(velocity, &rigid_body->m_motion->m_angular_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// Writes both velocities, or two zero vectors for a fixed body.
static __forceinline void rigid_body_velocities_get(hkRigidBody *rigid_body, vector3f *linear_velocity, vector3f *angular_velocity)
{
	if (!rigid_body->m_fixed)
		vector3d_from_havok(linear_velocity, &rigid_body->m_motion->m_linear_velocity);
	else
		*linear_velocity = *g_real_math_zero_vector3d;
	if (!rigid_body->m_fixed)
		vector3d_from_havok(angular_velocity, &rigid_body->m_motion->m_angular_velocity);
	else
		*angular_velocity = *g_real_math_zero_vector3d;
}

// Reads a rigid body's linear velocity, or zero for a fixed body.
// @retail 0x1d09d0
void havok_component_rigid_body_linear_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity)
{
	/* The body is read through a pointer to the array at each use to match the original's code. */
	s_havok_component_rigid_body_array const *rigid_bodies = &component->rigid_bodies;

	if (!rigid_bodies->data[rigid_body_index].rigid_body->m_fixed)
	{
		vector3d_from_havok(velocity, &rigid_bodies->data[rigid_body_index].rigid_body->m_motion->m_linear_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// Reads a rigid body's angular velocity, or zero for a fixed body.
// @retail 0x1d0ad0
void havok_component_rigid_body_angular_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity)
{
	/* The body is read through a pointer to the array at each use to match the original's code. */
	s_havok_component_rigid_body_array const *rigid_bodies = &component->rigid_bodies;

	if (!rigid_bodies->data[rigid_body_index].rigid_body->m_fixed)
	{
		vector3d_from_havok(velocity, &rigid_bodies->data[rigid_body_index].rigid_body->m_motion->m_angular_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// Writes the body's velocity at the supplied world point, or zero for a fixed body.
// @retail 0x1d0a20
void havok_component_rigid_body_point_velocity_get(vector3f *velocity, long rigid_body_index, s_havok_component *component, point3f const *point)
{
	// The separate load through the parameter's address matches the original's code.
	s_havok_component *const *component_reference = &component;
	s_havok_component *loaded_component = *component_reference;
	if (!havok_component_rigid_body_get(rigid_body_index, loaded_component)->m_fixed)
	{
		hkVector4 havok_point;
		hkVector4 havok_velocity;

		havok_from_vector3d(&havok_point, (vector3f const *)point);
		havok_component_rigid_body_get(rigid_body_index, loaded_component)->m_motion->getPointVelocity(havok_point, havok_velocity);
		vector3d_from_havok(velocity, &havok_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// Gets the inertia tensor in the body's own axes. The vehicle code rotates it into world axes.
// @retail 0x1d0b20
void s_havok_component::rigid_body_inertia_get(long rigid_body_index, matrix3x3 *inertia)
{
	hkRotation havok_inertia;

	havok_component_rigid_body_get(rigid_body_index, this)->m_motion->getInertiaLocal(havok_inertia);
	vector3d_from_havok(&inertia->forward, &havok_inertia.m_col0);
	vector3d_from_havok(&inertia->left, &havok_inertia.m_col1);
	vector3d_from_havok(&inertia->up, &havok_inertia.m_col2);
}

// Returns the body's mass with a minimum of 1. A body with zero inverse mass also gives 1.
// @retail 0x1d0bb0
real s_havok_component::rigid_body_mass_get(long rigid_body_index)
{
	return MAX(1.0f, havok_component_rigid_body_get(rigid_body_index, this)->m_motion->getMass());
}

// Returns true when the body follows a prescribed motion.
// @retail 0x1d0c00
inline bool s_havok_component::rigid_body_keyframed(long rigid_body_index)
{
	return havok_component_rigid_body_get(rigid_body_index, this)->m_motion->kind_code() == _havok_motion_kind_keyframed;
}

// Wakes a body and sets its velocity. A fixed body is left alone.
// @retail 0x1d0dd0
void havok_component_rigid_body_linear_velocity_set(long rigid_body_index, s_havok_component *component, vector3f const *velocity)
{
	hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		hkVector4 havok_velocity;

		havok_from_vector3d(&havok_velocity, velocity);
		havok_rigid_body_activate(rigid_body);
		rigid_body->m_motion->setLinearVelocity(havok_velocity);
	}
}

// Wakes a body and sets its angular velocity unless the body is fixed or the component locks rotation.
// The body is read through pointers and references to match the original's code.
// @retail 0x1d0e50
void havok_component_rigid_body_angular_velocity_set(long rigid_body_index, s_havok_component *component, vector3f const *velocity)
{
	s_havok_component *const *component_reference = &component;
	component = *component_reference;
	if (!TEST_FIELD_BIT(component->is_rotation_locked))
	{
		hkRigidBody *const *rigid_body_slot = &component->rigid_bodies.data[rigid_body_index].rigid_body;
		hkRigidBody *const *const &kept_slot = rigid_body_slot;
		bool fixed = (*kept_slot)->m_fixed;
		bool const &kept_fixed = fixed;
		if (!kept_fixed)
		{
			hkVector4 havok_velocity;
			hkRigidBody *rigid_body;

			havok_from_vector3d(&havok_velocity, velocity);
			rigid_body = *kept_slot;
			havok_rigid_body_activate(rigid_body);
			rigid_body->m_motion->setAngularVelocity(havok_velocity);
		}
	}
}

/* Wakes the body and adds spin times mass to its torque. A member function to match the original's code. */
// @retail 0x1d10b0
void s_havok_component::rigid_body_torque_add(long rigid_body_index, vector3f const *spin)
{
	hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, this);
	hkVector4 torque;
	real mass;

	havok_from_vector3d(&torque, spin);
	mass = rigid_body->m_motion->getMass();
	__m128 mass4 = _mm_set_ss(mass);
	torque.m_quad = _mm_mul_ps(_mm_shuffle_ps(mass4, mass4, k_havok_splat_x), torque.m_quad);
	havok_rigid_body_activate(rigid_body);
	rigid_body->m_motion->add_torque(torque);
}

// Returns true if any rigid body in the component is awake and simulating.
// @retail 0x1d1c10
bool havok_component_any_rigid_body_active(s_havok_component *component)
{
	bool result = false;
	long rigid_body_index;

	for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
	{
		if (havok_component_rigid_body_get(rigid_body_index, component)->body_is_simulating().m_bool)
		{
			result = true;
			break;
		}
	}
	return result;
}

// Wakes the bodies of a component that is in the world, except those on the fixed island.
// @retail 0x1d1c60
void havok_component_rigid_bodies_activate(s_havok_component *component)
{
	if (TEST_FIELD_BIT(component->is_in_world))
	{
		long rigid_body_index;

		for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
		{
			havok_component_rigid_body_get(rigid_body_index, component)->activate();
		}
	}
}

// Tells whether the component has a main body that is neither keyframed nor fixed.
// @retail 0x1d1ca0
bool havok_component_main_rigid_body_movable(s_havok_component *component)
{
	long rigid_body_index = havok_component_main_rigid_body_index_get(component);
	bool result = false;

	if (rigid_body_index != NONE)
	{
		result = havok_component_rigid_body_get(rigid_body_index, component)->m_motion->kind_code() != _havok_motion_kind_keyframed &&
			!havok_component_rigid_body_get(rigid_body_index, component)->m_fixed;
	}
	return result;
}

/* Wakes the body and moves it unless it is fixed and in a world. */
// @retail 0x1d8e80
void hkRigidBody::motion_transform_set(hkTransform const &transform)
{
	havok_rigid_body_activate(this);
	if (!m_fixed || !m_world)
	{
		m_motion->pose_write(transform);
	}
}

/* Moves a body so that it has the given transform once the component's own is applied.
   To move a fixed body in the world, the component leaves the world and enters it again.
   Removal clears phantom overlaps. It also clears contacts and impacts if the component tracks contacts.
   The callers use the member form in include/havok_components.h to match the original's code. */
// @retail 0x1d0cf0
void havok_component_rigid_body_transform_set(long rigid_body_index, s_havok_component *component, hkTransform const *transform)
{
	hkTransform local;

	local.set(*transform);
	if (TEST_FIELD_BIT(component->transformed))
	{
		hkTransform inverse;

		inverse.transform_set_to_inverse(component->transform);
		local.transform_compose_in_place(inverse);
	}
	hkRigidBody *body = component->rigid_bodies[rigid_body_index].rigid_body;
	if (body->m_fixed && TEST_FIELD_BIT(component->is_in_world))
	{
		havok_component_remove_from_world(component);
		havok_component_rigid_body_get(rigid_body_index, component)->motion_transform_set(local);
		havok_component_add_to_world(component);
	}
	else
	{
		body->motion_transform_set(local);
	}
}

/* Converts a game matrix to a physics transform, dropping the scale. */
PRIVATE inline void component_matrix_frame(transform4x3f const *matrix, hkTransform *frame)
{
	havok_from_vector3d(&frame->m_rotation.m_col0, &matrix->forward);
	havok_from_vector3d(&frame->m_rotation.m_col1, &matrix->left);
	havok_from_vector3d(&frame->m_rotation.m_col2, &matrix->up);
	hkVector4 position;
	havok_from_vector3d(&position, (vector3f const *)&matrix->position);
	frame->m_translation = position;
}

// Moves a rigid body to the given world transform matrix, ignoring its scale.
// Moving a fixed body in the world removes and reinserts the component.
// Removal clears contacts and impacts if the component tracks contacts.
// @retail 0x1d0c20
void havok_component_rigid_body_matrix_set(long rigid_body_index, s_havok_component *component, transform4x3f const *matrix)
{
	hkTransform transform;
	/* The component is read through its address to match the original's code. */
	s_havok_component *const *component_reference = &component;

	component_matrix_frame(matrix, &transform);
	(*component_reference)->rigid_body_transform_set(rigid_body_index, &transform);
}

/* Adds a velocity to that of a body by setting the sum. A member function to match the original's code. */
// @retail 0x1d1010
void s_havok_component::rigid_body_linear_velocity_change(long rigid_body_index, vector3f const *change)
{
	vector3f velocity;

	rigid_body_linear_velocity_get(this, rigid_body_index, &velocity);
	velocity.i += change->i;
	velocity.j += change->j;
	velocity.k += change->k;
	havok_component_rigid_body_linear_velocity_set(rigid_body_index, this, &velocity);
}

// Pushes a body at a point of the world, with an impulse of the given velocity times the mass. Where the
// bodies cannot turn, the body just gets the velocity added.
// @retail 0x1d1160
void havok_component_rigid_body_point_impulse_apply(long rigid_body_index, s_havok_component *component, point3f const *point, vector3f const *velocity)
{
	if (TEST_FIELD_BIT(component->is_rotation_locked))
	{
		component->rigid_body_linear_velocity_change(rigid_body_index, velocity);
	}
	else
	{
		hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, component);
		hkVector4 havok_point;
		hkVector4 impulse;
		real mass;
		__m128 mass4;

		havok_from_vector3d(&havok_point, (vector3f const *)point);
		/* The reference is there to match the original's code. */
		vector3f const &change = *velocity;
		havok_from_vector3d(&impulse, &change);
		mass = rigid_body->m_motion->getMass();
		mass4 = _mm_set_ss(mass);
		impulse.m_quad = _mm_mul_ps(_mm_shuffle_ps(mass4, mass4, k_havok_splat_x), impulse.m_quad);
		rigid_body->m_motion->applyPointImpulse(impulse, havok_point);
	}
}

// Snapshots the world matrix and velocities of each rigid body indexed by its first model body.
// @retail 0x1d1a20
void havok_component_node_states_get(s_havok_component *component, s_havok_node_states *states)
{
	long rigid_body_index;

	memset(states->valid, 0, sizeof(states->valid));
	for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
	{
		if (component->rigid_bodies.data[rigid_body_index].model_body_count > 0)
		{
			long model_body_index = component->rigid_bodies.data[rigid_body_index].model_body_indices[0];

			if (model_body_index >= 0 && model_body_index < k_maximum_saved_nodes)
			{
				states->valid[model_body_index >> k_bit_vector_dword_shift] |= 1 << (model_body_index & k_bit_vector_dword_mask);
				component->rigid_body_matrix_get(rigid_body_index, &states->matrices[model_body_index]);
				rigid_body_linear_velocity_get(component, rigid_body_index, &states->linear_velocities[model_body_index]);
				rigid_body_angular_velocity_get(component, rigid_body_index, &states->angular_velocities[model_body_index]);
			}
		}
	}
}

// Applies valid states to their bodies. Restoring a fixed body in the world reinserts the component.
// Reinsertion copies the object's velocities to nonfixed bodies, including any already restored.
// A rotation lock prevents the angular velocity change.
// @retail 0x1d1b60
void havok_component_node_states_set(s_havok_component *component, s_havok_node_states const *states)
{
	long rigid_body_index;
	s_havok_component_rigid_body *bodies;

	for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
	{
		bodies = component->rigid_bodies.data;
		/* The array is read again after this test to match the original's code. */
		if (bodies[rigid_body_index].model_body_count > 0)
		{
			long model_body_index = component->rigid_bodies.data[rigid_body_index].model_body_indices[0];

			if (model_body_index >= 0 && model_body_index < k_maximum_saved_nodes &&
				(states->valid[model_body_index >> k_bit_vector_dword_shift] & (1 << (model_body_index & k_bit_vector_dword_mask))))
			{
				havok_component_rigid_body_matrix_set(rigid_body_index, component, &states->matrices[model_body_index]);
				havok_component_rigid_body_linear_velocity_set(rigid_body_index, component, &states->linear_velocities[model_body_index]);
				havok_component_rigid_body_angular_velocity_set(rigid_body_index, component, &states->angular_velocities[model_body_index]);
			}
		}
	}
}

// Copies the place and the velocities of a body into the component's own record of it.
// @retail 0x1cefb0
void havok_component_rigid_body_state_update(long rigid_body_index, s_havok_component *component)
{
	s_havok_component_rigid_body *rigid_body = &component->rigid_bodies.data[rigid_body_index];
	point3f position;
	vector3f linear_velocity;
	vector3f angular_velocity;

	havok_component_rigid_body_position_get(rigid_body_index, component, &position);
	rigid_body_velocities_get(havok_component_rigid_body_get(rigid_body_index, component), &linear_velocity, &angular_velocity);
	rigid_body->position = position;
	rigid_body->linear_velocity = linear_velocity;
	rigid_body->angular_velocity = angular_velocity;
}

/* Rebuilds the component when its phantom active state calls for a change of bodies.
   When phantoms are off, an available replacement body is switched in; when phantoms are on, an active
   replacement is rebuilt back out. */
// @retail 0x1d2460
void havok_component_refresh_phantom_bodies(s_havok_component *component)
{
	dword flags = component->flags;

	if (flags & k_havok_component_phantom_or_replacement_mask)
	{
		if (!(flags & k_havok_component_phantoms_active_flag))
		{
			if ((flags & k_havok_component_has_replacement_body_flag) &&
				!(flags & k_havok_component_using_replacement_body_flag))
			{
				havok_object_rebuild_component(component->object_index, 0);
			}
		}
		else if (flags & k_havok_component_using_replacement_body_flag)
		{
			havok_object_rebuild_component(component->object_index, k_havok_component_phantoms_active_flag);
		}
	}
}

// In s_havok_constraint_contact_event the contact ID and manager precede the two bodies.
// The speed limiter passes that event here through havok_contact_try_record_impact.
struct s_component_contact_pair
{
	byte unknown00[8];
	s_havok_contact_body_link *bodies[2];
};

// Notes an impact of the component, scaling impact_speed by the geometric mean of the two restitutions.
// The speed limiter supplies the speed above its target before slowing the body.
// While impacts follow each other within 0.35 seconds the largest speed is kept; the time of the last impact
// is always updated.
// @retail 0x1cfd10
void havok_component_record_impact_speed(s_component_contact_pair const *contact, s_havok_component *component, real impact_speed)
{
	real restitution[2];
	short material;
	real friction;
	for (long i = 0; i < 2; ++i)
	{
		s_havok_contact_body_link *body = i == 0 ? contact->bodies[0] : contact->bodies[1];
		s_havok_contact_body_link *root = body;
		while (root->parent)
			root = root->parent;
		hkEntity *entity = root->collidable_kind == _havok_collidable_kind_rigid_body ? root->entity : NULL;
		havok_get_contact_material(body->material_shape, entity, &friction, &restitution[i], &material);
	}
	impact_speed *= (real)sqrt(restitution[1] * restitution[0]);
	s_game_time_globals *time = g_game_time_globals;
	if (!(impact_speed > component->recent_impact_speed))
	{
		long current_time = time->game_time;
		long recent_window_ticks = real_to_long(time->ticks_per_second * k_havok_recent_impact_seconds);
		if (current_time - component->last_impact_time < recent_window_ticks)
			goto done;
	}
	component->recent_impact_speed = impact_speed;
done:
	component->last_impact_time = time->game_time;
}

// Queries that only follow the physics link use this part of s_model_tag_view.
struct s_component_collision_model_link
{
	byte unknown00[0x24];
	long physics_model_index;
};

struct s_component_collision_object
{
	long definition_index;
	byte unknown04[0x10a - 4];
	word flags10a_0 : 2;
	word is_body_depleted : 1;
	word flags10a_3 : 13;
	byte unknown10c[0x12c - 0x10c];
	dword crate_flags; // Crates only
	byte unknown130[0x13c - 0x130];
	long controlling_player; // Units only
};
CHECK_OFFSET(s_component_collision_object, crate_flags, 0x12c);

struct s_component_collision_header
{
	short identifier;
	byte flags;
	byte type;
	long unknown04;
	s_component_collision_object *object;
};

// Returns true if the phantom material's rule accepts the other component's object.
// Each body in the physics model has a level. The rule tests the highest level among the
// model bodies the other object uses. A level of zero skips the range test.
// Rule flags can exclude player-controlled units, all other objects, depleted bipeds,
// or specific object types.
// @retail 0x1d1d00
bool havok_phantom_can_accept_object(long other_component_index, long material_index, long component_index)
{
	bool result = false;
	if (other_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(component_index);
		s_component_collision_object *object =
			((s_component_collision_header *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
		s_component_transform_definition *definition =
			(s_component_transform_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		s_component_collision_model_link *model =
			(s_component_collision_model_link *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes;
		s_shape_block_table *physics =
			(s_shape_block_table *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
		s_havok_phantom_force_definition *rule = &physics->phantom_forces[physics->materials[material_index].phantom_force_index];
		s_havok_component *other = havok_component_get(other_component_index);
		s_component_collision_header *header =
			&((s_component_collision_header *)g_object_headers->data)[other->object_index & k_record_pool_index_mask];
		s_component_collision_object *other_object = header->object;
		long body_level = other->maximum_body_level;
		long object_type = header->type;
		long type_mask = 1 << object_type;
		// This form stands to match the original's code.
		bool is_player_controlled = (type_mask & k_object_unit_mask) && ((s_component_collision_object *)havok_object_get(other->object_index))->controlling_player != NONE;
		bool is_depleted_biped = (type_mask & k_object_biped_flag) && TEST_FIELD_BIT(other_object->is_body_depleted);
		if (body_level)
		{
			long minimum_level = rule->minimum_body_level;
			long clamped_level = body_level < minimum_level ? minimum_level : rule->maximum_body_level < body_level ? rule->maximum_body_level : body_level;
			if (clamped_level != body_level)
				goto done;
		}
		dword rule_flags = rule->flags;
		if (is_player_controlled)
		{
			if (rule_flags & k_phantom_rule_exclude_players_flag)
				goto done;
		}
		else if (rule_flags & k_phantom_rule_exclude_non_players_flag)
			goto done;
		if ((is_depleted_biped && (rule_flags & k_phantom_rule_exclude_depleted_bipeds_flag)) ||
			(rule_flags & (1 << (object_type + k_phantom_rule_object_type_bit_offset))))
			goto done;
		result = true;
	}
done:
	return result;
}

struct s_component_small_bytes
{
	byte *data;
	long size;
	dword capacity_and_flags;
	byte embedded[k_havok_model_body_inline_count];

	s_component_small_bytes()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_havok_small_bytes_initial_capacity_and_flags;
	}
	void resize(long count)
	{
		long capacity = capacity_and_flags & k_havok_array_capacity_mask;
		if (capacity < count)
		{
			capacity *= 2;
			havok_array_set_capacity(this, count >= capacity ? count : capacity, sizeof(byte));
		}
		size = count;
	}
};

// The constructor builds an s_havok_component_rigid_body in the component's array.
// Its first four model body indices fit inside the record.
class c_component_body_state
{
public:
	c_component_body_state(hkEntity *body, byte const *model_body_indices, long model_body_count, bool records_impacts);
	point3f position;
	vector3f velocity;
	vector3f angular_velocity;
	hkVector4 conveyor_motion;
	hkEntity *body;
	byte surface_velocity_mode;
	byte flags;
	s_component_small_bytes model_bodies;
};

// Starts the body's record at the origin with zero velocities and no moving surface. The entries in model_body_indices
// identify its model bodies. Setting records_impacts lets contacts create impacts.
// @retail 0x1d86d0
c_component_body_state::c_component_body_state(hkEntity *body, byte const *model_body_indices, long model_body_count, bool records_impacts)
	: body(body), surface_velocity_mode(_surface_velocity_none), flags(0)
{
	velocity = *g_real_math_zero_vector3d;
	angular_velocity = *g_real_math_zero_vector3d;
	position = *g_real_math_origin3d;
	conveyor_motion.m_quad = _mm_setzero_ps();
	havok_entity_surface_velocity_pointer_set(body, 0);
	this->model_bodies.resize(model_body_count);
	if (records_impacts)
		flags |= k_havok_rigid_body_records_impacts_flag;
	else
		flags &= ~k_havok_rigid_body_records_impacts_flag;
	for (long i = 0; i < model_body_count; ++i)
		this->model_bodies.data[i] = model_body_indices[i];
}

// Takes ownership of a rigid body and copies the list of model bodies it represents. Stores its component
// and body indices on the body. Marks the component movable if the body is neither keyframed nor fixed.
// @retail 0x1d0080
void havok_component_rigid_body_add(hkRigidBody *body, s_havok_component *component, byte const *model_body_indices, long model_body_count, bool records_impacts)
{
	s_havok_object *object = havok_object_get(component->object_index);
	long body_index = component->rigid_bodies.size;
	s_havok_component_rigid_body_array *array = &component->rigid_bodies;
	if (array->size == (array->capacity_and_flags & k_havok_array_capacity_mask))
		havok_array_double_capacity(array, sizeof(s_havok_component_rigid_body));
	new (&array->data[array->size++]) c_component_body_state((hkEntity *)body, model_body_indices, model_body_count, records_impacts);
	havok_component_rigid_body_state_update(body_index, component);
	havok_entity_component_index_set((hkEntity *)body, object->havok_component_index);
	havok_entity_rigid_body_index_set((hkEntity *)body, *(s_havok_property_word const *)&body_index);
	if (body->m_motion->kind_code() != _havok_motion_kind_fixed && body->m_motion->kind_code() != _havok_motion_kind_keyframed)
		component->flags |= k_havok_component_has_movable_body_flag;
}

// Sets linear and angular velocities to reach the target body transform in one tick.
// @retail 0x1d0ee0
void havok_component_keyframe_body(long rigid_body_index, s_havok_component *component, transform4x3f const *matrix)
{
	hkTransform transform;
	hkVector4 translation;
	real frequency = (real)g_game_time_globals->ticks_per_second;
	transform.m_rotation.m_col0.set(matrix->forward.i, matrix->forward.j, matrix->forward.k);
	transform.m_rotation.m_col1.set(matrix->left.i, matrix->left.j, matrix->left.k);
	transform.m_rotation.m_col2.set(matrix->up.i, matrix->up.j, matrix->up.k);
	translation.set(matrix->position.x, matrix->position.y, matrix->position.z);
	transform.m_translation = translation;
	if (TEST_FIELD_BIT(component->transformed))
	{
		hkTransform inverse;
		inverse.transform_set_to_inverse(component->transform);
		transform.transform_compose_in_place(inverse);
	}
	c_component_rotation rotation;
	rotation.set(transform.m_rotation);
	havok_body_set_velocities_to_reach(&transform.m_translation, &rotation, frequency,
		havok_component_rigid_body_get(rigid_body_index, component));
}

// Returns the magnitude of a distance, angle or velocity.
PRIVATE __forceinline real component_scalar_magnitude(real value)
{
	return value >= 0.0f ? value : 0.0f - value;
}

#define COMPONENT_SCALAR_PIN(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

// Returns the acceleration scaled by a power of the distance or angle for exponents above 0.001.
PRIVATE __forceinline real component_acceleration_scale(real current_distance_or_angle, real acceleration, real exponent)
{
	real result;
	if (exponent > k_phantom_zero_threshold)
		result = (real)pow(component_scalar_magnitude(current_distance_or_angle), exponent) * acceleration;
	else
		result = acceleration;
	return result;
}

/* Returns one tick's change in linear or angular velocity.
   The step is the velocity change from one tick of acceleration before the stopping and speed tests.
   A power of the distance or angle scales acceleration, with optional division by mass.
   The returned change cannot exceed the magnitude of the step.
   When allow_change_against_step is false, the current velocity is the lower bound for a step
   above 0.001 and the upper bound otherwise. A step can still carry the velocity through zero.
   Also writes the absolute speed ratio, or zero for a near-zero limit. */
// @retail 0x1d2280
real havok_phantom_compute_velocity_change(bool allow_change_against_step, bool scale_by_mass, real mass, real current_distance_or_angle,
	real acceleration, real velocity, real limit, real desired_distance_or_angle, real exponent, bool force_acceleration, real *ratio)
{
	// The exponent applies to the full distance or angle. The stopping test uses the remainder.
	// The tick length is read at each use to match the original's code.
	real scaled_acceleration = component_acceleration_scale(current_distance_or_angle, acceleration, exponent);
	real step;
	if (scale_by_mass && mass > k_phantom_zero_threshold)
		step = scaled_acceleration / mass * component_time_step();
	else
		step = scaled_acceleration * component_time_step();
	real magnitude = component_scalar_magnitude(step);
	current_distance_or_angle -= desired_distance_or_angle;
	real next_velocity;
	// Only a step above 0.001 uses the stopping test. Unless force_acceleration bypasses it,
	// the remaining distance or angle (current minus desired) can limit speed to the square
	// root of twice the step times the remainder. A negative remainder keeps velocity before clamping.
	if (step > k_phantom_zero_threshold)
	{
		if (force_acceleration)
			next_velocity = velocity + step;
		else
		{
			real stop_distance = (velocity / step + 1.0f) * (velocity * component_time_step()) * 0.5f;
			if (current_distance_or_angle > stop_distance && current_distance_or_angle > step)
				next_velocity = velocity + step;
			else if (current_distance_or_angle < 0.0f)
				next_velocity = velocity;
			else
				next_velocity = (real)sqrt(2.0f * (step * current_distance_or_angle));
		}
		next_velocity = COMPONENT_SCALAR_PIN(next_velocity, allow_change_against_step ? -FLT_MAX : velocity, limit);
	}
	else
		next_velocity = COMPONENT_SCALAR_PIN(velocity + step, 0.0f - limit, allow_change_against_step ? FLT_MAX : velocity);
	// The ratio is the absolute value of velocity / limit, or zero if the limit has magnitude at most 0.001.
	real fraction = component_scalar_magnitude(limit) > k_phantom_zero_threshold ?
		component_scalar_magnitude(velocity / limit) : 0.0f;
	*ratio = fraction;
	return COMPONENT_SCALAR_PIN(next_velocity - velocity, 0.0f - magnitude, magnitude);
}

#undef COMPONENT_SCALAR_PIN

// Removes the overlap on the last contact for this pair of bodies and phantom material. When the rule sets
// a biped carrier, this also clears a biped's carrier link if it points to this component's object.
// @retail 0x1d2070
void havok_component_remove_phantom_overlap(hkEntity const *entity, s_havok_component *component, long component_index, long phantom_body_index, long material_index)
{
	long other_component = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	long other_body_index = havok_entity_property_get(entity, HAVOK_PROPERTY_RIGID_BODY_INDEX);
	if (other_component != NONE && other_component != component_index && component->phantom_overlaps)
	{
		s_havok_component_phantom_overlap_array *array = component->phantom_overlaps;
		long other_object_index = havok_component_get(other_component)->object_index;
		for (long i = 0; i < array->size; ++i)
		{
			s_havok_component_phantom_overlap *link = &array->data[i];
			if (link->object_index == other_object_index && link->phantom_body_index == phantom_body_index &&
				link->body_index == other_body_index && link->material_index == material_index)
			{
				if (--link->count == 0)
				{
					s_component_collision_object *object =
						((s_component_collision_header *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
					s_component_transform_definition *definition =
						(s_component_transform_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
					s_component_collision_model_link *model =
						(s_component_collision_model_link *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes;
					s_shape_block_table *physics =
						(s_shape_block_table *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
					s_havok_phantom_force_definition *rule = &physics->phantom_forces[physics->materials[material_index].phantom_force_index];
					array->remove_at(i);
					if (rule->flags & k_phantom_rule_sets_biped_carrier_flag)
					{
						s_component_collision_header *header =
							&((s_component_collision_header *)g_object_headers->data)[other_object_index & k_record_pool_index_mask];
						if ((1 << header->type) & k_object_biped_flag)
						{
							s_biped_record *other_object = (s_biped_record *)header->object;
							if (other_object->carrier_object_index == component->object_index)
								other_object->carrier_object_index = NONE;
						}
					}
				}
				break;
			}
		}
		if (array->size == 0)
		{
			delete component->phantom_overlaps;
			component->phantom_overlaps = NULL;
		}
	}
}

struct s_contact_link_array : s_havok_component_phantom_overlap_array
{
	s_contact_link_array()
	{
		data = NULL;
		size = 0;
		capacity_and_flags = k_havok_array_unowned_flag;
	}
	static void *operator new(size_t size)
	{
		return ((c_havok_allocator *)g_havok_memory_allocator)->allocate_block(size, k_havok_array_block_tag);
	}
};

// Counts contacts for each pair of bodies and phantom material that passes the rule. On first contact,
// a rule with the biped carrier flag links a biped to this component's object if its carrier is NONE.
// @retail 0x1d1e40
void havok_component_add_phantom_overlap(long component_index, s_havok_component *component, hkEntity const *entity, long phantom_body_index, long material_index)
{
	long other_component = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	long other_body_index = havok_entity_property_get(entity, HAVOK_PROPERTY_RIGID_BODY_INDEX);
	if (other_component != NONE && other_component != component_index &&
		havok_phantom_can_accept_object(other_component, material_index, component_index))
	{
		long other_object_index = havok_component_get(other_component)->object_index;
		if (!component->phantom_overlaps)
		{
			component->phantom_overlaps = new s_contact_link_array;
		}
		s_havok_component_phantom_overlap_array *array = component->phantom_overlaps;
		s_havok_component_phantom_overlap *link;
		for (long i = 0; i < array->size; ++i)
		{
			link = &array->data[i];
			if (link->object_index == other_object_index && link->phantom_body_index == phantom_body_index &&
				link->body_index == other_body_index && link->material_index == material_index)
				goto found;
		}
		{
			s_component_collision_object *object =
				((s_component_collision_header *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
			s_component_transform_definition *definition =
				(s_component_transform_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
			s_component_collision_model_link *model =
				(s_component_collision_model_link *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes;
			s_shape_block_table *physics =
				(s_shape_block_table *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
			s_havok_phantom_force_definition *rule = &physics->phantom_forces[physics->materials[material_index].phantom_force_index];
			if (array->size == (array->capacity_and_flags & k_havok_array_capacity_mask))
				havok_array_double_capacity(array, sizeof(s_havok_component_phantom_overlap));
			link = &array->data[array->size++];
			link->phantom_body_index = (char)phantom_body_index;
			link->material_index = (char)material_index;
			link->body_index = (char)other_body_index;
			link->count = 0;
			link->object_index = other_object_index;
			if (rule->flags & k_phantom_rule_sets_biped_carrier_flag)
			{
				s_component_collision_header *header =
					&((s_component_collision_header *)g_object_headers->data)[other_object_index & k_record_pool_index_mask];
				if ((1 << header->type) & k_object_biped_flag)
				{
					s_biped_record *other_object = (s_biped_record *)header->object;
					if (other_object->carrier_object_index == NONE)
						other_object->carrier_object_index = component->object_index;
				}
			}
		}
found:
		++link->count;
	}
}

// Replaces a property by removing the old entry before inserting its new value.
PRIVATE inline void component_property_replace(hkEntity *entity, dword key, s_havok_property_word value)
{
	if (havok_entity_property_exists(entity, key))
		entity->entity_property_erase(key);
	entity->entity_property_put(key, value);
}

/* Returns the memory size of the loaded map's tags, or zero when no map is loaded. */
PRIVATE inline long havok_component_tag_memory_size()
{
	if (cache_file_globals.loaded)
		return cache_file_globals.header.tag_memory_size;
	return 0;
}

/* Drops a body reference and frees the body when the count reaches zero. A body in the map's
   tag memory gets a reference back instead. The protected range includes its end address.
   The repeated size lookup matches the original's code. */
PRIVATE inline void component_body_release(c_havok_reference_counted *body)
{
	--body->reference_count;
	if (body->reference_count == 0)
	{
		long body_address = (long)body;
		if ((body_address < (long)k_havok_cache_tag_memory_base ? (long)k_havok_cache_tag_memory_base :
			body_address > (long)k_havok_cache_tag_memory_base + havok_component_tag_memory_size() ?
			(long)k_havok_cache_tag_memory_base + havok_component_tag_memory_size() : body_address) == body_address)
			body->reference_count = 1;
		else
			delete body;
	}
}

/* Frees the list of model bodies only if it owns its storage. */
PRIVATE inline void havok_component_free_model_body_indices(s_havok_array *array)
{
	if (!(array->capacity_and_flags & k_havok_array_unowned_flag))
		g_havok_memory_allocator->release_block((long)array->data, array->capacity_and_flags & k_havok_array_capacity_mask, k_havok_array_block_tag);
}

// Lets go of the joints, the rigid bodies with their lists and a vehicle's query volumes, and clears all
// flags of the component. The bodies lose their component and body indices.
// @retail 0x1d01c0
void __stdcall havok_component_release_bodies(s_havok_component *component)
{
	for (long i = 0; i < component->constraints.size; ++i)
	{
		s_havok_component_constraint *entry = &component->constraints.data[i];
		havok_reference_remove((c_havok_reference_counted *)entry->constraint);
		entry->constraint = NULL;
	}
	for (long i = 0; i < component->rigid_bodies.size; ++i)
	{
		s_havok_component_rigid_body *entry = &component->rigid_bodies.data[i];
		hkRigidBody *body = entry->rigid_body;
		component_property_replace((hkEntity *)body, HAVOK_PROPERTY_COMPONENT_INDEX, NONE);
		component_property_replace((hkEntity *)body, HAVOK_PROPERTY_RIGID_BODY_INDEX, NONE);
		component_body_release((c_havok_reference_counted *)body);
		entry->rigid_body = NULL;
		// The pointer, count and capacity form an s_havok_array. Passing the body instead
		// changes the release code, and a union changes how the node searches compile.
		havok_component_free_model_body_indices((s_havok_array *)&entry->model_body_indices);
	}
	component->flags = 0;
	component->maximum_body_level = false;
	component->main_rigid_body_index = (char)NONE;
	component->main_body_node_index = (char)NONE;
	component->rigid_bodies.size = 0;
	component->constraints.size = 0;
	if (component->query_shape_volume)
	{
		havok_reference_remove((c_havok_reference_counted *)component->query_shape_volume);
		component->query_shape_volume = NULL;
	}
	if (component->query_bounds_volume)
	{
		havok_reference_remove((c_havok_reference_counted *)component->query_bounds_volume);
		component->query_bounds_volume = 0;
	}
}

struct s_component_node_object
{
	long definition_index;
	byte unknown04[0x116 - 4];
	short matrices_offset;
};

struct s_component_node_link
{
	byte unknown00[6];
	short parent;
	short sibling;
	short child;
};

struct s_component_node_physics
{
	byte unknown00[0xcc];
	s_component_node_link *nodes;
};

struct s_component_node_default
{
	byte unknown00[0xc];
	point3f position;
	quaternionf rotation;
	byte unknown28[0x60 - 0x28];
};

struct s_component_node_render_model
{
	byte unknown00[0x4c];
	s_component_node_default *nodes;
};

// Returns the array of model node poses stored inside the object.
PRIVATE inline transform4x3f *component_node_matrices(long object_index)
{
	s_component_node_object *object = (s_component_node_object *)havok_object_get(object_index);
	return (transform4x3f *)((byte *)object + object->matrices_offset);
}

// Restores missing node poses in the subtree and saves poses relative to each parent if orientations is supplied.
// Nodes marked in restore but absent from updated get the render model's default pose and join updated.
// The root of the model stays unchanged.
// @retail 0x1d3d20 standard
void s_havok_component::havok_component_rebuild_node_subtree(long node_index, dword *updated, dword const *restore,
	rigid_transform_scaled *orientations, long orientation_count)
{
	s_havok_component *component = this;
	s_component_node_object *object = (s_component_node_object *)havok_object_get(component->object_index);
	s_component_transform_definition *definition =
		(s_component_transform_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model =
		(s_model_tag_view *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes;
	long physics_index = model->physics_model_index;
	s_component_node_physics *physics =
		(s_component_node_physics *)g_tag_instances[physics_index & k_tag_index_mask].bytes;
	s_component_node_link *node = &physics->nodes[node_index];
	short parent = node->parent;
	s_component_node_render_model *render_model =
		(s_component_node_render_model *)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
	if (parent != NONE)
	{
		dword mask = 1 << (node_index & k_bit_vector_dword_mask);
		// An updated node keeps its pose even when marked for restoration.
		if (updated[node_index >> k_bit_vector_dword_shift] & mask)
		{
			if (orientations)
			{
				transform4x3f *matrices = component_node_matrices(component->object_index);
				s_slot_object_view *anchor_object = object_get(component->object_index);
				// The parent lookup stays written out for the original compiler. Its byte sum
				// adds the node stride before the offset of the matrix array.
				transform4x3f *parent_matrix = (transform4x3f *)((byte *)anchor_object +
					parent * sizeof(transform4x3f) + anchor_object->node_matrices_offset);
				transform4x3f inverse;
				transform4x3f relative;
				matrix4x3_invert(parent_matrix, &inverse);
				matrix4x3_concatenate(&inverse, &matrices[(short)node_index], &relative);
				orientation_from_matrix4x3(&relative, &orientations[node_index]);
			}
		}
		else if (restore[node_index >> k_bit_vector_dword_shift] & mask)
		{
			// Each restored node uses its default pose relative to its parent.
			s_component_node_default *initial = &render_model->nodes[node_index];
			transform4x3f *matrices = component_node_matrices(component->object_index);
			transform4x3f *matrix = object_node_matrix(object_get(component->object_index), (short)node_index);
			matrix3x3_from_quaternion(&matrix->rotation, &initial->rotation);
			// The original clears the position before copying the default position.
			matrix->position.x = 0.0f;
			matrix->position.y = 0.0f;
			matrix->position.z = 0.0f;
			matrix->scale = 1.0f;
			matrix->position = initial->position;
			matrix4x3_concatenate(&matrices[parent], matrix, matrix);
			updated[node_index >> k_bit_vector_dword_shift] |= mask;
			if (orientations)
			{
				orientations[node_index].rotation = initial->rotation;
				orientations[node_index].position = initial->position;
				orientations[node_index].scale = 1.0f;
			}
		}
	}
	// The parent's matrix is ready before its children need it.
	long child = node->child;
	while (child != NONE)
	{
		s_component_node_link *next = &physics->nodes[child];
		component->havok_component_rebuild_node_subtree(child, updated, restore, orientations, orientation_count);
		child = next->sibling;
	}
}

// Returns the estimated distance that the body's collision shape reaches from its origin.
// @retail 0x1d1230
real s_havok_component::havok_component_body_radius_get(long rigid_body_index)
{
	real minimum;
	real maximum;
	hkRigidBody *body = rigid_bodies[rigid_body_index].rigid_body;
	return havok_shape_get_dimensions((c_extent_shape *)body->m_collision_shape, &minimum, &maximum);
}

struct s_component_joint_model
{
	byte unknown00[0x30];
	long override_count;
	s_component_joint_override_group *overrides;
	byte unknown38[0xbc - 0x38];
	s_component_joint_angles *angles;
	byte unknownc0[0xec - 0xc0];
	s_component_joint_hinge *hinges;
};

// Scales model limits and strength for ragdolls and limited hinges. The last matching group supplies the
// strength override if nonzero. Limits can come in either order. Hinge angles change sign, and both hinge
// and twist limits convert from degrees to radians.
// @retail 0x1d35d0
void havok_component_scale_joint_limits(s_havok_component *component, long constraint_index, real scale)
{
	s_havok_component_constraint *component_joint = &component->constraints.data[constraint_index];
	s_component_object_transform_view *object = (s_component_object_transform_view *)havok_object_get(component->object_index);
	s_component_transform_definition *definition =
		(s_component_transform_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	s_component_collision_model_link *model =
		(s_component_collision_model_link *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes;
	s_component_joint_model *physics =
		(s_component_joint_model *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
	real override_strength = 0.0f;
	for (long i = 0; i < physics->override_count; ++i)
	{
		s_component_joint_override_group *group = &physics->overrides[i];
		for (long j = 0; j < group->count; ++j)
		{
			s_component_joint_override *entry = &group->entries[j];
			if (entry->type == component_joint->constraint_type && entry->index == component_joint->definition_index)
			{
				override_strength = entry->strength;
				break;
			}
		}
	}
	switch (component_joint->constraint_type)
	{
	case _physics_joint_ragdoll:
		{
			s_component_joint_angles *angles = &physics->angles[component_joint->definition_index];
			c_havok_ragdoll *joint = (c_havok_ragdoll *)component_joint->constraint;
			joint->twist_low = (angles->twist_minimum > angles->twist_maximum ? angles->twist_maximum : angles->twist_minimum) * scale * k_radians_per_degree;
			joint->twist_high = (angles->twist_minimum > angles->twist_maximum ? angles->twist_minimum : angles->twist_maximum) * scale * k_radians_per_degree;
			// Store the sines of the plane limits and the cosine of the larger cone angle.
			joint->plane_low = (real)sin((angles->plane_minimum > angles->plane_maximum ? angles->plane_maximum : angles->plane_minimum) * scale * k_radians_per_degree);
			joint->plane_high = (real)sin((angles->plane_minimum > angles->plane_maximum ? angles->plane_minimum : angles->plane_maximum) * scale * k_radians_per_degree);
			joint->cone_limit = (real)cos((angles->cone_minimum > angles->cone_maximum ? angles->cone_minimum : angles->cone_maximum) * scale * k_radians_per_degree);
			joint->set_friction((override_strength != 0.0f ? override_strength : angles->strength) * scale);
		}
		break;
	case _physics_joint_limited_hinge:
		{
			s_component_joint_hinge *hinge = &physics->hinges[component_joint->definition_index];
			c_havok_limited_hinge *joint = (c_havok_limited_hinge *)component_joint->constraint;
			real strength = override_strength;
			if (strength == 0.0f)
				strength = hinge->strength;
			joint->friction = strength * scale;
			real negated_minimum = 0.0f - hinge->minimum;
			real negated_maximum = 0.0f - hinge->maximum;
			joint->angle_min = (negated_minimum > negated_maximum ? negated_maximum : negated_minimum) * scale * k_radians_per_degree;
			negated_minimum = 0.0f - hinge->minimum;
			negated_maximum = 0.0f - hinge->maximum;
			joint->angle_max = (negated_minimum > negated_maximum ? negated_minimum : negated_maximum) * scale * k_radians_per_degree;
		}
		break;
	}
}

// Gives the pivot of a joint in the space of its first body, in both outputs; pivot_b does not get the second
// pivot. Springs and sliders give the origin.
// @retail 0x1cff80
void havok_constraint_pivots_get(s_havok_component_constraint const *component_joint, point3f *pivot_a, point3f *pivot_b)
{
	switch (component_joint->constraint_type)
	{
	case _physics_joint_ragdoll:
		{
			c_havok_ragdoll *joint = (c_havok_ragdoll *)component_joint->constraint;
			s_havok_ragdoll_defaults snapshot;
			joint->export_description(&snapshot);
			real x = snapshot.pivot_a.m128_f32[0];
			real y = snapshot.pivot_a.m128_f32[1];
			real z = snapshot.pivot_a.m128_f32[2];
			pivot_a->x = x;
			pivot_a->y = y;
			pivot_a->z = z;
			pivot_b->x = x;
			pivot_b->y = y;
			pivot_b->z = z;
		}
		break;
	case _physics_joint_limited_hinge:
		{
			c_havok_limited_hinge *joint = (c_havok_limited_hinge *)component_joint->constraint;
			s_havok_limited_hinge_defaults snapshot;
			joint->export_description(&snapshot);
			real x = snapshot.pivot_a.m128_f32[0];
			real y = snapshot.pivot_a.m128_f32[1];
			real z = snapshot.pivot_a.m128_f32[2];
			pivot_a->x = x;
			pivot_a->y = y;
			pivot_a->z = z;
			pivot_b->x = x;
			pivot_b->y = y;
			pivot_b->z = z;
		}
		break;
	case _physics_joint_hinge:
		{
			c_havok_hinge *joint = (c_havok_hinge *)component_joint->constraint;
			s_havok_hinge_defaults snapshot;
			joint->export_description(&snapshot);
			real x = snapshot.pivot_a.m128_f32[0];
			real y = snapshot.pivot_a.m128_f32[1];
			real z = snapshot.pivot_a.m128_f32[2];
			pivot_a->x = x;
			pivot_a->y = y;
			pivot_a->z = z;
			pivot_b->x = x;
			pivot_b->y = y;
			pivot_b->z = z;
		}
		break;
	case _physics_joint_ball_and_socket:
		{
			c_havok_ball_socket *joint = (c_havok_ball_socket *)component_joint->constraint;
			s_havok_ball_socket_description snapshot;
			joint->export_description(&snapshot);
			real x = snapshot.pivot_a.m128_f32[0];
			real y = snapshot.pivot_a.m128_f32[1];
			real z = snapshot.pivot_a.m128_f32[2];
			pivot_a->x = x;
			pivot_a->y = y;
			pivot_a->z = z;
			pivot_b->x = x;
			pivot_b->y = y;
			pivot_b->z = z;
		}
		break;
	default:
		*pivot_a = *g_real_math_origin3d;
		*pivot_b = *g_real_math_origin3d;
		break;
	}
}

// The broad phase finds pairs of overlapping boxes. Each body's box is identified by the handle
// immediately after its collision record. The null test below is on that interior record, which
// s_havok_world_collidable groups with the handle and filter in the same view.
CHECK_OFFSET(c_havok_world_object, body, 0xc);
CHECK_OFFSET(c_havok_world_object, handle, 0x1c);
CHECK_OFFSET(s_havok_world_collidable, info, 0x10);

// Only bounds is called here. The preceding slots put it at havok_sweep_get_owner_bounds
// in the virtual table of c_havok_axis_sweep.
class c_component_bounds_lookup
{
public:
	virtual void unused_destructor_slot() = 0;
	virtual void unused_add_box_slot() = 0;
	virtual void unused_insert_boxes_slot() = 0;
	virtual void unused_remove_box_slot() = 0;
	virtual void unused_remove_boxes_slot() = 0;
	virtual void unused_move_boxes_slot() = 0;
	virtual void unused_reorder_boxes_slot() = 0;
	virtual void unused_get_all_bounds_slot() = 0;
	virtual void bounds(void *handle, s_havok_bounds *output) = 0;
};

struct s_component_bounds_world
{
	byte unknown00[0xc4];
	c_component_bounds_lookup *lookup;
};

struct s_component_bounds_body
{
	byte unknown00[0x80];
	real padding;
	byte unknown84[0xc];
};

struct s_component_bounds_model
{
	byte unknown00[0x3c];
	s_component_bounds_body *bodies;
};

// Returns a vector with the same value in all four lanes.
PRIVATE inline __m128 component_bounds_splat(real value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_havok_splat_x);
}

// Returns true if it writes the center and radius of a sphere enclosing the combined body boxes.
// Each box uses the largest nonnegative padding among its model bodies. The sphere has 0.001 extra
// radius. Requires bodies in the world, a physics model and an object definition that permits
// physics bounds. Otherwise returns false and leaves both outputs unchanged.
// @retail 0x1d44f0
bool __stdcall havok_component_bounding_sphere_get(s_havok_component *component, point3f *center, real *radius)
{
	bool result = false;
	if (component->rigid_bodies.size > 0 && TEST_FIELD_BIT(component->is_in_world) && TEST_FIELD_BIT(component->uses_physics_model))
	{
		s_component_object_transform_view *object = (s_component_object_transform_view *)havok_object_get(component->object_index);
		byte *definition_bytes = g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		// The game tests only the low byte of the runtime flags.
		if (!(((s_object_definition const *)definition_bytes)->runtime_flags_low & k_object_skip_physics_bounds_flag))
		{
			s_component_transform_definition *definition = (s_component_transform_definition *)definition_bytes;
			s_component_collision_model_link *model =
				(s_component_collision_model_link *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes;
			s_component_bounds_model *physics =
				(s_component_bounds_model *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
			s_havok_bounds combined;
			for (long i = 0; i < component->rigid_bodies.size; i++)
			{
				long model_body_count = component->rigid_bodies.data[i].model_body_count;
				s_havok_component_rigid_body *body = &component->rigid_bodies.data[i];
				s_havok_world_collidable *collidable =
					&((c_havok_world_shape_owner *)body->rigid_body)->collidable;
				// One rigid body can represent several model bodies.
				real padding = 0.0f;
				for (long j = 0; j < model_body_count; j++)
				{
					s_component_bounds_body *node_body = &physics->bodies[body->model_body_indices[j]];
					padding = padding > node_body->padding ? padding : node_body->padding;
				}
				s_havok_bounds bounds;
				((s_component_bounds_world *)g_physics_simulation_world)->lookup->bounds(
					collidable ? &collidable->info : NULL, &bounds);
				if (padding != 0.0f)
				{
					bounds.lower.m128_f32[0] -= padding;
					bounds.upper.m128_f32[0] += padding;
					bounds.lower.m128_f32[1] -= padding;
					bounds.upper.m128_f32[1] += padding;
					bounds.lower.m128_f32[2] -= padding;
					bounds.upper.m128_f32[2] += padding;
				}
				// The combined box grows to include each padded body.
				if (i == 0)
				{
					combined.lower = bounds.lower;
					combined.upper = bounds.upper;
				}
				else
				{
					combined.lower = _mm_min_ps(combined.lower, bounds.lower);
					combined.upper = _mm_max_ps(combined.upper, bounds.upper);
				}
			}
			// The sphere reaches just past the corners of the combined box.
			__m128 middle = _mm_mul_ps(component_bounds_splat(0.5f), _mm_add_ps(combined.lower, combined.upper));
			__m128 extent = _mm_mul_ps(component_bounds_splat(0.5f), _mm_sub_ps(combined.upper, combined.lower));
			center->x = middle.m128_f32[0];
			center->y = middle.m128_f32[1];
			center->z = middle.m128_f32[2];
			__m128 square = _mm_mul_ps(extent, extent);
			__m128 sum = _mm_add_ss(_mm_shuffle_ps(square, square, k_havok_splat_z),
				_mm_add_ss(_mm_shuffle_ps(square, square, k_havok_splat_y), square));
			__m128 length = _mm_sqrt_ss(sum);
			real half_diagonal;
			_mm_store_ss(&half_diagonal, length);
			*radius = half_diagonal + k_havok_bounds_margin;
			result = true;
		}
	}
	return result;
}

struct s_component_surface
{
	byte unknown00[6];
	short material;
};

struct s_component_surface_mesh
{
	byte unknown00[0x2c];
	s_component_surface *surfaces;
};

// Returns the length before rounding to a single-precision float.
PRIVATE __forceinline unrounded_real component_surface_length(vector3f const *vector)
{
	return (unrounded_real)sqrt(PORT_UNROUNDED(vector->i) * vector->i + PORT_UNROUNDED(vector->j) * vector->j +
		PORT_UNROUNDED(vector->k) * vector->k);
}

/* Replaces the body's surface velocity pointer. The word is copied first to match the original's code. */
PRIVATE __forceinline void component_surface_property_set(hkEntity *entity, s_havok_property_word property)
{
	s_havok_property_word word = property;
	if (havok_entity_property_exists(entity, HAVOK_PROPERTY_SURFACE_VELOCITY_POINTER))
		entity->entity_property_erase(HAVOK_PROPERTY_SURFACE_VELOCITY_POINTER);
	entity->entity_property_put(HAVOK_PROPERTY_SURFACE_VELOCITY_POINTER, word);
}

/* Clears a vector. A function of its own to match the original's code. */
PRIVATE __forceinline void component_surface_vector_clear(hkVector4 *vector)
{
	vector->m_quad = _mm_setzero_ps();
}

// Combines moving surfaces (flag 0x20) using up to three distinct materials. Their summed velocity
// gives the direction. Speed is their mean speed times 2.5, or times 1 if flag 0x40000 disables pushes.
// A nonmoving contact within about 75 degrees of the mean normal counts as support.
// @retail 0x1d87b0
void __stdcall havok_body_update_surface_velocity(s_havok_component_rigid_body *body, long body_index, s_havok_component *component)
{
	long material_count = 0;
	long supporting_contact_count = 0;
	vector3f normal = *g_real_math_zero_vector3d;
	long materials[k_conveyor_material_limit];
	long contact_count = component->contacts.size;
	// Only the first contact with each moving material contributes its normal.
	for (long i = 0; i < contact_count; ++i)
	{
		s_havok_component_contact *contact = &component->contacts.data[i];
		if (contact->rigid_body_index_a == body_index &&
			(contact->surface_flags & k_havok_contact_moving_surface_flag) && material_count < k_conveyor_material_limit)
		{
			s_component_surface *surface =
				&((s_component_surface_mesh *)g_structure_collision_bsp)->surfaces[contact->surface_index];
			bool found = false;
			for (long j = 0; j < material_count; ++j)
			{
				if (surface->material == materials[j])
				{
					found = true;
					break;
				}
			}
			if (!found)
			{
				vector3f_add(&contact->normal, &normal, &normal);
				materials[material_count++] = surface->material;
			}
		}
	}

	if (material_count == 0)
	{
		havok_entity_surface_velocity_pointer_set((hkEntity *)body->rigid_body, 0);
		component_surface_vector_clear(&body->conveyor_motion);
		body->surface_velocity_mode = _surface_velocity_none;
		return;
	}
	unrounded_real length = component_surface_length(&normal);
	if (!(fabs(length) < k_minimum_normalizable_length))
	{
		vector3f_scale(&normal, 1.0f / PORT_ROUNDED(length), &normal);
	}
	else
		normal = *g_real_math_up3d;
	for (long i = 0; i < contact_count; ++i)
	{
		s_havok_component_contact *contact = &component->contacts.data[i];
		if (contact->rigid_body_index_a == body_index &&
			!(contact->surface_flags & k_havok_contact_moving_surface_flag) &&
			dot3f(&contact->normal, &normal) > k_conveyor_support_dot)
			++supporting_contact_count;
	}

	// Each distinct material contributes its speed once, even when several contacts touch it.
	real speed_sum = 0.0f;
	vector3f velocity = *g_real_math_zero_vector3d;
	for (long i = 0; i < material_count; ++i)
	{
		vector3f material_velocity;
		if (!structure_get_surface_velocity(materials[i], &material_velocity))
			material_velocity = *g_real_math_zero_vector3d;
		vector3f_add(&velocity, &material_velocity, &velocity);
		speed_sum += component_surface_length(&material_velocity);
	}
	normalize3d(&velocity);

	vector3f const *scaled = vector3f_scale(&velocity,
		(TEST_FIELD_BIT(component->ignores_surface_velocity) ? 1.0f : k_conveyor_speed_scale) * speed_sum / material_count,
		&velocity);
	hkVector4 *result = &body->conveyor_motion;
	result->set(scaled->i, scaled->j, scaled->k);

	// Without support, mode 1 supplies the velocity through property 0x2003 unless pushes are disabled.
	// With support, mode 2 leaves the push to havok_component_update_contact.
	if (supporting_contact_count == 0)
	{
		body->surface_velocity_mode = _surface_velocity_direct;
		if (TEST_FIELD_BIT(component->ignores_surface_velocity))
			component_surface_property_set((hkEntity *)body->rigid_body, s_havok_property_word(0));
		else
			component_surface_property_set((hkEntity *)body->rigid_body, s_havok_property_word((long)result));
	}
	else
	{
		body->surface_velocity_mode = _surface_velocity_supported;
		component_surface_property_set((hkEntity *)body->rigid_body, s_havok_property_word(0));
	}
}

/* Fills the gap with the last contact. */
static inline void havok_component_contact_swap_remove(s_havok_component_contact_array *array, long index)
{
	array->size--;
	array->data[index] = array->data[array->size];
}

// Removes a contact, fills the gap with the last contact and lets go of the removed contact's impact.
// If its surface was a moving one, the surface velocity of the body is worked out again.
// @retail 0x1d06c0
void __stdcall havok_contact_remove_by_index(s_havok_component *component, long contact_index)
{
	// The arguments' addresses are taken, and contact_index is used again for the index of the body, to match
	// the original's code.
	s_havok_component *const *component_reference = &component;
	long const *index_reference = &contact_index;
	long removed_index = contact_index;
	s_havok_component_contact *contact = &component->contacts.data[contact_index];
	bool update_surface = (bool)((contact->surface_flags >> k_havok_contact_moving_surface_bit) & 1);
	contact_index = contact->rigid_body_index_a;
	long impact_index = contact->impact_index;
	if (impact_index != NONE)
	{
		impact_release(impact_index, (s_impact *)(g_impacts->data +
			(impact_index & k_record_pool_index_mask) * (long)sizeof(s_impact)));
		contact->impact_index = NONE;
	}
	havok_component_contact_swap_remove(&component->contacts, removed_index);
	if (update_surface)
		havok_body_update_surface_velocity(&component->rigid_bodies.data[contact_index], contact_index, component);
}

// Finds and removes one contact by its id and the rigid bodies on both sides.
// @retail 0x1d05d0
void havok_contact_remove_by_id(hkEntity const *entity_a, hkEntity const *entity_b,
	s_havok_component *component, short const *contact_id)
{
	long component_b = havok_entity_property_get(entity_b, HAVOK_PROPERTY_COMPONENT_INDEX);
	long body_a = havok_entity_property_get(entity_a, HAVOK_PROPERTY_RIGID_BODY_INDEX);
	long body_b = havok_entity_property_get(entity_b, HAVOK_PROPERTY_RIGID_BODY_INDEX);
	for (long i = 0; i < component->contacts.size; i++)
	{
		s_havok_component_contact *contact = &component->contacts.data[i];
		if ((short)contact->contact_id == *contact_id && contact->component_b == component_b &&
			body_a == contact->rigid_body_index_a && body_b == contact->rigid_body_index_b)
		{
			havok_contact_remove_by_index(component, i);
			return;
		}
	}
}

// Adds a contact and returns its index. A component keeps at most 28 contacts and gives NONE for more, but a
// biped drops the contact whose normal points up the least to make room. contact_data is not used. For the
// other parameters see havok_component_contact_initialize.
// @retail 0x1d0400
long __stdcall havok_component_contact_add(s_havok_component *component, short contact_id,
	void const *contact_data, long key, long surface_index, long object_index, char contact_surface_flags,
	hkEntity *entity_a, hkEntity *entity_b, real friction, real restitution,
	short material_a, short material_b)
{
	// The original takes the address of the argument without reading the contact data.
	void const *const *contact_data_reference = &contact_data;
	bool has_room = component->contacts.size < k_maximum_component_contacts;
	long result = NONE;
	if (!has_room && ((1 << ((s_component_transform_header *)g_object_headers->data)[
		component->object_index & k_record_pool_index_mask].type) & k_object_biped_flag))
	{
		real lowest_normal_z = FLT_MAX;
		long remove_index = NONE;
		for (long i = 0; i < component->contacts.size; i++)
		{
			s_havok_component_contact *contact = &component->contacts.data[i];

			if (contact->normal.k < lowest_normal_z)
			{
				lowest_normal_z = contact->normal.k;
				remove_index = i;
			}
		}
		if (remove_index != NONE)
		{
			havok_contact_remove_by_index(component, remove_index);
			has_room = true;
		}
	}
	if (has_room)
	{
		result = component->contacts.size;
		s_havok_component_contact_array *array = &component->contacts;
		long old_size = array->size;
		long new_size = old_size + 1;
		long capacity = array->capacity_and_flags & k_havok_array_capacity_mask;
		if (capacity < new_size)
		{
			capacity *= 2;
			havok_array_set_capacity(array, new_size >= capacity ? new_size : capacity, sizeof(s_havok_component_contact));
		}
		// Initialization takes the signed ID and flag bytes through its own view.
		s_component_contact_view *entry = (s_component_contact_view *)&array->data[old_size];
		array->size = new_size;
		if (entry)
			havok_component_contact_initialize(entry, contact_id, surface_index, key, entity_a, entity_b, object_index,
				contact_surface_flags, friction, restitution, material_a, material_b);
		// The new contact already participates in the surface velocity calculation.
		// Its normal is filled in later by the caller's havok_component_update_contact.
		if (array->data[result].surface_flags & k_havok_contact_moving_surface_flag)
		{
			long body_index = havok_entity_property_get(entity_a, HAVOK_PROPERTY_RIGID_BODY_INDEX);
			havok_body_update_surface_velocity(&component->rigid_bodies.data[body_index], body_index, component);
		}
	}
	return result;
}

struct s_component_node_body_link
{
	short node;
	byte unknown02[0x90 - 2];
};

struct s_component_node_parent
{
	byte unknown00[6];
	short parent;
	byte unknown08[4];
};

// This view of s_shape_block_table gives the joint and pose calculations a typed array
// of node parents. The shared table stores the nodes as bytes.
struct s_component_node_body_model
{
	byte unknown00[0x38];
	long body_count;
	s_component_node_body_link *bodies;
	byte unknown40[0xc8 - 0x40];
	long node_count;
	s_component_node_parent *nodes;
};

// Returns the last rigid body index with model bodies, or NONE. The console's preliminary search cannot affect
// the result. It keeps reading the original node's parent and can loop forever if that parent exists
// and neither node has a model body.
// @retail 0x1cfe70
long havok_component_last_mapped_body(s_havok_component *component, long node_index)
{
	s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[
		((s_component_transform_header *)g_object_headers->data)[
			component->object_index & k_record_pool_index_mask].object->definition_index & k_tag_index_mask].bytes;
	s_component_collision_model_link *model =
		(s_component_collision_model_link *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes;
	s_component_node_body_model *physics =
		(s_component_node_body_model *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
	long model_body_index = NONE;
	if (node_index < physics->node_count)
	{
		long current_node = node_index;
		s_component_node_parent *node = &physics->nodes[current_node];
		do
		{
			for (long i = 0; i < physics->body_count; i++)
			{
				if (physics->bodies[i].node == current_node)
				{
					model_body_index = i;
					break;
				}
			}
			current_node = node->parent;
			PORT_ONLY(break;) // the search has no use, and it would not end
		} while (node->parent != NONE && model_body_index == NONE);
	}
	if (model_body_index == NONE)
	{
		for (long i = 0; i < physics->body_count; i++)
		{
			if (physics->bodies[i].node == NONE)
				break;
		}
	}
	long result = NONE;
	for (long i = 0; i < component->rigid_bodies.size; i++)
	{
		if (component->rigid_bodies.data[i].model_body_count > 0)
			result = i;
	}
	return result;
}

struct s_component_child_frame
{
	byte unknown00[0x10];
	hkTransform transform;
};

// A list shape supplies one local frame for each model body in the list. Only get_frame
// is called here. The preceding slots hold its place in the shape's virtual table.
class c_component_child_frames
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual void unused_shape_kind_slot() {}
	virtual void unused_bounds_slot() {}
	virtual void unused_reach_slot() {}
	virtual void unused_cast_ray_slot() {}
	virtual void unused_collect_hit_slot() {}
	virtual void unused_child_count_slot() {}
	virtual void unused_first_key_slot() {}
	virtual void unused_next_key_slot() {}
	virtual s_component_child_frame *get_frame(long index, void *buffer)
	{
		return NULL;
	}
};

// Converts the child's axes and position to a game matrix with unit scale.
PRIVATE inline void component_frame_matrix(hkTransform const *frame, transform4x3f *matrix)
{
	matrix->scale = 1.0f;
	vector3d_from_havok(&matrix->forward, &frame->m_rotation.m_col0);
	vector3d_from_havok(&matrix->left, &frame->m_rotation.m_col1);
	vector3d_from_havok(&matrix->up, &frame->m_rotation.m_col2);
	vector3d_from_havok((vector3f *)&matrix->position, &frame->m_translation);
}

/* Reads a list shape's child transform. The shape can build the frame in the supplied buffer. */
PRIVATE __forceinline void component_child_frame_matrix(c_component_child_frames *shape, long index, transform4x3f *matrix)
{
	hkVector4 buffer[k_havok_collection_child_buffer_vectors];
	s_component_child_frame *frame = shape->get_frame(index, buffer);
	component_frame_matrix(&frame->transform, matrix);
}

/* These views extend s_component_node_object and s_component_node_render_model with the fields
   needed by havok_component_update_node_matrices. */
struct s_havok_object_pose_view
{
	long definition_index;
	byte unknown04[0x110 - 4];
	short orientations_size;
	short orientations_offset;
	byte unknown114[2];
	short matrices_offset;
};

struct s_havok_render_node_table
{
	byte unknown00[0x48];
	long node_count;
	s_component_node_default *nodes;
};

/* Copies rigid body transforms to unmarked model nodes, adds height_offset and marks the nodes in updated.
   Skips single-root components and keyframed bodies. The subtree pass restores unmarked ancestors
   below the root and updates relative poses if the object has orientation storage. */
// @retail 0x1d3920
void __stdcall havok_component_update_node_matrices(byte *component_bytes, dword *updated, real height_offset)
{
	/* The arguments are read through their addresses to match the original's code. */
	byte *const *component_reference = &component_bytes;
	dword *const *updated_reference = &updated;
	real const *offset_reference = &height_offset;
	s_havok_component *component = (s_havok_component *)*component_reference;
	if (TEST_FIELD_BIT(component->is_single_root_body) || component->rigid_bodies.size <= 0)
		return;
	long object_index = component->object_index;
	s_havok_object_pose_view *object = (s_havok_object_pose_view *)havok_object_get(object_index);
	s_component_transform_definition *definition =
		(s_component_transform_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model =
		(s_model_tag_view *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes;
	s_component_node_body_model *physics = (s_component_node_body_model *)g_tag_instances[
		model->physics_model_index & k_tag_index_mask].bytes;
	s_havok_render_node_table *render_model =
		(s_havok_render_node_table *)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
	long orientation_count = 0;
	rigid_transform_scaled *orientations = NULL;
	bool changed = false;
	dword restore_mask[k_node_mask_dword_count] = {};
	// This form stands to match the original's code.
	if (((s_havok_object_pose_view *)havok_object_get(object_index))->orientations_offset != NONE)
	{
		// Each rigid_transform_scaled is 32 bytes.
		orientation_count = (dword)object->orientations_size >> k_havok_orientation_size_shift;
		orientations = (rigid_transform_scaled *)((byte *)object + object->orientations_offset);
	}
	for (long i = 0; i < component->rigid_bodies.size; i++)
	{
		// The first model body supplies the reference node for the whole group.
		s_component_node_body_link *first_body = &physics->bodies[component->rigid_bodies.data[i].model_body_indices[0]];
		if (component->rigid_bodies.data[i].model_body_count > 0)
		{
			for (long j = 0; j < component->rigid_bodies.data[i].model_body_count; j++)
			{
				s_component_node_body_link *link = &physics->bodies[component->rigid_bodies.data[i].model_body_indices[j]];
				if (link->node == NONE || havok_component_rigid_body_get(i, component)->m_motion->kind_code() == _havok_motion_kind_keyframed)
					continue;
				long node = link->node;
				if ((*updated_reference)[node >> k_bit_vector_dword_shift] & (1 << (node & k_bit_vector_dword_mask)))
					continue;
				/* Skip descendants of the body's first node in this pass. */
				long ancestor = link->node;
				bool is_first_node_or_descendant = false;
				for (; ancestor != NONE; ancestor = physics->nodes[ancestor].parent)
				{
					if (ancestor == first_body->node)
					{
						is_first_node_or_descendant = true;
						break;
					}
				}
				if (is_first_node_or_descendant && link->node != first_body->node)
					continue;
				long parent = physics->nodes[node].parent;
				transform4x3f *matrix = &component_node_matrices(component->object_index)[node];
				component->rigid_body_matrix_get(i, matrix);
				matrix->position.z += *offset_reference;
				if (link->node != first_body->node)
				{
					transform4x3f frame_matrix;
					c_component_child_frames *shape =
						(c_component_child_frames *)component->rigid_bodies.data[i].rigid_body->m_collision_shape;
					/* The helper holds the child frame buffer to match the original's code. */
					component_child_frame_matrix(shape, j, &frame_matrix);
					matrix4x3_concatenate(matrix, &frame_matrix, matrix);
				}
				(*updated_reference)[link->node >> k_bit_vector_dword_shift] |= 1 << (link->node & k_bit_vector_dword_mask);
				changed = true;
				restore_mask[link->node >> k_bit_vector_dword_shift] |= 1 << (link->node & k_bit_vector_dword_mask);
				while (parent != NONE)
				{
					s_component_node_parent *above = &physics->nodes[parent];
					restore_mask[parent >> k_bit_vector_dword_shift] |= 1 << (parent & k_bit_vector_dword_mask);
					parent = above->parent;
				}
			}
		}
	}
	// The subtree pass fills missing ancestors once all body poses are known.
	if (changed && render_model->node_count > 0)
		component->havok_component_rebuild_node_subtree(0, *updated_reference, restore_mask, orientations, orientation_count);
}

// Computes a transform from the child frames of two nodes driven by the same rigid body. When either is
// the first child, it gives node_b relative to node_a. Otherwise it applies the inverse of node_a's frame
// first, then node_b's frame. The body is read through the component at each use to match the original's code.
// @retail 0x1d83e0
void havok_body_relative_node_transform(s_havok_component *component, long body_index, long node_a, long node_b,
	transform4x3f *matrix)
{
	s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[
		((s_component_transform_header *)g_object_headers->data)[
			component->object_index & k_record_pool_index_mask].object->definition_index & k_tag_index_mask].bytes;
	s_component_collision_model_link *model =
		(s_component_collision_model_link *)g_tag_instances[definition->model_index & k_tag_index_mask].bytes;
	s_component_node_body_model *physics =
		(s_component_node_body_model *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
	long child_a = NONE;
	long child_b = NONE;
	for (long i = 0; i < component->rigid_bodies.data[body_index].model_body_count && (child_a == NONE || child_b == NONE); i++)
	{
		s_component_node_body_link *link = &physics->bodies[component->rigid_bodies.data[body_index].model_body_indices[i]];
		if (link->node == node_a && child_a == NONE)
			child_a = i;
		if (link->node == node_b && child_b == NONE)
			child_b = i;
	}
	c_component_child_frames *shape =
		(c_component_child_frames *)component->rigid_bodies.data[body_index].rigid_body->m_collision_shape;
	hkVector4 buffer_a[k_havok_collection_child_buffer_vectors];
	hkVector4 buffer_b[k_havok_collection_child_buffer_vectors];
	if (child_a == 0)
	{
		s_component_child_frame *frame = shape->get_frame(child_b, buffer_a);
		component_frame_matrix(&frame->transform, matrix);
	}
	else if (child_b == 0)
	{
		s_component_child_frame *frame = shape->get_frame(child_a, buffer_a);
		component_frame_matrix(&frame->transform, matrix);
		matrix4x3_invert(matrix, matrix);
	}
	else
	{
		s_component_child_frame *frame_a = shape->get_frame(child_a, buffer_a);
		s_component_child_frame *frame_b = shape->get_frame(child_b, buffer_b);
		hkTransform inverse;
		s_extent_transform relative;
		inverse.transform_set_to_inverse(frame_a->transform);
		relative.compose((s_extent_transform const *)&frame_b->transform, (s_extent_transform const *)&inverse);
		component_frame_matrix((hkTransform const *)&relative, matrix);
	}
}

/* Shortens the vector to the maximum length if needed and returns true if it changed. */
PRIVATE __forceinline bool velocity_limit_length(vector3f *velocity, real maximum)
{
	real length_squared = velocity->k * velocity->k;
	length_squared += velocity->j * velocity->j;
	length_squared += velocity->i * velocity->i;
	bool limited = length_squared > maximum * maximum;
	if (limited)
		scale_vector_by_double(velocity, maximum / sqrt(length_squared), velocity);
	return limited;
}

/* Limits body speeds, saves each body's state and applies gravity to awake dynamic bodies unless disabled.
   Runs while the component is in the world and any body is awake. Fixed and keyframed bodies keep
   their velocities. A rotation lock leaves angular velocity alone. Vehicles can scale gravity. */
// @retail 0x1ced00
void havok_component_step_velocities(s_havok_component *component)
{
	if (TEST_FIELD_BIT(component->is_in_world) && havok_component_any_rigid_body_active(component))
	{
		vector3f gravity_change;
		real tick_seconds = g_game_time_globals->seconds_per_tick;
		real gravity = g_physics_globals->gravity;
		gravity_change.i = 0.0f;
		gravity_change.j = 0.0f;
		gravity_change.k = 0.0f - tick_seconds * gravity;
		object_request_late_update(component->object_index);
		if (!TEST_FIELD_BIT(component->ignores_gravity) &&
			((1 << ((s_component_transform_header *)g_object_headers->data)[
				component->object_index & k_record_pool_index_mask].type) & k_object_vehicle_flag))
			vehicle_scale_gravity(component->object_index, &gravity_change);
		for (long i = 0; i < component->rigid_bodies.size; i++)
		{
			if (havok_component_rigid_body_get(i, component)->m_motion->kind_code() != _havok_motion_kind_keyframed)
			{
				vector3f linear;
				vector3f angular;
				rigid_body_velocities_get(havok_component_rigid_body_get(i, component), &linear, &angular);
				if (velocity_limit_length(&linear, k_havok_maximum_linear_speed))
					havok_component_rigid_body_linear_velocity_set(i, component, &linear);
				if (velocity_limit_length(&angular, k_havok_maximum_angular_speed))
					havok_component_rigid_body_angular_velocity_set(i, component, &angular);
			}
			havok_component_rigid_body_state_update(i, component);
			if (havok_component_rigid_body_get(i, component)->body_is_simulating().m_bool &&
				!TEST_FIELD_BIT(component->ignores_gravity) &&
				havok_component_rigid_body_get(i, component)->m_motion->kind_code() != _havok_motion_kind_keyframed &&
				!havok_component_rigid_body_get(i, component)->m_fixed)
				component->rigid_body_linear_velocity_change(i, &gravity_change);
		}
	}
}

// Finds the two bodies of a joint and its frame in each. The frame of a node that is not the first of its
// body is moved into the frame of the body. Without a body for the second node the joint holds to the fixed
// body of the world, in the place where the first frame is now. The two searches for a child have no effect.
// @retail 0x1d7ef0
void havok_constraint_resolve_body_frames(hkTransform *frame_a, s_havok_component *component,
	s_component_frame_owner *owner, s_list_rigid_bodies const *mapping, hkTransform *frame_b,
	hkRigidBody **body_a, hkRigidBody **body_b, s_component_frame_pair const *pair)
{
	long node_a = pair->node_a;
	long index_a = node_a == NONE ? mapping->unlisted : mapping->bodies[node_a];
	long model_body_count = component->rigid_bodies.data[index_a].model_body_count;
	s_component_node_body_link *first = &owner->physics->bodies[component->rigid_bodies.data[index_a].model_body_indices[0]];
	long child = 0;
	for (; child < model_body_count; child++)
	{
		if (owner->physics->bodies[component->rigid_bodies.data[index_a].model_body_indices[child]].node == pair->node_a)
			break;
	}
	// The first model body supplies the reference frame.
	if (first->node != pair->node_a)
	{
		transform4x3f relative;
		transform4x3f matrix;
		havok_body_relative_node_transform(component, index_a, first->node, node_a, &relative);
		matrix4x3_concatenate(&relative, &pair->frame_a, &matrix);
		component_matrix_frame(&matrix, frame_a);
	}
	else
		component_matrix_frame(&pair->frame_a, frame_a);
	*body_a = component->rigid_bodies.data[index_a].rigid_body;
	// A missing second node leaves the joint attached to the world.
	long node_b = NONE;
	long index_b = NONE;
	if (pair->node_b != NONE)
	{
		node_b = pair->node_b;
		index_b = node_b == NONE ? mapping->unlisted : mapping->bodies[node_b];
	}
	if (index_b != NONE)
	{
		long other_model_body_count = component->rigid_bodies.data[index_b].model_body_count;
		s_component_node_body_link *other_first = &owner->physics->bodies[component->rigid_bodies.data[index_b].model_body_indices[0]];
		long other_child = 0;
		for (; other_child < other_model_body_count; other_child++)
		{
			if (owner->physics->bodies[component->rigid_bodies.data[index_b].model_body_indices[other_child]].node == pair->node_b)
				break;
		}
		if (other_first->node != pair->node_b)
		{
			transform4x3f relative;
			transform4x3f matrix;
			havok_body_relative_node_transform(component, index_b, other_first->node, node_b, &relative);
			matrix4x3_concatenate(&relative, &pair->frame_b, &matrix);
			component_matrix_frame(&matrix, frame_b);
		}
		else
			component_matrix_frame(&pair->frame_b, frame_b);
		*body_b = component->rigid_bodies.data[index_b].rigid_body;
	}
	else
	{
		// The anchor matches the first frame in world space.
		((s_extent_transform *)frame_b)->compose(
			(s_extent_transform const *)&(*body_a)->m_motion->m_transform,
			(s_extent_transform const *)frame_a);
		*body_b = (hkRigidBody *)havok_world_get_fixed_body(g_physics_simulation_world);
	}
}

struct s_havok_contact_geometry
{
	hkVector4 position;
	hkVector4 normal;
};

/* The contact manager looks up points by id. havok_contact_get_properties returns a record starting
   with the impulse. havok_contact_get_geometry supplies the position, separation and normal. */
class c_havok_contact_manager_view
{
public:
	virtual void destroy() = 0;
	virtual void havok_contact_manager_add_point() = 0;
	virtual void havok_contact_manager_remove_point() = 0;
	virtual void havok_contact_manager_refresh_points() = 0;
	virtual void havok_contact_manager_cleanup() = 0;
	virtual s_havok_friction *havok_contact_get_properties(word contact_id) = 0;
	virtual s_havok_contact_geometry *havok_contact_get_geometry(word contact_id) = 0;
};

// Puts the sum of the first three coordinates in the first lane.
PRIVATE __forceinline __m128 havok_vector_sum_xyz(__m128 vector)
{
	__m128 sum_xy = _mm_add_ss(_mm_shuffle_ps(vector, vector, k_havok_splat_y), vector);
	return _mm_add_ss(_mm_shuffle_ps(vector, vector, k_havok_splat_z), sum_xy);
}

// Returns true for an impact less than 0.35 seconds old, measured in game ticks.
PRIVATE __forceinline bool havok_component_has_recent_impact(s_havok_component const *component)
{
	long current_time = g_game_time_globals->game_time;
	return current_time - component->last_impact_time < real_to_long(g_game_time_globals->ticks_per_second * k_havok_recent_impact_seconds);
}

// Copies the three spatial coordinates, leaving out the fourth lane that can hold separation.
PRIVATE __forceinline void havok_vector_copy_xyz(hkVector4 const *source, real *destination)
{
	real x = (*source)(0);
	real z = (*source)(2);
	real y = (*source)(1);
	destination[0] = x;
	destination[1] = y;
	destination[2] = z;
}

// This view names bit 11 of the object's rigid_body_flags word.
struct s_havok_collision_damage_flags
{
	word flags_before_damage_check : 11;
	word needs_collision_damage_check : 1;
	word flags_after_damage_check : 4;
};

// Refreshes the contact point, normal, separation and impulse per unit mass (with a divisor of at least 1).
// The stored contact calls this component's body A. is_second_body tells whether Havok lists it
// second in the pair. If so, reverse the normal. Otherwise supply friction and restitution to Havok.
// Flags the object for a collision damage check on strong, breakable or recent-impact contacts.
// Applies a conveyor push to existing moving contacts when the body also has support and pushes are enabled.
// @retail 0x1cf520
void havok_component_update_contact(s_havok_component_contact *contact, c_havok_contact_manager_view *contact_manager, bool is_new_contact, bool is_second_body, long component_index, long rigid_body_index)
{
	s_havok_contact_geometry *geometry = contact_manager->havok_contact_get_geometry(contact->contact_id);
	s_havok_friction *contact_properties = contact_manager->havok_contact_get_properties(contact->contact_id);
	s_havok_component *component = havok_component_get(component_index);
	contact->separation = geometry->position(s_havok_closest_hit::k_havok_hit_distance_lane);
	havok_vector_copy_xyz(&geometry->position, contact->position.n);
	havok_vector_copy_xyz(&geometry->normal, contact->normal.n);
	// The original calls the motion kind method even though it discards the result.
	component->rigid_bodies.data[rigid_body_index].rigid_body->m_motion->kind_code();
	hkRigidBody *body = component->rigid_bodies.data[rigid_body_index].rigid_body;
	real mass = MAX(1.0f, body->m_motion->getMass());
	real impulse_magnitude = contact_properties->impulse >= 0.0f ? contact_properties->impulse : 0.0f - contact_properties->impulse;
	if (!real_value_is_finite(impulse_magnitude))
		impulse_magnitude = 0.0f;
	contact->impulse = impulse_magnitude / mass;
	if (is_second_body)
		vector3f_scale(&contact->normal, -1.0f, &contact->normal);
	else
		havok_component_friction_get(contact_properties, component_index, contact);
	if (contact->impulse > k_collision_damage_impulse_threshold ||
		(contact->surface_flags & k_havok_contact_breakable_surface_flag) ||
		havok_component_has_recent_impact(component))
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(component->object_index);
		s_havok_collision_damage_flags *object_flags = (s_havok_collision_damage_flags *)&object->rigid_body_flags;
		object_flags->needs_collision_damage_check = true;
	}
	// In supported conveyor mode, an existing moving contact pushes along the conveyor unless disabled.
	// The impulse uses one fifth of the momentum difference along that direction, targeting 60% of conveyor speed.
	if (!is_new_contact && (contact->surface_flags & k_havok_contact_moving_surface_flag))
	{
		if (component->rigid_bodies.data[contact->signed_rigid_body_index_a].surface_velocity_mode == _surface_velocity_supported &&
			!TEST_FIELD_BIT(component->ignores_surface_velocity))
		{
			s_havok_component_rigid_body *body_entry = &component->rigid_bodies.data[contact->signed_rigid_body_index_a];
			hkVector4 push_velocity;
			vector3f conveyor_velocity;
			vector3d_from_havok(&conveyor_velocity, &body_entry->conveyor_motion);
			havok_from_vector3d(&push_velocity, &conveyor_velocity);
			hkRigidBody *pushed_body = body_entry->rigid_body;
			__m128 speed_fraction = _mm_set_ss(k_conveyor_push_speed_fraction);
			push_velocity.m_quad =
				_mm_mul_ps(_mm_shuffle_ps(speed_fraction, speed_fraction, k_havok_splat_x), push_velocity.m_quad);
			__m128 velocity_squares = _mm_mul_ps(push_velocity.m_quad, push_velocity.m_quad);
			real speed_squared;
			_mm_store_ss(&speed_squared, havok_vector_sum_xyz(_mm_mul_ps(push_velocity.m_quad, push_velocity.m_quad)));
			if (speed_squared > k_conveyor_push_minimum_speed_squared)
			{
				hkVector4 push_impulse;
				hkVector4 point_velocity;
				push_impulse.m_quad = push_velocity.m_quad;
				pushed_body->m_motion->getPointVelocity(geometry->position, point_velocity);
				__m128 length_squared = havok_vector_sum_xyz(velocity_squares);
				// One Newton step refines the reciprocal length before the push direction is formed.
				__m128 inverse_length_estimate = _mm_rsqrt_ss(length_squared);
				__m128 inverse_length = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(length_squared, inverse_length_estimate), inverse_length_estimate));
				inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse_length_estimate), inverse_length);
				__m128 push_direction =
					_mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, k_havok_splat_x), push_velocity.m_quad);
				__m128 direction_products = _mm_mul_ps(point_velocity.m_quad, push_direction);
				real speed;
				_mm_store_ss(&speed, havok_vector_sum_xyz(direction_products));
				__m128 speed_along_push = _mm_set_ss(speed);
				push_impulse.m_quad = _mm_sub_ps(push_impulse.m_quad,
					_mm_mul_ps(_mm_shuffle_ps(speed_along_push, speed_along_push, k_havok_splat_x), push_direction));
				// The push calls s_mass_owner::get_body_mass through this body view.
				// It returns zero for zero inverse mass, without the minimum of one used above.
				real impulse_scale = ((s_mass_owner *)pushed_body)->get_body_mass() * k_conveyor_push_impulse_fraction;
				__m128 impulse_factor = _mm_set_ss(impulse_scale);
				push_impulse.m_quad =
					_mm_mul_ps(_mm_shuffle_ps(impulse_factor, impulse_factor, k_havok_splat_x), push_impulse.m_quad);
				((s_havok_body_motion_control *)pushed_body)->havok_body_apply_point_impulse(push_impulse, geometry->position);
			}
		}
	}
}

// The update reads only the ID of each s_havok_agent_contact_point. Byte arrays preserve this view's alignment.
struct s_havok_contact_point_entry
{
	byte position_separation_and_normal[sizeof(s_havok_contact_geometry)];
	word contact_id;
	byte pad22[0xe];
};

CHECK_SIZE(s_havok_contact_point_entry, 0x30);
CHECK_OFFSET(s_havok_contact_point_entry, contact_id, 0x20);

struct s_havok_contact_point_list
{
	s_havok_contact_point_entry *points;
	long point_count;
};

// Refreshes the stored contacts between two bodies, one of them of this component, when the physics library
// has updated its contact points. The points are found by their ids.
// @retail 0x1d0770
void havok_component_refresh_pair_contacts(s_havok_contact_update_event *event, s_havok_component *component, long component_index,
	long other_component_index, long rigid_body_index, long other_rigid_body_index)
{
	for (long point_index = 0; point_index < (*event->contact_points)->point_count; ++point_index)
	{
		s_havok_contact_point_entry *point = &(*event->contact_points)->points[point_index];
		for (long contact_index = 0; contact_index < component->contacts.size; ++contact_index)
		{
			s_havok_component_contact *contact = &component->contacts.data[contact_index];
			if (contact->contact_id == point->contact_id && contact->component_b == other_component_index &&
				rigid_body_index == contact->rigid_body_index_a && other_rigid_body_index == contact->signed_rigid_body_index_b &&
				event->body_a->collidable_kind == _havok_collidable_kind_rigid_body && event->body_a->entity)
			{
				// other_shape is never read. It is written this way to match the original's code.
				struct
				{
					void *volatile other_shape;
					bool is_second_body;
				} side;
				side.is_second_body = event->body_a->entity != event->receiving_entity;
				if (side.is_second_body)
					side.other_shape = event->body_a->shape;
				else
					side.other_shape = event->body_b->shape;
				havok_component_update_contact(contact, event->contact_manager,
					false, side.is_second_body, component_index, rigid_body_index);
			}
		}
	}
}

// Builds the bodies of a crate. Bit 0 of crate_flags marks a highest body level of 0 or 1.
// @retail 0x1d56a0
void havok_component_build_crate_bodies(s_havok_component *component)
{
	s_component_collision_object *object =
		((s_component_collision_header *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
	component->maximum_body_level = havok_component_build_from_model(component, false, false, true);
	if (component->maximum_body_level <= k_maximum_low_body_level)
		object->crate_flags |= k_crate_low_body_level_flag;
	else
		object->crate_flags &= ~k_crate_low_body_level_flag;
}

// Builds the single character body of a creature from its definition and physics state unless physics flag bit 5 is set.
// @retail 0x1d6ca0
void havok_component_build_creature_body(s_havok_component *component)
{
	s_creature_datum *object = (s_creature_datum *)
		((s_component_collision_header *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
	havok_component_add_character_body(component,
		&((s_creature_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->physics,
		object->physics, _collision_layer_creature, _collision_layer_creature, false,
		(byte)object->mode == _character_physics_fallen);
}

// Placement needs only the type query to find a swept shape's child.
class c_shape_metadata_view
{
public:
	virtual void unused_destructor_slot() = 0;
	virtual void unused_copy_name_slot() = 0;
	virtual void unused_set_name_slot() = 0;
	virtual void unused_get_type_descriptor_slot() = 0;
	virtual void unused_add_referenced_object_slot() = 0;
	virtual long type() = 0;
	long unknown04;
	long metadata;
};

// The bounded query takes this layout as an s_vehicle_ray. Only the hit test matters for placement.
struct s_havok_placement_ray
{
	point3f origin;
	vector3f displacement;
	real hit_fraction;
	vector3f hit_normal;
};

/* Each triple stores the bits of a direction vector. The zero vector tests the target itself.
   The other entries cover the axes and diagonals, with the nine downward directions last. */
const dword g_havok_component_placement_direction_table[k_placement_direction_count * 3] =
{
	0x0, 0x0, 0x0, 0x3f800000, 0x0, 0x0, 0x0, 0x0, 0x3f800000,
	0x3f3504f3, 0x0, 0x3f3504f3, 0x3f13cd3a, 0x3f13cd3a, 0x3f13cd3a, 0x3f13cd3a, 0xbf13cd3a, 0x3f13cd3a,
	0x3f3504f3, 0x3f3504f3, 0x0, 0x3f3504f3, 0xbf3504f3, 0x0, 0x0, 0x3f3504f3, 0x3f3504f3,
	0x0, 0xbf3504f3, 0x3f3504f3, 0xbf800000, 0x0, 0x0, 0x0, 0x3f800000, 0x0,
	0x0, 0xbf800000, 0x0, 0xbf3504f3, 0xbf3504f3, 0x0, 0xbf3504f3, 0x3f3504f3, 0x0,
	0xbf3504f3, 0x0, 0x3f3504f3, 0xbf13cd3a, 0xbf13cd3a, 0x3f13cd3a, 0xbf13cd3a, 0x3f13cd3a, 0x3f13cd3a,
	0x0, 0x0, 0xbf800000, 0x3f3504f3, 0x0, 0xbf3504f3, 0xbf3504f3, 0x0, 0xbf3504f3,
	0x0, 0x3f3504f3, 0xbf3504f3, 0x0, 0xbf3504f3, 0xbf3504f3, 0x3f13cd3a, 0x3f13cd3a, 0xbf13cd3a,
	0x3f13cd3a, 0xbf13cd3a, 0xbf13cd3a, 0xbf13cd3a, 0xbf13cd3a, 0xbf13cd3a, 0xbf13cd3a, 0x3f13cd3a, 0xbf13cd3a
};

/* Returns true if it finds a clear placement near target and writes the object's position
   in clear_position and its cluster in location. A cluster is a region of the level.
   Tests downward directions only with allow_downward. The shape must be clear and the offset
   point outside solids. If root_point is supplied, the bounded ray from it to the offset point
   must also pass the hit test without a hit.
   Failed tests can also write the outputs. */
// @retail 0x1d48f0
bool s_havok_component::havok_component_find_clear_position(point3f *clear_position, long rigid_body_index, long collision_layer, point3f const *target,
	vector3f const *offset, s_location *location, real minimum_radius, real radius, bool allow_downward,
	point3f const *root_point, long root_object_index)
{
	c_contact_query_bounds_volume *reach_volume = NULL;
	long root_component_index = NONE;
	// Floating-point exceptions are masked during the queries.
	_control87(k_fpu_default_control, k_fpu_exception_mask);
	_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
	if (root_point)
	{
		// The search box includes the root point for rays to the offset points.
		c_contact_query_bounds_info reach_info;
		real half_extent = radius + k_havok_bounds_margin;
		reach_info.minimum.set(target->x - half_extent, target->y - half_extent, target->z - half_extent);
		reach_info.maximum.set(target->x + half_extent, target->y + half_extent, target->z + half_extent);
		if (reach_info.minimum(0) + k_havok_bounds_margin > root_point->x)
			reach_info.minimum(0) = root_point->x - k_havok_bounds_margin;
		if (root_point->x > reach_info.maximum(0) - k_havok_bounds_margin)
			reach_info.maximum(0) = root_point->x + k_havok_bounds_margin;
		if (reach_info.minimum(1) + k_havok_bounds_margin > root_point->y)
			reach_info.minimum(1) = root_point->y - k_havok_bounds_margin;
		if (root_point->y > reach_info.maximum(1) - k_havok_bounds_margin)
			reach_info.maximum(1) = root_point->y + k_havok_bounds_margin;
		if (reach_info.minimum(2) + k_havok_bounds_margin > root_point->z)
			reach_info.minimum(2) = root_point->z - k_havok_bounds_margin;
		if (root_point->z > reach_info.maximum(2) - k_havok_bounds_margin)
			reach_info.maximum(2) = root_point->z + k_havok_bounds_margin;
		// Both query filters put the object slot plus one in the upper 16 bits.
		// The low five bits select the collision layer.
		reach_info.collision_filter = ((object_index + 1) << k_collision_filter_group_shift) | collision_layer;
		reach_volume = new c_contact_query_bounds_volume(&reach_info);
		((c_contact_query_world *)g_physics_simulation_world)->add(reach_volume);
		if (root_object_index != NONE)
			root_component_index = havok_object_get(root_object_index)->havok_component_index;
	}
	bool is_found = false;
	long direction_count = k_placement_direction_count - (allow_downward ? 0 : k_placement_downward_direction_count);
	hkTransform body_transform;
	c_contact_query_transform_volume *shape_volume;
	{
		c_contact_query_transform_info shape_info;
		hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, this);
		c_shape_metadata_view *body_shape = (c_shape_metadata_view *)rigid_body->m_collision_shape;
		// A swept shape gives way to the shape inside it.
		if (body_shape->type() == _havok_shape_type_convex_sweep)
			body_shape = (c_shape_metadata_view *)((c_havok_swept_shape *)body_shape)->child;
		body_transform.set(rigid_body->m_motion->m_transform);
		shape_info.collision_shape = body_shape;
		shape_info.transform.set(body_transform);
		shape_info.collision_filter = ((object_index + 1) << k_collision_filter_group_shift) | collision_layer;
		shape_volume = new c_contact_query_transform_volume(&shape_info);
	}
	((c_contact_query_world *)g_physics_simulation_world)->add(shape_volume);
	c_contact_presence presence;

	// Each candidate must pass the shape, point and optional ray tests before the cluster lookup.
	for (long direction_index = 0; direction_index < direction_count; ++direction_index)
	{
		vector3f direction = ((vector3f const *)g_havok_component_placement_direction_table)[direction_index];
		// A positive minimum skips purely vertical and zero directions. The final multiplication
		// by radius also scales the horizontal shift, giving it length minimum_radius times radius.
		if (minimum_radius > 0.0f)
		{
			vector3f flat_direction = ((vector3f const *)g_havok_component_placement_direction_table)[direction_index];
			flat_direction.k = 0.0f;
			if (normalize3d(&flat_direction) == 0.0f)
				continue;
			vector3f radial;
			vector3f_scale(&flat_direction, minimum_radius, &radial);
			real shortening = (radius - minimum_radius) / radius;
			vector3f_scale(&direction, shortening, &direction);
			direction.i += radial.i;
			direction.j += radial.j;
			direction.k += radial.k;
		}
		clear_position->x = direction.i * radius + target->x;
		clear_position->y = direction.j * radius + target->y;
		clear_position->z = direction.k * radius + target->z;
		body_transform.m_translation.set(clear_position->x, clear_position->y, clear_position->z);
		presence.found = false;
		((c_havok_placed_query_shape *)shape_volume)->query_shape_set_transform(body_transform);
		((c_contact_query_dispatch *)shape_volume)->query_penetrations(&presence);
		if (presence.found)
			continue;
		point3f offset_point = *clear_position;
		offset_point.x += offset->i;
		offset_point.y += offset->j;
		offset_point.z += offset->k;
		long ignored_object_index = object_index;
		// This point test reads only the origin of a ray.
		if (collision_point_is_inside_solid(k_collision_clear_position_mask, (s_vehicle_ray const *)&offset_point, ignored_object_index, NONE))
			continue;
		if (reach_volume)
		{
			// The ray test clamps both endpoints to the search box.
			// It ignores the root component only when root_component_index is not NONE.
			s_havok_placement_ray reach_ray;
			reach_ray.origin = *root_point;
			vector3d_from_points3d(&reach_ray.origin, &offset_point, &reach_ray.displacement);
			if (((c_havok_bounds_volume_ray_query *)reach_volume)->havok_bounded_ray_find_nearest((s_vehicle_ray *)&reach_ray, root_component_index) && !is_found)
				continue;
		}

		// The caller needs the object origin, which can differ from the body origin.
		transform4x3f body_matrix;
		transform4x3f object_matrix;
		body_matrix.scale = 1.0f;
		body_matrix.forward.i = body_transform.m_rotation.m_col0(0);
		body_matrix.forward.j = body_transform.m_rotation.m_col0(1);
		body_matrix.forward.k = body_transform.m_rotation.m_col0(2);
		body_matrix.left.i = body_transform.m_rotation.m_col1(0);
		body_matrix.left.j = body_transform.m_rotation.m_col1(1);
		body_matrix.left.k = body_transform.m_rotation.m_col1(2);
		body_matrix.up.i = body_transform.m_rotation.m_col2(0);
		body_matrix.up.j = body_transform.m_rotation.m_col2(1);
		body_matrix.up.k = body_transform.m_rotation.m_col2(2);
		real_point3d_set(&body_matrix.position, body_transform.m_translation(0), body_transform.m_translation(1), body_transform.m_translation(2));
		havok_component_body_to_object(this, &body_matrix, &object_matrix);
		*clear_position = object_matrix.position;
		location_find_for_position(location, clear_position);
		is_found = location->cluster_index != NONE;
		if (is_found)
			break;
	}
	((c_contact_query_world *)g_physics_simulation_world)->remove(shape_volume);
	component_body_release((c_havok_reference_counted *)shape_volume);
	if (reach_volume)
	{
		((c_contact_query_world *)g_physics_simulation_world)->remove(reach_volume);
		havok_reference_remove((c_havok_reference_counted *)reach_volume);
	}
	_mm_setcsr(_mm_getcsr() & k_sse_clear_exception_flags_mask);
	_clearfp();
	_control87(k_fpu_default_control, k_fpu_all_control_mask);
	return is_found;
}
