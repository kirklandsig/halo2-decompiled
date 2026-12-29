// @flags /O2 /Ob1 /arch:SSE /Gr
// A physics component links a game object to its rigid bodies in the physics library.
// Start at physlib_component_new, which makes one without bodies, then physlib_component_build_for_object.
// The rest of the file, by subject:
// - The component itself: its pool, the bodies of crates and creatures, and the release of all its bodies.
//   physlib_component_memory_usage_get counts its bytes for a report in physlib_world.cpp.
// - Properties: the physlib_entity_ functions store on a body the index of its component, its own index there and
//   the address of the velocity that a moving surface gives it.
// - Moving and pushing a component's bodies: the physlib_component_rigid_body_ functions. Each tick
//   physlib_component_step_velocities limits the speeds and applies gravity.
// - Rebuilding: physlib_component_body_states_get and _set keep the bodies' motion across a rebuild.
//   physlib_component_refresh_phantom_bodies rebuilds when the phantom state calls for switching
//   replacement bodies in or out. A phantom is a volume that tracks other bodies and can push them.
// - Phantoms: physlib_phantom_can_accept_object, the counts of overlaps, and the push or turn for one tick
//   in physlib_phantom_compute_velocity_change.
// - Contacts: the physics library reports them to the listener in physlib_collision_listeners.cpp, which adds,
//   refreshes and removes them here. Start at physlib_component_contact_add and physlib_component_update_contact.
//   physlib_body_update_surface_velocity handles contacts with conveyors and other moving surfaces.
//   physlib_component_record_impact_speed keeps the speed of a recent hard impact.
// - Joints between bodies: their list, limits, pivots and frames.
// - The model: physlib_component_update_node_matrices copies body poses to the model's nodes, its moving parts.
//   physlib_component_object_matrix_get gives the pose of the whole object.
// - Space: physlib_component_bounding_sphere_get, and physlib_component_find_clear_position, which looks for
//   a place where a body fits.
// A keyframed body follows prescribed motion. Restitution determines how much a contact bounces.
// Bodies wake and sleep together in groups called islands.
#include "layout_checks.h"
#include "physlib_matrix_compare.h"
#include "physlib_floating_point.h"
#include "angles.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "scratch_pose.h"
#include "physlib_body_motion_control.h"
#include "object_datum.h"
#include "slot_handler.h"
#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "data_array.h"
#include "physlib_body_mass.h"
#include "physlib_components.h"
#include "physlib_body_states.h"
#include "physics_model_body_groups.h"
#include "physlib_transform_query_volume.h"
#include <string.h>
#include <math.h>
#include <new>
#include <float.h>
#include "physlib_reference.h"
#include "boundary_overlap_listener.h"
#include "physlib_swept_shape.h"
#include "physics_model_body_assembly.h"
#include "physlib_closest_hit_collector.h"
#include "model_tag.h"
#include "render_model_tag.h"
#include "physics_allocator.h"
#include "map_tags_and_load_progress.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "physlib_joint_types.h"
#include "physlib_joint_descriptions.h"

#include "x87_round.h"
#include "physlib_growable_array.h"
#include "bipeds.h"
#include "matrix_products.h"
#include "object_transforms.h"
#include "record_pool.h"
#include "physlib_scenery_map.h"
#include "physlib_component_removal.h"
#include "physlib_component_model_bodies.h"
#include "physlib_component_biped_bodies.h"
#include "game_physlib_world.h"
#include "physlib_component_insertion.h"
#include "physlib_contact_properties.h"
#include "physlib_body_drive_to_pose.h"
#include "matrix4x3.h"
#include "breakable_surface_groups.h"
#include "structure_geometry.h"
#include "structure_surface_velocity.h"
#include "game_state_module_callbacks.h"
#include "impacts.h"
#include "object_memory_and_update.h"
#include "vehicles.h"
#include "physlib_world_body_access.h"
#include "physlib_component_body_creation.h"
#include "collision_queries.h"
#include "structure_location.h"
#include "object_tag_definitions.h"
#include "creature_datum.h"
#include "physlib_quaternions.h"
#include "physlib_component_constraints.h"
#include "physlib_phantom_forces.h"
#include "physlib_bounded_ray.h"
#include "vehicle_ray.h"
#include "value_limits.h"
#include "physlib_bsp_surface_keys.h"
#include "physlib_shape_extents.h"
#include "physlib_collection_agent.h"
#include "physlib_world_object.h"
#include "unit_record.h"
#include "physics_globals.h"
#include "physlib_component_query_volumes.h"
#include "object_queries.h"
#include "vector_magnitudes.h"
#include "float_rounding.h"
#include "port_differences.h"

enum
{
	k_physlib_component_alignment_bits = 4,

	k_maximum_component_contacts = 28,
	k_conveyor_material_limit = 3, // Moving materials that can carry one body at a time

	// String IDs of the settings that physlib_component_query_phantom_activity returns
	_phantom_function_active = 0xa000693,
	_phantom_function_speed_ratio = 0xd000691,
	_phantom_function_activity = 0xd000692
};

#define k_physlib_small_bytes_initial_capacity_and_flags (k_physlib_array_unowned_flag | k_physlib_model_body_inline_count)

// s_physlib_phantom_force_definition::flags. The flag for object type n is bit 5 + n.
#define k_phantom_rule_exclude_players_flag 8
#define k_phantom_rule_exclude_non_players_flag 16
#define k_phantom_rule_exclude_depleted_bipeds_flag 0x08000000
#define k_phantom_rule_object_type_bit_offset 5

// s_physlib_component_contact::surface_flags
#define k_physlib_contact_moving_surface_bit 5
#define k_physlib_contact_moving_surface_flag (1 << k_physlib_contact_moving_surface_bit)

// Dividing a size in bytes by 32 gives the number of orientations.
#define k_physlib_orientation_size_shift 5
CHECK_SIZE(rigid_transform_scaled, 1 << k_physlib_orientation_size_shift);

// The search for a clear position can try the target itself and up to 26 directions around it.
#define k_placement_direction_count 27
#define k_placement_downward_direction_count 9

#define k_object_skip_physics_bounds_flag 2 // s_object_definition::runtime_flags_low
#define k_crate_low_body_level_flag 1 // s_component_crate::crate_flags
#define k_phantom_byte_maximum 255.0f
#define k_phantom_zero_threshold 0.001f
#define k_conveyor_support_dot 0.25f // Cosine of about 75 degrees
#define k_conveyor_speed_scale 2.5f
#define k_physlib_bounds_margin 0.001f // World units
#define k_physlib_maximum_linear_speed 100.0f // World units per second
#define k_physlib_maximum_angular_speed 50.0f // Radians per second
#define k_collision_damage_impulse_threshold 0.4f // Impulse per unit mass
#define k_conveyor_push_speed_fraction 0.6f
#define k_conveyor_push_minimum_speed_squared 0.0000010000001f
#define k_conveyor_push_impulse_fraction 0.2f

// Appends a joint to the component's constraint list with no linked impact.
// The type and definition index are read through their addresses to match the original's code.
// @retail 0x1d0150
void physlib_component_add_constraint(s_physlib_component *component, s_physlib_constraint_entities *constraint, short constraint_type, short definition_index)
{
	short const *constraint_type_reference = &constraint_type;
	short const *kept_definition_index = &definition_index;
	s_physlib_component_constraint entry;
	entry.constraint_type = *constraint_type_reference;
	entry.definition_index = *kept_definition_index;
	entry.impact_index = NONE;
	entry.constraint = constraint;
	s_physlib_component_constraint_array *array = &component->constraints;
	if (array->size == (array->capacity_and_flags & k_physlib_array_capacity_mask))
		physlib_array_double_capacity(array, sizeof(entry));
	s_physlib_component_constraint *destination = &array->data[array->size++];
	*destination = entry;
}

// Converts the main body pose to the pose of the object.
// The object header leads to the object, its definition and then its model tags.
// These lookups stay written out to match the original's code.
// physlib_object_get views the same object's physics fields. The definition index comes
// from s_object_common_datum and the inverse pose from the render model node.
void physlib_component_body_to_object(s_physlib_component *component, transform4x3f const *matrix,
	transform4x3f *result);

// Writes the object's world matrix. Uses the main body's matrix when available and the object's
// world matrix otherwise. Both pass through physlib_component_body_to_object.
// @retail 0x1d4360
void physlib_component_object_matrix_get(s_physlib_component *component, transform4x3f *result)
{
	transform4x3f matrix;
	short rigid_body_index = physlib_component_main_rigid_body_index_get(component);
	if (rigid_body_index != NONE)
	{
		component->rigid_body_matrix_get(rigid_body_index, &matrix);
	}
	else
	{
		object_compute_world_transform(component->object_index, &matrix);
	}
	physlib_component_body_to_object(component, &matrix, result);
}

// Converts a body matrix to the object's world matrix. For a single root body, adds the biped's
// lunge height offset if available. Otherwise, if the main body has a model node, applies that
// node's inverse default transform. With neither adjustment, copies the input matrix unchanged.
// @retail 0x1d43d0
void physlib_component_body_to_object(s_physlib_component *component, transform4x3f const *matrix,
	transform4x3f *result)
{
	// The indirect read of the output pointer matches the original's code.
	transform4x3f *const *result_reference = &result;
	result = *result_reference;
	if (TEST_FIELD_BIT(component->is_single_root_body))
	{
		*result = *matrix;
		long object_index = component->object_index;
		if ((1 << ((s_object_header_datum *)g_object_headers->data)[
			object_index & k_record_pool_index_mask].type) & k_object_biped_flag)
		{
			real lunge_offset;
			if (biped_get_lunge_height_offset(object_index, &lunge_offset))
				result->position.z += lunge_offset;
		}
	}
	else if (physlib_component_main_rigid_body_index_get(component) != NONE)
	{
		*result = *matrix;
		if (component->main_body_node_index != NONE)
		{
			s_object_common_datum *object =
				((s_object_header_datum *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
			s_object_definition *definition =
				(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
			s_model_tag_view *model =
				(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
			s_render_model_tag_view *render_model =
				(s_render_model_tag_view *)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
			matrix4x3_concatenate(result, &render_model->nodes[component->main_body_node_index].inverse, result);
		}
	}
	else
	{
		*result = *matrix;
	}
}

// This view of s_physlib_component_contact has the types that initialization stores:
// a signed contact ID and a char for the surface flags.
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

// Fills in a new contact of entity_a, a body of this component, with entity_b. It has no impact or impulse yet. The
// physics library supplies contact_id. key names the part of the level that was hit, and scenery leads to its object.
// With a key of NONE, object_index gives the other object. The position, normal and separation stay unset until
// physlib_component_update_contact.
// @retail 0x1cf400
void physlib_component_contact_initialize(s_component_contact_view *entry, short contact_id, long surface_index,
	long key,
	c_physlib_entity_view *entity_a, c_physlib_entity_view *entity_b, long object_index, char surface_flags,
	real friction, real restitution, short material_a, short material_b)
{
	entry->contact_id = contact_id;
	entry->shape_key = key;
	entry->impact_index = NONE;
	entry->surface_index = surface_index;
	entry->material_a = material_a;
	entry->material_b = material_b;
	entry->component_b = physlib_entity_property_get(entity_b, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	long owner_index;
	if (key != NONE)
	{
		long mapped_index = NONE;
		long key_index = key & k_level_key_index_mask;
		// The top three bits select the kind of key. Scenery keys map to objects through g_physlib_scenery_map.
		long shape_key_kind = (dword)key >> k_level_key_kind_shift;
		if (shape_key_kind == _level_key_kind_physics_scenery || shape_key_kind == _level_key_kind_collision_scenery)
			mapped_index = g_physlib_scenery_map[key_index];
		owner_index = mapped_index;
	}
	else
		owner_index = object_index;
	entry->object_index_b = owner_index;
	entry->impulse = 0.0f;
	entry->friction = friction;
	entry->restitution = restitution;
	entry->surface_flags = surface_flags;
	entry->rigid_body_index_a = (char)physlib_entity_property_get(entity_a, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
	entry->rigid_body_index_b = (char)physlib_entity_property_get(entity_b, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
}

// Returns true if the key selects a phantom setting and writes its value. The setting is the on/off
// state, speed ratio or activity. All three range from 0 to 1. positive tells whether the value
// exceeds zero. An unknown key returns false and leaves both outputs unchanged.
// @retail 0x1d3550
bool s_component_property_view::physlib_component_query_phantom_activity(long key, bool *positive, real *value) const
{
	bool found = true;
	real result;
	switch (key)
	{
	case _phantom_function_active:
		result = (flags & k_physlib_component_phantoms_active_flag) ? 1.0f : 0.0f;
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
// Contacts count only live entries. The other arrays count reserved space.
// Each separate list of model body indices counts as its length in bytes rounded up
// to the next multiple of four.
// @retail 0x1d3880
long physlib_component_memory_usage_get(s_physlib_component const *component, long *contact_bytes, long *body_bytes, long *constraint_bytes, long *phantom_bytes)
{
	*contact_bytes = component->contacts.size * sizeof(s_physlib_component_contact);
	*constraint_bytes = (component->constraints.capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_component_constraint);
	s_physlib_component_phantom_overlap_array *overlaps = component->phantom_overlaps;
	// A missing overlap array contributes zero bytes.
	long phantom_capacity = (long)overlaps;
	if (overlaps)
		phantom_capacity = overlaps->capacity_and_flags & k_physlib_array_capacity_mask;
	*phantom_bytes = phantom_capacity * sizeof(s_physlib_component_phantom_overlap);
	*body_bytes = (component->rigid_bodies.capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_component_rigid_body);
	for (long i = 0; i < component->rigid_bodies.size; i++)
	{
		long model_body_count = component->rigid_bodies.data[i].model_body_count;
		if (model_body_count > k_physlib_model_body_inline_count)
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
// Setters pass s_physlib_property_word by value to match the original's code.
inline bool physlib_entity_property_exists(c_physlib_entity_view const *entity, dword key)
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
void physlib_components_initialize(void)
{
	g_physlib_components = data_new_inlined("havok components", k_physlib_component_maximum_count, sizeof(s_physlib_component), k_physlib_component_alignment_bits, g_memory_virtual_allocator);
}

// Returns the component index stored on the entity, or zero if the property is absent.
// @retail 0x1cf280
long physlib_entity_component_index_get(c_physlib_entity_view const *entity)
{
	return physlib_entity_property_get(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
}

// Stores the component index on the body. The property list accepts only new keys, so an old value goes first.
// @retail 0x1cf2b0
void physlib_entity_component_index_set(c_physlib_entity_view *entity, long component_index)
{
	if (physlib_entity_property_exists(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX))
	{
		entity->entity_property_erase(PHYSLIB_PROPERTY_COMPONENT_INDEX);
	}
	entity->entity_property_put(PHYSLIB_PROPERTY_COMPONENT_INDEX, *(s_physlib_property_word const *)&component_index);
}

// Returns the body's index in its component, or zero if the property is absent.
// @retail 0x1cf300
long physlib_entity_rigid_body_index_get(c_physlib_entity_view const *entity)
{
	return physlib_entity_property_get(entity, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
}

// Stores on the body its index within the component.
// @retail 0x1cf330
void physlib_entity_rigid_body_index_set(c_physlib_entity_view *entity, s_physlib_property_word rigid_body_index)
{
	if (physlib_entity_property_exists(entity, PHYSLIB_PROPERTY_RIGID_BODY_INDEX))
	{
		entity->entity_property_erase(PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
	}
	entity->entity_property_put(PHYSLIB_PROPERTY_RIGID_BODY_INDEX, rigid_body_index);
}

// Returns the address of the velocity supplied by a moving surface, or zero if there is none.
// @retail 0x1cf380
long __cdecl physlib_entity_surface_velocity_pointer_get(c_physlib_entity_view const *entity)
{
	return physlib_entity_property_get(entity, PHYSLIB_PROPERTY_SURFACE_VELOCITY_POINTER);
}

// Stores on the body the address of the velocity that a moving surface gives it. The solver reads
// body A's property when it builds a contact with a surface velocity bias.
// Zero keeps the property and tells the solver that there is none.
// @retail 0x1cf3b0
void physlib_entity_surface_velocity_pointer_set(c_physlib_entity_view *entity, long surface_velocity_pointer)
{
	if (physlib_entity_property_exists(entity, PHYSLIB_PROPERTY_SURFACE_VELOCITY_POINTER))
	{
		entity->entity_property_erase(PHYSLIB_PROPERTY_SURFACE_VELOCITY_POINTER);
	}
	entity->entity_property_put(PHYSLIB_PROPERTY_SURFACE_VELOCITY_POINTER, *(s_physlib_property_word const *)&surface_velocity_pointer);
}

// Sets up an empty component. Its last impact predates tick zero by 0.35 seconds,
// rounded to ticks, so it does not count as recent.
// @retail 0x1cf950
void s_physlib_component::initialize(long object_index)
{
	s_physlib_component *component = this;

	component->flags = 0;
	component->object_index = object_index;
	component->unused_index = NONE;
	component->last_impact_time =
		-real_to_long(g_game_time_globals->ticks_per_second * k_physlib_recent_impact_seconds);
	component->main_rigid_body_index = NONE;
	component->main_body_node_index = NONE;
	component->impact_list_index = NONE;
	component->recent_impact_speed = 0.0f;
	component->phantom_activity = 0;
	component->phantom_speed_ratio = 0;
	component->maximum_body_level = 0;
	s_physlib_component_rigid_body_array *bodies = &component->rigid_bodies;
	bodies->data = NULL;
	bodies->size = 0;
	bodies->capacity_and_flags = k_physlib_array_unowned_flag;
	s_physlib_component_constraint_array *constraints = &component->constraints;
	constraints->data = NULL;
	constraints->size = 0;
	constraints->capacity_and_flags = k_physlib_array_unowned_flag;
	s_physlib_component_contact_array *contacts = &component->contacts;
	contacts->data = NULL;
	contacts->size = 0;
	contacts->capacity_and_flags = k_physlib_array_unowned_flag;
	component->phantom_overlaps = NULL;
	component->query_shape_volume = NULL;
	component->query_bounds_volume_address = 0;
}

// Lets the last impact count as recent for the rest of this tick only. Damage calls this once the impact
// has done its harm, after checking that the impact is recent. The assigned time ends the 0.35-second
// window, rounded to ticks, with this tick.
// @retail 0x1cfe30
void physlib_component_expire_last_impact(s_physlib_component *component)
{
	long game_time = g_game_time_globals->game_time;
	long recent_window_ticks = real_to_long(g_game_time_globals->ticks_per_second * k_physlib_recent_impact_seconds);
	component->last_impact_time = game_time - recent_window_ticks + 1;
}

// Creates an empty physics component for the object and returns its index.
// The pool must have a free slot.
// The caller stores the index in the object's physlib_component_index before physlib_component_build_for_object,
// because each new body gets its component index from the object.
// The object counts toward g_physlib_object_count even before it has bodies.
// @retail 0x1cf0b0
long physlib_component_new(long object_index)
{
	s_record_pool *components = g_physlib_components;
	long component_index = record_pool_allocate(components);
	s_physlib_component *component =
		&((s_physlib_component *)components->data)[component_index & k_record_pool_index_mask];
	if (component)
	{
		component->initialize(object_index);
	}
	s_physlib_object *physlib_object = physlib_object_get(object_index);
	if (!TEST_FIELD_BIT(physlib_object->is_counted_in_physlib_object_count))
	{
		physlib_object->is_counted_in_physlib_object_count = 1;
		(*g_physlib_object_count)++;
	}
	return component_index;
}

// These two views name the bits that physlib_component_write_contact_coefficients tests:
// one in the flags of s_vehicle_tag_definition and one in s_unit_record::state_flags.
struct s_physlib_vehicle_definition
{
	byte before_flags[0x1ec];
	dword unknown1ec_0 : 19;
	dword disables_friction_when_driven : 1;
	dword unknown1ec_20 : 12;
};

struct s_physlib_vehicle
{
	byte before_state_flags[0x134];
	dword unknown134_0 : 1;
	dword is_directly_controlled : 1;
	dword unknown134_2 : 30;
};

// The start of s_physlib_contact_property, the solver's record for one contact point.
struct s_physlib_contact_property_view
{
	real impulse;
	real bias; // Zero until acceptance, then 1.3 times the bounce distance over one solver substep
	real friction;
	long restitution_bits; // The solver reads these bits as a float
};

// Writes a contact's friction and restitution where the solver reads them. A vehicle whose definition
// disables friction when driven gives this contact zero friction while it has a driver or is directly
// controlled. Only the component whose body the physics library lists first writes here, so this
// override does not apply to a vehicle listed second.
// @retail 0x1cf8b0
void physlib_component_write_contact_coefficients(s_physlib_contact_property_view *properties, long component_index, s_physlib_component_contact const *contact)
{
	s_physlib_component *component =
		&((s_physlib_component *)g_physlib_components->data)[component_index & k_record_pool_index_mask];
	s_object_header_datum *header =
		&((s_object_header_datum *)g_object_headers->data)[component->object_index & k_record_pool_index_mask];
	real friction;

	if (((1 << header->type) & k_object_vehicle_flag) &&
		TEST_FIELD_BIT(((s_physlib_vehicle_definition *)g_tag_instances[
			header->object->definition_index & k_tag_index_mask].bytes)->disables_friction_when_driven) &&
		(((s_vehicle_record *)header->object)->driver_index != NONE ||
			TEST_FIELD_BIT(((s_physlib_vehicle *)header->object)->is_directly_controlled)))
	{
		friction = 0.0f;
	}
	else
	{
		friction = contact->friction;
	}
	properties->friction = friction;
	properties->restitution_bits = contact->restitution_bits;
}

// Takes the component out of the world and releases its bodies and phantom overlaps.
// @retail 0x1cf9f0
s_physlib_component::~s_physlib_component()
{
	if (flags & k_physlib_component_in_world_flag)
	{
		physlib_component_remove_from_world(this);
	}
	physlib_component_release_bodies(this);
	if (phantom_overlaps)
	{
		delete phantom_overlaps;
		phantom_overlaps = NULL;
	}
}

// Destroys every allocated physics component and marks the pool invalid.
// @retail 0x1cec80
void physlib_components_dispose(void)
{
	s_record_pool_iterator iterator;

	iterator.data = g_physlib_components;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		physlib_component_get(iterator.datum_index)->~s_physlib_component();
	}
	g_physlib_components->valid = false;
}

// Frees the component and removes its object from g_physlib_object_count if counted.
// The caller then clears the object's physlib_component_index.
// @retail 0x1cf220
void physlib_component_delete(long component_index)
{
	s_physlib_component *component = physlib_component_get(component_index);
	long object_index = component->object_index;
	s_physlib_object *object;

	component->~s_physlib_component();
	record_pool_release(g_physlib_components, component_index);
	object = physlib_object_get(object_index);
	if (TEST_FIELD_BIT(object->is_counted_in_physlib_object_count))
	{
		object->is_counted_in_physlib_object_count = 0;
		(*g_physlib_object_count)--;
	}
}

// Moves the query volume around the vehicle's friction points, if present, ignoring scale.
// Friction points are the vehicle's contacts with the ground, such as its wheels.
// The volume must be in the world. Its bounds and overlaps update with the move.
// @retail 0x1cfac0
void physlib_component_query_shape_transform_set(s_physlib_component *component, transform4x3f const *matrix)
{
	c_physlib_placed_query_volume *query_shape_volume = component->query_shape_volume;

	if (query_shape_volume)
	{
		s_physlib_pose transform;
		s_physlib_vector4 translation;

		transform.m_rotation.m_col0.set(matrix->forward.i, matrix->forward.j, matrix->forward.k);
		transform.m_rotation.m_col1.set(matrix->left.i, matrix->left.j, matrix->left.k);
		transform.m_rotation.m_col2.set(matrix->up.i, matrix->up.j, matrix->up.k);
		translation.set(matrix->position.x, matrix->position.y, matrix->position.z);
		transform.m_translation = translation;
		query_shape_volume->query_shape_set_transform(transform);
	}
}

// This view of s_object_header_datum names the bit for the active set.
struct s_physlib_component_owner_header
{
	short identifier;
	byte is_in_active_set : 1;
	byte flags1 : 7;
	byte type;
	short cluster_index;
	short size;
	s_object_common_datum *object;
};

void physlib_component_build_crate_bodies(s_physlib_component *component);
void physlib_component_build_vehicle_bodies(s_physlib_component *component);
void physlib_component_build_creature_body(s_physlib_component *component);

// Builds the bodies of a biped, creature, crate, machine or vehicle. No other object type may come here.
// A machine such as a door moves by its animation, so it asks for keyframed bodies without swept
// collision, the test of the space that a body crosses during a step.
// Offers the object's velocities to the new bodies, which take them only if one is awake. A body
// outside the world counts as asleep, and physlib_component_add_to_world copies the velocities again.
// Also turns on contact tracking and records whether the object was active. An object that becomes
// active or inactive later gets its bodies rebuilt.
// @retail 0x1cf120
void physlib_component_build_for_object(long component_index)
{
	s_physlib_component *component = physlib_component_get(component_index);
	s_physlib_component_owner_header *header =
		&((s_physlib_component_owner_header *)g_object_headers->data)[component->object_index & k_record_pool_index_mask];
	s_object_common_datum *object = header->object;
	bool was_in_active_set = TEST_FIELD_BIT(header->is_in_active_set);

	long object_type = object->signed_object_type;
	switch (object_type)
	{
	case _object_kind_crate:
		physlib_component_build_crate_bodies(component);
		break;
	case _object_kind_biped:
		physlib_component_build_biped_bodies(component);
		break;
	case _object_kind_creature:
		physlib_component_build_creature_body(component);
		break;
	case _object_kind_machine:
		component->flags |= k_physlib_component_machine_flag;
		component->maximum_body_level = physlib_component_build_from_model(component,
			/* all_fixed */ false, /* all_keyframed */ true, /* uses_sweep */ false);
		break;
	case _object_kind_vehicle:
		physlib_component_build_vehicle_bodies(component);
		break;
	default:
		__assume(0);
	}
	physlib_object_set_velocity(component->object_index, &object->linear_velocity, &object->angular_velocity, false);
	component->flags |= k_physlib_component_tracks_contacts_flag;
	if (was_in_active_set)
	{
		component->flags |= k_physlib_component_was_active_at_build_flag;
	}
	else
	{
		component->flags &= ~k_physlib_component_was_active_at_build_flag;
	}
}

// Sets the three components of a game vector.
static inline void make_vector3f(vector3f *vector, real i, real j, real k)
{
	vector->i = i;
	vector->j = j;
	vector->k = k;
}

// Copies the first three coordinates of a physics library vector into a game vector. Points and
// vectors share these coordinates. The conversions leave out the fourth.
static inline void vector3d_from_physlib(vector3f *vector, s_physlib_vector4 const *physlib_vector)
{
	make_vector3f(vector, (*physlib_vector)(0), (*physlib_vector)(1), (*physlib_vector)(2));
}

// Copies the game vector and clears the fourth component.
static inline void physlib_from_vector3d(s_physlib_vector4 *physlib_vector, vector3f const *vector)
{
	physlib_vector->set(vector->i, vector->j, vector->k);
}

// Requests activation for a sleeping island, a group of bodies that wake together.
// Even on the fixed island, activation tries to cancel the body's sleep requests.
static inline void physlib_rigid_body_activate(c_physlib_rigid_body_view *rigid_body)
{
	if (!rigid_body->body_is_simulating().m_bool && rigid_body->m_simulation_island)
	{
		rigid_body->activate();
	}
}

// Writes the body's world matrix with a scale of 1. Applies the component's own transform when
// transformed is set.
// @retail 0x1d08e0
void s_physlib_component::rigid_body_matrix_get(long rigid_body_index, transform4x3f *matrix)
{
	s_physlib_pose transform;

	transform.set(physlib_component_rigid_body_get(rigid_body_index, this)->m_motion->m_transform);

	if (TEST_FIELD_BIT(transformed))
	{
		transform.transform_compose_in_place(this->transform);
	}
	matrix->scale = 1.0f;
	vector3d_from_physlib(&matrix->forward, &transform.m_rotation.m_col0);
	vector3d_from_physlib(&matrix->left, &transform.m_rotation.m_col1);
	vector3d_from_physlib(&matrix->up, &transform.m_rotation.m_col2);
	vector3d_from_physlib((vector3f *)&matrix->position, &transform.m_translation);
}

// Reads a rigid body's world position, applying the component transform when transformed is set.
// @retail 0x1d0870
void physlib_component_rigid_body_position_get(long rigid_body_index, s_physlib_component *component, point3f *position)
{
	if (TEST_FIELD_BIT(component->transformed))
	{
		transform4x3f matrix;

		component->rigid_body_matrix_get(rigid_body_index, &matrix);
		*position = matrix.position;
	}
	else
	{
		vector3d_from_physlib((vector3f *)position, &physlib_component_rigid_body_get(rigid_body_index, component)->m_motion->m_transform.m_translation);
	}
}

/* Read a body's linear or angular velocity, giving the zero vector for a fixed body.
   These are the inline forms of the two velocity functions below. */
static inline void rigid_body_linear_velocity_get(s_physlib_component *component, long rigid_body_index, vector3f *velocity)
{
	c_physlib_rigid_body_view *rigid_body = physlib_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		vector3d_from_physlib(velocity, &rigid_body->m_motion->m_linear_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

static inline void rigid_body_angular_velocity_get(s_physlib_component *component, long rigid_body_index, vector3f *velocity)
{
	c_physlib_rigid_body_view *rigid_body = physlib_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		vector3d_from_physlib(velocity, &rigid_body->m_motion->m_angular_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// Writes both velocities, or two zero vectors for a fixed body.
static __forceinline void rigid_body_velocities_get(c_physlib_rigid_body_view *rigid_body, vector3f *linear_velocity, vector3f *angular_velocity)
{
	if (!rigid_body->m_fixed)
		vector3d_from_physlib(linear_velocity, &rigid_body->m_motion->m_linear_velocity);
	else
		*linear_velocity = *g_real_math_zero_vector3d;
	if (!rigid_body->m_fixed)
		vector3d_from_physlib(angular_velocity, &rigid_body->m_motion->m_angular_velocity);
	else
		*angular_velocity = *g_real_math_zero_vector3d;
}

// Reads a rigid body's linear velocity, or zero for a fixed body.
// @retail 0x1d09d0
void physlib_component_rigid_body_linear_velocity_get(s_physlib_component *component, long rigid_body_index, vector3f *velocity)
{
	/* The body is read through a pointer to the array at each use to match the original's code. */
	s_physlib_component_rigid_body_array const *rigid_bodies = &component->rigid_bodies;

	if (!rigid_bodies->data[rigid_body_index].rigid_body->m_fixed)
	{
		vector3d_from_physlib(velocity, &rigid_bodies->data[rigid_body_index].rigid_body->m_motion->m_linear_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// Reads a rigid body's angular velocity, or zero for a fixed body.
// @retail 0x1d0ad0
void physlib_component_rigid_body_angular_velocity_get(s_physlib_component *component, long rigid_body_index, vector3f *velocity)
{
	/* The body is read through a pointer to the array at each use to match the original's code. */
	s_physlib_component_rigid_body_array const *rigid_bodies = &component->rigid_bodies;

	if (!rigid_bodies->data[rigid_body_index].rigid_body->m_fixed)
	{
		vector3d_from_physlib(velocity, &rigid_bodies->data[rigid_body_index].rigid_body->m_motion->m_angular_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// Writes the body's velocity at the supplied world point, or zero for a fixed body.
// @retail 0x1d0a20
void physlib_component_rigid_body_point_velocity_get(vector3f *velocity, long rigid_body_index, s_physlib_component *component, point3f const *point)
{
	// The separate load through the parameter's address matches the original's code.
	s_physlib_component *const *component_reference = &component;
	s_physlib_component *loaded_component = *component_reference;
	if (!physlib_component_rigid_body_get(rigid_body_index, loaded_component)->m_fixed)
	{
		s_physlib_vector4 physlib_point;
		s_physlib_vector4 physlib_velocity;

		physlib_from_vector3d(&physlib_point, (vector3f const *)point);
		physlib_component_rigid_body_get(rigid_body_index, loaded_component)->m_motion->getPointVelocity(physlib_point, physlib_velocity);
		vector3d_from_physlib(velocity, &physlib_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// Gets the inertia tensor in the body's own axes. The vehicle code rotates it into world axes.
// @retail 0x1d0b20
void s_physlib_component::rigid_body_inertia_get(long rigid_body_index, matrix3x3 *inertia)
{
	s_physlib_rotation physlib_inertia;

	physlib_component_rigid_body_get(rigid_body_index, this)->m_motion->getInertiaLocal(physlib_inertia);
	vector3d_from_physlib(&inertia->forward, &physlib_inertia.m_col0);
	vector3d_from_physlib(&inertia->left, &physlib_inertia.m_col1);
	vector3d_from_physlib(&inertia->up, &physlib_inertia.m_col2);
}

// Returns the body's mass with a minimum of 1. A body with zero inverse mass also gives 1.
// @retail 0x1d0bb0
real s_physlib_component::rigid_body_mass_get(long rigid_body_index)
{
	return MAX(1.0f, physlib_component_rigid_body_get(rigid_body_index, this)->m_motion->getMass());
}

// Returns true when the body follows a prescribed motion.
// @retail 0x1d0c00
inline bool s_physlib_component::rigid_body_keyframed(long rigid_body_index)
{
	return physlib_component_rigid_body_get(rigid_body_index, this)->m_motion->kind_code() == _physlib_motion_kind_keyframed;
}

// Sets a nonfixed body's linear velocity in world units per second. In the world this first wakes the body
// if its island is asleep.
// @retail 0x1d0dd0
void physlib_component_rigid_body_linear_velocity_set(long rigid_body_index, s_physlib_component *component, vector3f const *velocity)
{
	c_physlib_rigid_body_view *rigid_body = physlib_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		s_physlib_vector4 physlib_velocity;

		physlib_from_vector3d(&physlib_velocity, velocity);
		physlib_rigid_body_activate(rigid_body);
		rigid_body->m_motion->setLinearVelocity(physlib_velocity);
	}
}

// Sets a body's angular velocity in radians per second, unless the body is fixed or the component locks
// rotation. In the world this first wakes the body if its island is asleep.
// The body is read through pointers and references to match the original's code.
// @retail 0x1d0e50
void physlib_component_rigid_body_angular_velocity_set(long rigid_body_index, s_physlib_component *component, vector3f const *velocity)
{
	s_physlib_component *const *component_reference = &component;
	component = *component_reference;
	if (!TEST_FIELD_BIT(component->is_rotation_locked))
	{
		c_physlib_rigid_body_view *const *rigid_body_slot = &component->rigid_bodies.data[rigid_body_index].rigid_body;
		c_physlib_rigid_body_view *const *const &kept_slot = rigid_body_slot;
		bool fixed = (*kept_slot)->m_fixed;
		bool const &kept_fixed = fixed;
		if (!kept_fixed)
		{
			s_physlib_vector4 physlib_velocity;
			c_physlib_rigid_body_view *rigid_body;

			physlib_from_vector3d(&physlib_velocity, velocity);
			rigid_body = *kept_slot;
			physlib_rigid_body_activate(rigid_body);
			rigid_body->m_motion->setAngularVelocity(physlib_velocity);
		}
	}
}

/* Adds spin times mass to the torque that turns a dynamic body in the next step, waking the body first
   if its island is asleep. Fixed and keyframed motions ignore the torque. Unlike rigid_body_mass_get,
   this gives a body of zero inverse mass a mass of zero.
   A member function to match the original's code. */
// @retail 0x1d10b0
void s_physlib_component::rigid_body_torque_add(long rigid_body_index, vector3f const *spin)
{
	c_physlib_rigid_body_view *rigid_body = physlib_component_rigid_body_get(rigid_body_index, this);
	s_physlib_vector4 torque;
	real mass;

	physlib_from_vector3d(&torque, spin);
	mass = rigid_body->m_motion->getMass();
	__m128 mass4 = _mm_set_ss(mass);
	torque.m_quad = _mm_mul_ps(_mm_shuffle_ps(mass4, mass4, k_physlib_splat_x), torque.m_quad);
	physlib_rigid_body_activate(rigid_body);
	rigid_body->m_motion->add_torque(torque);
}

// Returns true if any rigid body in the component is awake and simulating.
// @retail 0x1d1c10
bool physlib_component_any_rigid_body_active(s_physlib_component *component)
{
	bool result = false;
	long rigid_body_index;

	for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
	{
		if (physlib_component_rigid_body_get(rigid_body_index, component)->body_is_simulating().m_bool)
		{
			result = true;
			break;
		}
	}
	return result;
}

// Wakes the bodies of a component that is in the world, except those on the fixed island.
// @retail 0x1d1c60
void physlib_component_rigid_bodies_activate(s_physlib_component *component)
{
	if (TEST_FIELD_BIT(component->is_in_world))
	{
		long rigid_body_index;

		for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
		{
			physlib_component_rigid_body_get(rigid_body_index, component)->activate();
		}
	}
}

// Returns true if the component has a main body that is neither keyframed nor fixed.
// @retail 0x1d1ca0
bool physlib_component_main_rigid_body_movable(s_physlib_component *component)
{
	long rigid_body_index = physlib_component_main_rigid_body_index_get(component);
	bool result = false;

	if (rigid_body_index != NONE)
	{
		result = physlib_component_rigid_body_get(rigid_body_index, component)->m_motion->kind_code() != _physlib_motion_kind_keyframed &&
			!physlib_component_rigid_body_get(rigid_body_index, component)->m_fixed;
	}
	return result;
}

/* Sets the body's pose unless it is fixed in a world. A sleeping body gets a request to wake either way. */
// @retail 0x1d8e80
void c_physlib_rigid_body_view::motion_transform_set(s_physlib_pose const &transform)
{
	physlib_rigid_body_activate(this);
	if (!m_fixed || !m_world)
	{
		m_motion->pose_write(transform);
	}
}

/* Moves a body to a world pose. A component with its own transform has its inverse applied first.
   Moving a fixed body in the world requires removing and reinserting the component.
   If a locked world defers removal, the fixed body stays in place.
   Removal clears phantom overlaps. It also clears contacts and impacts if the component tracks contacts.
   The callers use the member form in include/physics/physlib_components.h to match the original's code. */
// @retail 0x1d0cf0
void physlib_component_rigid_body_transform_set(long rigid_body_index, s_physlib_component *component, s_physlib_pose const *transform)
{
	s_physlib_pose local;

	local.set(*transform);
	if (TEST_FIELD_BIT(component->transformed))
	{
		s_physlib_pose inverse;

		inverse.transform_set_to_inverse(component->transform);
		local.transform_compose_in_place(inverse);
	}
	c_physlib_rigid_body_view *body = component->rigid_bodies[rigid_body_index].rigid_body;
	if (body->m_fixed && TEST_FIELD_BIT(component->is_in_world))
	{
		physlib_component_remove_from_world(component);
		physlib_component_rigid_body_get(rigid_body_index, component)->motion_transform_set(local);
		physlib_component_add_to_world(component);
	}
	else
	{
		body->motion_transform_set(local);
	}
}

/* Converts a game matrix to a physics transform, dropping the scale. */
PRIVATE inline void component_matrix_frame(transform4x3f const *matrix, s_physlib_pose *frame)
{
	physlib_from_vector3d(&frame->m_rotation.m_col0, &matrix->forward);
	physlib_from_vector3d(&frame->m_rotation.m_col1, &matrix->left);
	physlib_from_vector3d(&frame->m_rotation.m_col2, &matrix->up);
	s_physlib_vector4 position;
	physlib_from_vector3d(&position, (vector3f const *)&matrix->position);
	frame->m_translation = position;
}

// Moves a body to the pose of a world matrix, ignoring its scale. A fixed body in the world moves only
// by leaving and reentering it, as physlib_component_rigid_body_transform_set describes.
// @retail 0x1d0c20
void physlib_component_rigid_body_matrix_set(long rigid_body_index, s_physlib_component *component, transform4x3f const *matrix)
{
	s_physlib_pose transform;
	/* The component is read through its address to match the original's code. */
	s_physlib_component *const *component_reference = &component;

	component_matrix_frame(matrix, &transform);
	(*component_reference)->rigid_body_transform_set(rigid_body_index, &transform);
}

/* Adds change to a nonfixed body's linear velocity. A fixed body stays still.
   A member function to match the original's code. */
// @retail 0x1d1010
void s_physlib_component::rigid_body_linear_velocity_change(long rigid_body_index, vector3f const *change)
{
	vector3f velocity;

	rigid_body_linear_velocity_get(this, rigid_body_index, &velocity);
	velocity.i += change->i;
	velocity.j += change->j;
	velocity.k += change->k;
	physlib_component_rigid_body_linear_velocity_set(rigid_body_index, this, &velocity);
}

// Pushes a body at a world point with an impulse of velocity times its mass, which can also turn it.
// With the component's rotation locked, adds velocity to the linear velocity instead, wherever the point is.
// Mass has no minimum here, so a body of zero inverse mass gets no impulse.
// @retail 0x1d1160
void physlib_component_rigid_body_point_impulse_apply(long rigid_body_index, s_physlib_component *component, point3f const *point, vector3f const *velocity)
{
	if (TEST_FIELD_BIT(component->is_rotation_locked))
	{
		component->rigid_body_linear_velocity_change(rigid_body_index, velocity);
	}
	else
	{
		c_physlib_rigid_body_view *rigid_body = physlib_component_rigid_body_get(rigid_body_index, component);
		s_physlib_vector4 physlib_point;
		s_physlib_vector4 impulse;
		real mass;
		__m128 mass4;

		physlib_from_vector3d(&physlib_point, (vector3f const *)point);
		/* The reference is there to match the original's code. */
		vector3f const &change = *velocity;
		physlib_from_vector3d(&impulse, &change);
		mass = rigid_body->m_motion->getMass();
		mass4 = _mm_set_ss(mass);
		impulse.m_quad = _mm_mul_ps(_mm_shuffle_ps(mass4, mass4, k_physlib_splat_x), impulse.m_quad);
		rigid_body->m_motion->applyPointImpulse(impulse, physlib_point);
	}
}

// Saves each body's world matrix and velocities so that physlib_component_body_states_set can restore them
// after a rebuild. The first model body index of a body selects its slot. A body with an index outside
// 0 through 63 is left out, as is a character's single body with its index of -1.
// Fixed bodies save zero velocities.
// @retail 0x1d1a20
void physlib_component_body_states_get(s_physlib_component *component, s_physlib_body_states *states)
{
	long rigid_body_index;

	memset(states->valid, 0, sizeof(states->valid));
	for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
	{
		if (component->rigid_bodies.data[rigid_body_index].model_body_count > 0)
		{
			long model_body_index = component->rigid_bodies.data[rigid_body_index].model_body_indices[0];

			if (model_body_index >= 0 && model_body_index < k_maximum_saved_bodies)
			{
				states->valid[model_body_index >> k_bit_vector_dword_shift] |= 1 << (model_body_index & k_bit_vector_dword_mask);
				component->rigid_body_matrix_get(rigid_body_index, &states->matrices[model_body_index]);
				rigid_body_linear_velocity_get(component, rigid_body_index, &states->linear_velocities[model_body_index]);
				rigid_body_angular_velocity_get(component, rigid_body_index, &states->angular_velocities[model_body_index]);
			}
		}
	}
}

// Gives the bodies the poses and velocities saved by physlib_component_body_states_get. A body takes the
// state of its first model body index only if that index has a valid saved state, even after a rebuild.
// Fixed bodies take no velocities. Restoring one in the world removes the component and reinserts it.
// If the world defers removal, the body stays in place but the reinsertion still runs.
// Reinsertion copies the object's velocities to nonfixed bodies, even those already restored.
// A rotation lock prevents angular velocity changes.
// @retail 0x1d1b60
void physlib_component_body_states_set(s_physlib_component *component, s_physlib_body_states const *states)
{
	long rigid_body_index;
	s_physlib_component_rigid_body *bodies;

	for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
	{
		bodies = component->rigid_bodies.data;
		/* The array is read again after this test to match the original's code. */
		if (bodies[rigid_body_index].model_body_count > 0)
		{
			long model_body_index = component->rigid_bodies.data[rigid_body_index].model_body_indices[0];

			if (model_body_index >= 0 && model_body_index < k_maximum_saved_bodies &&
				(states->valid[model_body_index >> k_bit_vector_dword_shift] & (1 << (model_body_index & k_bit_vector_dword_mask))))
			{
				physlib_component_rigid_body_matrix_set(rigid_body_index, component,
					&states->matrices[model_body_index]);
				physlib_component_rigid_body_linear_velocity_set(rigid_body_index, component, &states->linear_velocities[model_body_index]);
				physlib_component_rigid_body_angular_velocity_set(rigid_body_index, component, &states->angular_velocities[model_body_index]);
			}
		}
	}
}

// Copies a body's world position and velocities into the component's own record of it.
// @retail 0x1cefb0
void physlib_component_rigid_body_state_update(long rigid_body_index, s_physlib_component *component)
{
	s_physlib_component_rigid_body *rigid_body = &component->rigid_bodies.data[rigid_body_index];
	point3f position;
	vector3f linear_velocity;
	vector3f angular_velocity;

	physlib_component_rigid_body_position_get(rigid_body_index, component, &position);
	rigid_body_velocities_get(physlib_component_rigid_body_get(rigid_body_index, component), &linear_velocity, &angular_velocity);
	rigid_body->position = position;
	rigid_body->linear_velocity = linear_velocity;
	rigid_body->angular_velocity = angular_velocity;
}

/* Makes the bodies fit the state of the phantoms. Some model bodies name another body that replaces them
   while phantoms are off. If phantoms are off and such a body is available but unused, or phantoms are
   on and one is still in use, the component is rebuilt. Components without a phantom or a replacement
   in use are skipped. */
// @retail 0x1d2460
void physlib_component_refresh_phantom_bodies(s_physlib_component *component)
{
	dword flags = component->flags;

	if (flags & k_physlib_component_phantom_or_replacement_mask)
	{
		if (!(flags & k_physlib_component_phantoms_active_flag))
		{
			if ((flags & k_physlib_component_replacement_available_flag) &&
				!(flags & k_physlib_component_replacement_active_flag))
			{
				physlib_object_rebuild_component(component->object_index, 0);
			}
		}
		else if (flags & k_physlib_component_replacement_active_flag)
		{
			physlib_object_rebuild_component(component->object_index, k_physlib_component_phantoms_active_flag);
		}
	}
}

// The two sides of a contact, as they stand in s_physlib_constraint_contact_event.
// The contact speed limiter (physlib_contact_speed_limiter.cpp) slows a body whose swept shape hits something hard
// enough to count as an impact. It passes that event here through physlib_contact_try_record_impact.
struct s_component_contact_pair
{
	byte contact_id_and_manager[8];
	s_physlib_contact_body_link *bodies[2];
};

// Records an impact on the component: impact_speed times the geometric mean of the two restitutions.
// The speed limiter supplies the excess over its target before slowing the body.
// While the last impact is less than 0.35 seconds old, rounded to ticks, only a higher speed replaces
// the stored one. physlib_component_expire_last_impact can end that time early.
// The current tick is recorded either way.
// @retail 0x1cfd10
void physlib_component_record_impact_speed(s_component_contact_pair const *contact, s_physlib_component *component, real impact_speed)
{
	real restitution[2];
	short material;
	real friction;
	for (long i = 0; i < 2; ++i)
	{
		s_physlib_contact_body_link *body = i == 0 ? contact->bodies[0] : contact->bodies[1];
		s_physlib_contact_body_link *root = body;
		while (root->parent)
			root = root->parent;
		c_physlib_entity_view *entity = root->collidable_kind == _physlib_collidable_kind_rigid_body ?
			root->entity : NULL;
		physlib_get_contact_material(body->material_shape, entity, &friction, &restitution[i], &material);
	}
	impact_speed *= (real)sqrt(restitution[1] * restitution[0]);
	s_game_time_globals *time = g_game_time_globals;
	if (!(impact_speed > component->recent_impact_speed))
	{
		long current_time = time->game_time;
		long recent_window_ticks = real_to_long(time->ticks_per_second * k_physlib_recent_impact_seconds);
		if (current_time - component->last_impact_time < recent_window_ticks)
			goto done;
	}
	component->recent_impact_speed = impact_speed;
done:
	component->last_impact_time = time->game_time;
}

// A crate keeps its flags after the data that every object has.
struct s_component_crate : s_object_common_datum
{
	dword crate_flags;
};
CHECK_OFFSET(s_component_crate, crate_flags, 0x12c);

// Returns true if the phantom material's rule accepts the other component's object.
// Each body in the physics model has a level, a number that also helps choose the collision layer of a crate and
// the priority of a path obstacle. The rule accepts a range of levels. It tests the highest level among the
// model bodies the other object uses. A level of zero skips the range test.
// Rule flags can exclude player-controlled units, all other objects, bipeds whose body vitality
// is used up, or specific object types.
// @retail 0x1d1d00
bool physlib_phantom_can_accept_object(long other_component_index, long material_index, long component_index)
{
	bool result = false;
	if (other_component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(component_index);
		s_object_common_datum *object =
			((s_object_header_datum *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
		s_object_definition *definition =
			(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		s_model_tag_view *model =
			(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		s_physics_model_tag *physics =
			(s_physics_model_tag *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
		s_physlib_phantom_force_definition *rule = &physics->phantom_forces[physics->materials[material_index].phantom_force_index];
		s_physlib_component *other = physlib_component_get(other_component_index);
		s_object_header_datum *header =
			&((s_object_header_datum *)g_object_headers->data)[other->object_index & k_record_pool_index_mask];
		s_object_common_datum *other_object = header->object;
		long body_level = other->maximum_body_level;
		long object_type = header->type;
		long type_mask = 1 << object_type;
		// For a unit, a second lookup reads controlling_player from its s_unit_record.
		// This form stands to match the original's code.
		bool is_player_controlled = (type_mask & k_object_unit_mask) && ((s_unit_record *)physlib_object_get(other->object_index))->controlling_player != NONE;
		bool is_depleted_biped = (type_mask & k_object_biped_flag) && TEST_FIELD_BIT(other_object->body_depleted);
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

// The list of model body indices at the end of s_physlib_component_rigid_body, with the operations that fill it.
struct s_component_small_bytes
{
	byte *data;
	long size;
	dword capacity_and_flags;
	byte embedded[k_physlib_model_body_inline_count];

	s_component_small_bytes()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_physlib_small_bytes_initial_capacity_and_flags;
	}
	void resize(long count)
	{
		long capacity = capacity_and_flags & k_physlib_array_capacity_mask;
		if (capacity < count)
		{
			capacity *= 2;
			physlib_array_set_capacity(this, count >= capacity ? count : capacity, sizeof(byte));
		}
		size = count;
	}
};

// The constructor builds an s_physlib_component_rigid_body in the component's array.
// A list of up to four model body indices fits inside the record.
// A longer list goes entirely into a separate allocation.
class c_component_body_state
{
public:
	c_component_body_state(c_physlib_entity_view *body, byte const *model_body_indices, long model_body_count,
		bool records_impacts);
	point3f position;
	vector3f velocity;
	vector3f angular_velocity;
	s_physlib_vector4 conveyor_motion;
	c_physlib_entity_view *body;
	byte surface_velocity_mode;
	byte flags;
	s_component_small_bytes model_bodies;
};

// Starts the component's record of a body: at the origin, with zero velocities and no moving surface.
// Copies the indices of the model bodies that it stands for. A character's body stands for none and
// has the single index 0xff, which reads as -1. Setting records_impacts lets contacts create impacts.
// @retail 0x1d86d0
c_component_body_state::c_component_body_state(c_physlib_entity_view *body, byte const *model_body_indices, long model_body_count, bool records_impacts)
	: body(body), surface_velocity_mode(_surface_velocity_none), flags(0)
{
	velocity = *g_real_math_zero_vector3d;
	angular_velocity = *g_real_math_zero_vector3d;
	position = *g_real_math_origin3d;
	conveyor_motion.m_quad = _mm_setzero_ps();
	physlib_entity_surface_velocity_pointer_set(body, 0);
	this->model_bodies.resize(model_body_count);
	if (records_impacts)
		flags |= k_physlib_rigid_body_records_impacts_flag;
	else
		flags &= ~k_physlib_rigid_body_records_impacts_flag;
	for (long i = 0; i < model_body_count; ++i)
		this->model_bodies.data[i] = model_body_indices[i];
}

// Adds a rigid body to the component, which takes over the caller's reference, and copies the indices of
// the model bodies that it stands for. Stores the component and body indices on the body.
// A body that is neither fixed nor keyframed marks the component as having a movable body.
// @retail 0x1d0080
void physlib_component_rigid_body_add(c_physlib_rigid_body_view *body, s_physlib_component *component, byte const *model_body_indices, long model_body_count, bool records_impacts)
{
	s_physlib_object *object = physlib_object_get(component->object_index);
	long body_index = component->rigid_bodies.size;
	s_physlib_component_rigid_body_array *array = &component->rigid_bodies;
	if (array->size == (array->capacity_and_flags & k_physlib_array_capacity_mask))
		physlib_array_double_capacity(array, sizeof(s_physlib_component_rigid_body));
	new (&array->data[array->size++]) c_component_body_state((c_physlib_entity_view *)body, model_body_indices, model_body_count, records_impacts);
	physlib_component_rigid_body_state_update(body_index, component);
	physlib_entity_component_index_set((c_physlib_entity_view *)body, object->physlib_component_index);
	physlib_entity_rigid_body_index_set((c_physlib_entity_view *)body, *(s_physlib_property_word const *)&body_index);
	if (body->m_motion->kind_code() != _physlib_motion_kind_fixed && body->m_motion->kind_code() != _physlib_motion_kind_keyframed)
		component->flags |= k_physlib_component_has_movable_body_flag;
}

// Sets linear and angular velocities to reach the target world pose in one tick.
// A turn of less than 0.001 radians gives zero angular velocity.
// @retail 0x1d0ee0
void physlib_component_keyframe_body(long rigid_body_index, s_physlib_component *component, transform4x3f const *matrix)
{
	s_physlib_pose transform;
	s_physlib_vector4 translation;
	real frequency = (real)g_game_time_globals->ticks_per_second;
	transform.m_rotation.m_col0.set(matrix->forward.i, matrix->forward.j, matrix->forward.k);
	transform.m_rotation.m_col1.set(matrix->left.i, matrix->left.j, matrix->left.k);
	transform.m_rotation.m_col2.set(matrix->up.i, matrix->up.j, matrix->up.k);
	translation.set(matrix->position.x, matrix->position.y, matrix->position.z);
	transform.m_translation = translation;
	if (TEST_FIELD_BIT(component->transformed))
	{
		s_physlib_pose inverse;
		inverse.transform_set_to_inverse(component->transform);
		transform.transform_compose_in_place(inverse);
	}
	c_component_rotation rotation;
	rotation.set(transform.m_rotation);
	physlib_body_set_velocities_to_reach(&transform.m_translation, &rotation, frequency,
		physlib_component_rigid_body_get(rigid_body_index, component));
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

/* Returns how much a phantom changes the velocity of a body inside it in one tick.
   velocity is the part of the body's motion in one direction: toward a marker, toward the marker's axis, along
   that axis, or around the axis of a turn. current_distance_or_angle is what is left to that goal, and
   desired_distance_or_angle is how much of it can remain. The push along the axis passes a fixed distance.
   The step is the velocity change from one tick of acceleration before the stopping and speed tests.
   Close to the goal, the stopping test picks a speed that falls to zero at the desired distance or angle.
   Acceleration can scale with the absolute distance or angle and inversely with mass.
   The returned change cannot exceed the magnitude of the step.
   When allow_change_against_step is false, the clamp uses the current velocity as its lower
   bound for a step above 0.001 and its upper bound otherwise. If the current velocity already
   exceeds the speed limit in the direction of the step, the clamp can still slow the body.
   A step can still carry the velocity through zero.
   Also writes the absolute speed ratio, or zero for a near-zero limit. */
// @retail 0x1d2280
real physlib_phantom_compute_velocity_change(bool allow_change_against_step, bool scale_by_mass, real mass, real current_distance_or_angle,
	real acceleration, real velocity, real limit, real desired_distance_or_angle, real exponent, bool force_acceleration, real *ratio)
{
	// The exponent applies to the full distance or angle. The stopping test uses the remainder.
	// The tick length is read at each use to match the original's code.
	real scaled_acceleration = component_acceleration_scale(current_distance_or_angle, acceleration, exponent);
	real step;
	if (scale_by_mass && mass > k_phantom_zero_threshold)
		step = scaled_acceleration / mass * game_time_step();
	else
		step = scaled_acceleration * game_time_step();
	real magnitude = component_scalar_magnitude(step);
	current_distance_or_angle -= desired_distance_or_angle;
	real next_velocity;
	// Unless force_acceleration is set, a step above 0.001 uses the remaining distance or angle to choose
	// a stopping speed. Near the goal this is the square root of twice the step times the remainder.
	// A negative remainder keeps the current velocity before clamping.
	if (step > k_phantom_zero_threshold)
	{
		if (force_acceleration)
			next_velocity = velocity + step;
		else
		{
			real stop_distance = (velocity / step + 1.0f) * (velocity * game_time_step()) * 0.5f;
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

// Counts one contact less for this pair of bodies and phantom material and removes the overlap with the last
// one. When the rule sets a biped carrier, a biped that this component's object carried then has none.
// @retail 0x1d2070
void physlib_component_remove_phantom_overlap(c_physlib_entity_view const *entity, s_physlib_component *component, long component_index, long phantom_body_index, long material_index)
{
	long other_component = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	long other_body_index = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
	if (other_component != NONE && other_component != component_index && component->phantom_overlaps)
	{
		s_physlib_component_phantom_overlap_array *array = component->phantom_overlaps;
		long other_object_index = physlib_component_get(other_component)->object_index;
		for (long i = 0; i < array->size; ++i)
		{
			s_physlib_component_phantom_overlap *overlap = &array->data[i];
			if (overlap->object_index == other_object_index && overlap->phantom_body_index == phantom_body_index &&
				overlap->body_index == other_body_index && overlap->material_index == material_index)
			{
				if (--overlap->count == 0)
				{
					s_object_common_datum *object =
						((s_object_header_datum *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
					s_object_definition *definition =
						(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
					s_model_tag_view *model =
						(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
					s_physics_model_tag *physics =
						(s_physics_model_tag *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
					s_physlib_phantom_force_definition *rule = &physics->phantom_forces[physics->materials[material_index].phantom_force_index];
					array->remove_at(i);
					if (rule->flags & k_phantom_rule_sets_biped_carrier_flag)
					{
						s_object_header_datum *header =
							&((s_object_header_datum *)g_object_headers->data)[other_object_index & k_record_pool_index_mask];
						if ((1 << header->type) & k_object_biped_flag)
						{
							s_biped_record *other_biped = (s_biped_record *)header->object;
							if (other_biped->carrier_object_index == component->object_index)
								other_biped->carrier_object_index = NONE;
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

// An array of overlaps that starts empty and takes its own memory from the physics library's allocator.
struct s_phantom_overlap_array : s_physlib_component_phantom_overlap_array
{
	s_phantom_overlap_array()
	{
		data = NULL;
		size = 0;
		capacity_and_flags = k_physlib_array_unowned_flag;
	}
	static void *operator new(size_t size)
	{
		return ((c_physlib_allocator *)g_physlib_memory_allocator)->allocate_block(size, k_physlib_array_block_tag);
	}
};

// Counts one more contact of a phantom's body with a body of another component, if the phantom's rule accepts
// that component's object. Each pair of bodies and phantom material has its own count.
// A new overlap can make this component's object the carrier of a biped with no carrier
// if the rule sets the carrier flag. Both new and repeated overlaps increment the count at found.
// @retail 0x1d1e40
void physlib_component_add_phantom_overlap(long component_index, s_physlib_component *component, c_physlib_entity_view const *entity, long phantom_body_index, long material_index)
{
	long other_component = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	long other_body_index = physlib_entity_property_get(entity, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
	if (other_component != NONE && other_component != component_index &&
		physlib_phantom_can_accept_object(other_component, material_index, component_index))
	{
		long other_object_index = physlib_component_get(other_component)->object_index;
		if (!component->phantom_overlaps)
		{
			component->phantom_overlaps = new s_phantom_overlap_array;
		}
		s_physlib_component_phantom_overlap_array *array = component->phantom_overlaps;
		s_physlib_component_phantom_overlap *overlap;
		for (long i = 0; i < array->size; ++i)
		{
			overlap = &array->data[i];
			if (overlap->object_index == other_object_index && overlap->phantom_body_index == phantom_body_index &&
				overlap->body_index == other_body_index && overlap->material_index == material_index)
				goto found;
		}
		{
			s_object_common_datum *object =
				((s_object_header_datum *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
			s_object_definition *definition =
				(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
			s_model_tag_view *model =
				(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
			s_physics_model_tag *physics =
				(s_physics_model_tag *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
			s_physlib_phantom_force_definition *rule = &physics->phantom_forces[physics->materials[material_index].phantom_force_index];
			if (array->size == (array->capacity_and_flags & k_physlib_array_capacity_mask))
				physlib_array_double_capacity(array, sizeof(s_physlib_component_phantom_overlap));
			overlap = &array->data[array->size++];
			overlap->phantom_body_index = (char)phantom_body_index;
			overlap->material_index = (char)material_index;
			overlap->body_index = (char)other_body_index;
			overlap->count = 0;
			overlap->object_index = other_object_index;
			if (rule->flags & k_phantom_rule_sets_biped_carrier_flag)
			{
				s_object_header_datum *header =
					&((s_object_header_datum *)g_object_headers->data)[other_object_index & k_record_pool_index_mask];
				if ((1 << header->type) & k_object_biped_flag)
				{
					s_biped_record *other_biped = (s_biped_record *)header->object;
					if (other_biped->carrier_object_index == NONE)
						other_biped->carrier_object_index = component->object_index;
				}
			}
		}
found:
		++overlap->count;
	}
}

// Stores a property on an entity, replacing an old value if there is one.
PRIVATE inline void component_property_replace(c_physlib_entity_view *entity, dword key, s_physlib_property_word value)
{
	if (physlib_entity_property_exists(entity, key))
		entity->entity_property_erase(key);
	entity->entity_property_put(key, value);
}

/* Returns the memory size of the loaded map's tags, or zero when no map is loaded. */
PRIVATE inline long physlib_component_tag_memory_size()
{
	if (cache_file_globals.loaded)
		return cache_file_globals.header.tag_memory_size;
	return 0;
}

/* Does the same as physlib_reference_remove: drops a reference and deletes the object with the last one.
   An object in tag memory belongs to the loaded map and gets one reference back instead. The range
   includes the address just past the data. With no map loaded, only the base address counts.
   The address test of physlib_object_is_cache_resident is written out here, with its repeated size
   lookup, to match the original's code. */
PRIVATE inline void physlib_reference_remove_inlined(c_physlib_reference_counted *object)
{
	--object->reference_count;
	if (object->reference_count == 0)
	{
		long object_address = (long)object;
		if ((object_address < (long)k_cache_tag_memory_base_address ? (long)k_cache_tag_memory_base_address :
			object_address > (long)k_cache_tag_memory_base_address + physlib_component_tag_memory_size() ?
			(long)k_cache_tag_memory_base_address + physlib_component_tag_memory_size() : object_address) == object_address)
			object->reference_count = 1;
		else
			delete object;
	}
}

/* Frees the storage for model body indices only if the array owns it. */
PRIVATE inline void physlib_component_free_model_body_indices(s_physlib_array *array)
{
	if (!(array->capacity_and_flags & k_physlib_array_unowned_flag))
		g_physlib_memory_allocator->release_block((long)array->data, array->capacity_and_flags & k_physlib_array_capacity_mask, k_physlib_array_block_tag);
}

// Releases the component's joints, its rigid bodies with their lists and a vehicle's query volumes, and clears
// all flags of the component. The bodies lose their component and body indices.
// @retail 0x1d01c0
void __stdcall physlib_component_release_bodies(s_physlib_component *component)
{
	for (long i = 0; i < component->constraints.size; ++i)
	{
		s_physlib_component_constraint *entry = &component->constraints.data[i];
		physlib_reference_remove((c_physlib_reference_counted *)entry->constraint);
		entry->constraint = NULL;
	}
	for (long i = 0; i < component->rigid_bodies.size; ++i)
	{
		s_physlib_component_rigid_body *entry = &component->rigid_bodies.data[i];
		c_physlib_rigid_body_view *body = entry->rigid_body;
		component_property_replace((c_physlib_entity_view *)body, PHYSLIB_PROPERTY_COMPONENT_INDEX, NONE);
		component_property_replace((c_physlib_entity_view *)body, PHYSLIB_PROPERTY_RIGID_BODY_INDEX, NONE);
		physlib_reference_remove_inlined((c_physlib_reference_counted *)body);
		entry->rigid_body = NULL;
		// The pointer, count and capacity form an s_physlib_array. Passing the body instead
		// changes the release code, and a union changes how the node searches compile.
		physlib_component_free_model_body_indices((s_physlib_array *)&entry->model_body_indices);
	}
	component->flags = 0;
	component->maximum_body_level = 0;
	component->main_rigid_body_index = (char)NONE;
	component->main_body_node_index = (char)NONE;
	component->rigid_bodies.size = 0;
	component->constraints.size = 0;
	if (component->query_shape_volume)
	{
		physlib_reference_remove((c_physlib_reference_counted *)component->query_shape_volume);
		component->query_shape_volume = NULL;
	}
	if (component->query_bounds_volume_address)
	{
		physlib_reference_remove((c_physlib_reference_counted *)component->query_bounds_volume_address);
		component->query_bounds_volume_address = 0;
	}
}

// Returns the array of model node poses stored inside the object.
PRIVATE inline transform4x3f *component_node_matrices(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	return (transform4x3f *)((byte *)object + object->node_matrices_offset);
}

// Fills in the model nodes at and below node_index that no body has posed, once the body poses are known.
// A node in restore but not in updated gets its default pose relative to its parent and joins updated.
// The root of the model stays as it is. Nodes in neither set are left alone.
// If orientations is supplied, each node in updated also gets its pose relative to its parent there.
// The caller must provide space through the highest updated node index. orientation_count goes unchecked.
// @retail 0x1d3d20 standard
void s_physlib_component::physlib_component_rebuild_node_subtree(long node_index, dword *updated, dword const *restore,
	rigid_transform_scaled *orientations, long orientation_count)
{
	s_physlib_component *component = this;
	// physlib_object_get finds the object here to match the original's code. The cast gives its definition index.
	s_object_common_datum *object = (s_object_common_datum *)physlib_object_get(component->object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model =
		(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
	long physics_index = model->physics_model_index;
	s_physics_model_tag *physics =
		(s_physics_model_tag *)g_tag_instances[physics_index & k_tag_index_mask].bytes;
	s_physics_model_node *node = &physics->physics_nodes[node_index];
	short parent = node->parent;
	s_render_model_tag_view *render_model =
		(s_render_model_tag_view *)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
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
			s_render_model_node *initial = &render_model->nodes[node_index];
			transform4x3f *matrices = component_node_matrices(component->object_index);
			transform4x3f *matrix = object_node_matrix(object_get(component->object_index), (short)node_index);
			matrix3x3_from_quaternion(&matrix->rotation, &initial->default_rotation);
			// The original clears the position before copying the default position.
			matrix->position.x = 0.0f;
			matrix->position.y = 0.0f;
			matrix->position.z = 0.0f;
			matrix->scale = 1.0f;
			matrix->position = initial->default_translation;
			matrix4x3_concatenate(&matrices[parent], matrix, matrix);
			updated[node_index >> k_bit_vector_dword_shift] |= mask;
			if (orientations)
			{
				orientations[node_index].rotation = initial->default_rotation;
				orientations[node_index].position = initial->default_translation;
				orientations[node_index].scale = 1.0f;
			}
		}
	}
	// The parent's matrix is ready before its children need it.
	long child = node->child;
	while (child != NONE)
	{
		s_physics_model_node *next = &physics->physics_nodes[child];
		component->physlib_component_rebuild_node_subtree(child, updated, restore, orientations, orientation_count);
		child = next->sibling;
	}
}

// Returns the estimated distance that the body's collision shape reaches from its origin.
// @retail 0x1d1230
real s_physlib_component::physlib_component_body_radius_get(long rigid_body_index)
{
	real minimum;
	real maximum;
	c_physlib_rigid_body_view *body = rigid_bodies[rigid_body_index].rigid_body;
	return physlib_shape_get_dimensions((c_extent_shape *)body->m_collision_shape, &minimum, &maximum);
}

// The joint tables of s_physics_model_tag: links, ragdolls and limited_hinges, with the types of their elements.
struct s_component_joint_model
{
	byte unknown00[0x30];
	long override_count;
	s_component_joint_override_group *overrides;
	byte unknown38[0xbc - 0x38];
	s_component_joint_ragdoll *ragdolls;
	byte unknownc0[0xec - 0xc0];
	s_component_joint_limited_hinge *limited_hinges;
};

// Scales the angle limits and friction of a ragdoll or limited hinge joint, starting from the values in the model.
// An override can replace the friction strength. The first match in each group counts, a later group
// replaces an earlier one, and a strength of zero leaves the joint's own.
// Limits can come in either order. Angles convert from degrees to radians. Hinge angles change sign.
// @retail 0x1d35d0
void physlib_component_scale_joint_limits(s_physlib_component *component, long constraint_index, real scale)
{
	s_physlib_component_constraint *component_joint = &component->constraints.data[constraint_index];
	// physlib_object_get finds the object here to match the original's code. The cast gives its definition index.
	s_object_common_datum *object = (s_object_common_datum *)physlib_object_get(component->object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model =
		(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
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
			s_component_joint_ragdoll *angles = &physics->ragdolls[component_joint->definition_index];
			c_physlib_ragdoll *joint = (c_physlib_ragdoll *)component_joint->constraint;
			joint->twist_low = (angles->twist_minimum > angles->twist_maximum ? angles->twist_maximum : angles->twist_minimum) * scale * k_radians_per_degree;
			joint->twist_high = (angles->twist_minimum > angles->twist_maximum ? angles->twist_minimum : angles->twist_maximum) * scale * k_radians_per_degree;
			// The joint holds the sines of the plane limits and the cosine of the larger cone angle.
			joint->plane_low = (real)sin((angles->plane_minimum > angles->plane_maximum ? angles->plane_maximum : angles->plane_minimum) * scale * k_radians_per_degree);
			joint->plane_high = (real)sin((angles->plane_minimum > angles->plane_maximum ? angles->plane_minimum : angles->plane_maximum) * scale * k_radians_per_degree);
			joint->cone_limit = (real)cos((angles->cone_minimum > angles->cone_maximum ? angles->cone_minimum : angles->cone_maximum) * scale * k_radians_per_degree);
			joint->set_friction((override_strength != 0.0f ? override_strength : angles->strength) * scale);
		}
		break;
	case _physics_joint_limited_hinge:
		{
			s_component_joint_limited_hinge *hinge = &physics->limited_hinges[component_joint->definition_index];
			c_physlib_limited_hinge *joint = (c_physlib_limited_hinge *)component_joint->constraint;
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

// Writes the pivot of a joint in the space of its first body to both outputs. pivot_b does not get the
// second body's pivot. Springs and sliders give the origin.
// @retail 0x1cff80
void physlib_constraint_pivots_get(s_physlib_component_constraint const *component_joint, point3f *pivot_a, point3f *pivot_b)
{
	switch (component_joint->constraint_type)
	{
	case _physics_joint_ragdoll:
		{
			c_physlib_ragdoll *joint = (c_physlib_ragdoll *)component_joint->constraint;
			s_physlib_ragdoll_defaults snapshot;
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
			c_physlib_limited_hinge *joint = (c_physlib_limited_hinge *)component_joint->constraint;
			s_physlib_limited_hinge_defaults snapshot;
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
			c_physlib_hinge *joint = (c_physlib_hinge *)component_joint->constraint;
			s_physlib_hinge_defaults snapshot;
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
			c_physlib_ball_socket *joint = (c_physlib_ball_socket *)component_joint->constraint;
			s_physlib_ball_socket_description snapshot;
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
// s_physlib_world_collidable groups with the handle and filter in the same view.
CHECK_OFFSET(c_physlib_world_object, body, 0xc);
CHECK_OFFSET(c_physlib_world_object, handle, 0x1c);
CHECK_OFFSET(s_physlib_world_collidable, info, 0x10);

// Only bounds is called here. The preceding slots put it at physlib_sweep_get_owner_bounds
// in the virtual table of c_physlib_axis_sweep.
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
	virtual void bounds(void *handle, s_physlib_bounds *output) = 0;
};

struct s_component_bounds_world
{
	byte unknown00[0xc4];
	c_component_bounds_lookup *lookup;
};

// This view of s_physics_rigid_body names the padding around the body's box, in world units.
struct s_component_bounds_body
{
	byte unknown00[0x80];
	real padding;
	byte unknown84[0xc];
};

// This view of s_physics_model_tag reaches the bodies through s_component_bounds_body.
struct s_component_bounds_model
{
	byte unknown00[0x3c];
	s_component_bounds_body *bodies;
};

// Returns a vector with the same value in all four lanes.
PRIVATE inline __m128 component_bounds_splat(real value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_physlib_splat_x);
}

// Returns true if it writes the center and radius of a sphere enclosing the combined body boxes.
// Each box takes the largest model body padding or zero, whichever is greater. The radius gains 0.001.
// Requires a component in the world with bodies, a physics model and permission to use physics bounds.
// Otherwise returns false and leaves both outputs unchanged.
// @retail 0x1d44f0
bool __stdcall physlib_component_bounding_sphere_get(s_physlib_component *component, point3f *center, real *radius)
{
	bool result = false;
	if (component->rigid_bodies.size > 0 && TEST_FIELD_BIT(component->is_in_world) && TEST_FIELD_BIT(component->uses_physics_model))
	{
		// physlib_object_get finds the object here to match the original's code. The cast gives its definition index.
		s_object_common_datum *object = (s_object_common_datum *)physlib_object_get(component->object_index);
		byte *definition_bytes = g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		// The game tests only the low byte of the runtime flags.
		// Both pointers to the definition stay in place for the original compiler.
		if (!(((s_object_definition const *)definition_bytes)->runtime_flags_low & k_object_skip_physics_bounds_flag))
		{
			s_object_definition *definition = (s_object_definition *)definition_bytes;
			s_model_tag_view *model =
				(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
			s_component_bounds_model *physics =
				(s_component_bounds_model *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
			s_physlib_bounds combined;
			for (long i = 0; i < component->rigid_bodies.size; i++)
			{
				long model_body_count = component->rigid_bodies.data[i].model_body_count;
				s_physlib_component_rigid_body *body = &component->rigid_bodies.data[i];
				s_physlib_world_collidable *collidable =
					&((c_physlib_world_shape_owner *)body->rigid_body)->collidable;
				// One rigid body can represent several model bodies.
				real padding = 0.0f;
				for (long j = 0; j < model_body_count; j++)
				{
					s_component_bounds_body *node_body = &physics->bodies[body->model_body_indices[j]];
					padding = padding > node_body->padding ? padding : node_body->padding;
				}
				s_physlib_bounds bounds;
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
			__m128 sum = _mm_add_ss(_mm_shuffle_ps(square, square, k_physlib_splat_z),
				_mm_add_ss(_mm_shuffle_ps(square, square, k_physlib_splat_y), square));
			__m128 length = _mm_sqrt_ss(sum);
			real half_diagonal;
			_mm_store_ss(&half_diagonal, length);
			*radius = half_diagonal + k_physlib_bounds_margin;
			result = true;
		}
	}
	return result;
}

// Returns the length before rounding to a single-precision float.
PRIVATE __forceinline unrounded_real component_surface_length(vector3f const *vector)
{
	return (unrounded_real)sqrt(PORT_UNROUNDED(vector->i) * vector->i + PORT_UNROUNDED(vector->j) * vector->j +
		PORT_UNROUNDED(vector->k) * vector->k);
}

/* Replaces the body's surface velocity pointer. The word is copied first to match the original's code. */
PRIVATE __forceinline void component_surface_property_set(c_physlib_entity_view *entity,
	s_physlib_property_word property)
{
	s_physlib_property_word word = property;
	if (physlib_entity_property_exists(entity, PHYSLIB_PROPERTY_SURFACE_VELOCITY_POINTER))
		entity->entity_property_erase(PHYSLIB_PROPERTY_SURFACE_VELOCITY_POINTER);
	entity->entity_property_put(PHYSLIB_PROPERTY_SURFACE_VELOCITY_POINTER, word);
}

/* Clears a vector. A function of its own to match the original's code. */
PRIVATE __forceinline void component_surface_vector_clear(s_physlib_vector4 *vector)
{
	vector->m_quad = _mm_setzero_ps();
}

// Works out how moving surfaces such as conveyors carry a body, from the contacts of the component.
// Up to three different materials count, each once, in contact order. The body's conveyor_motion gets the
// direction of their summed velocities and their mean speed times 2.5, or times 1 if the component ignores
// surface velocity. A material without a velocity counts as zero. If the sum is too short to normalize,
// the calculation scales it as it stands. Exact cancellation gives zero conveyor motion.
// The mode says how the velocity reaches the body. A still contact supports the body if its normal lies
// within about 75 degrees of the summed normal of the moving ones, or of up if that sum is too short.
// @retail 0x1d87b0
void __stdcall physlib_body_update_surface_velocity(s_physlib_component_rigid_body *body, long body_index, s_physlib_component *component)
{
	long material_count = 0;
	long supporting_contact_count = 0;
	vector3f normal = *g_real_math_zero_vector3d;
	long materials[k_conveyor_material_limit];
	long contact_count = component->contacts.size;
	// Only the first contact with each moving material contributes its normal.
	for (long i = 0; i < contact_count; ++i)
	{
		s_physlib_component_contact *contact = &component->contacts.data[i];
		if (contact->rigid_body_index_a == body_index &&
			(contact->surface_flags & k_physlib_contact_moving_surface_flag) && material_count < k_conveyor_material_limit)
		{
			// The level collision tree supplies the material of each surface.
			s_collision_bsp_surface_view *surface =
				&g_structure_collision_bsp->surfaces[contact->surface_index];
			bool found = false;
			for (long j = 0; j < material_count; ++j)
			{
				if (surface->material_index == materials[j])
				{
					found = true;
					break;
				}
			}
			if (!found)
			{
				vector3f_add(&contact->normal, &normal, &normal);
				materials[material_count++] = surface->material_index;
			}
		}
	}

	if (material_count == 0)
	{
		physlib_entity_surface_velocity_pointer_set((c_physlib_entity_view *)body->rigid_body, 0);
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
		s_physlib_component_contact *contact = &component->contacts.data[i];
		if (contact->rigid_body_index_a == body_index &&
			!(contact->surface_flags & k_physlib_contact_moving_surface_flag) &&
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
	s_physlib_vector4 *result = &body->conveyor_motion;
	result->set(scaled->i, scaled->j, scaled->k);

	// Without support, the body's property supplies the velocity unless the component ignores it.
	// The solver reads that property if this is body A of a contact with a surface velocity bias.
	// With support the property is cleared. physlib_component_update_contact then pushes the body, at contacts
	// that already existed, unless the component ignores surface velocity or the target speed is close to zero.
	if (supporting_contact_count == 0)
	{
		body->surface_velocity_mode = _surface_velocity_direct;
		if (TEST_FIELD_BIT(component->ignores_surface_velocity))
			component_surface_property_set((c_physlib_entity_view *)body->rigid_body, s_physlib_property_word(0));
		else
			component_surface_property_set((c_physlib_entity_view *)body->rigid_body,
				s_physlib_property_word((long)result));
	}
	else
	{
		body->surface_velocity_mode = _surface_velocity_supported;
		component_surface_property_set((c_physlib_entity_view *)body->rigid_body, s_physlib_property_word(0));
	}
}

/* Fills the gap with the last contact. */
static inline void physlib_component_contact_swap_remove(s_physlib_component_contact_array *array, long index)
{
	array->size--;
	array->data[index] = array->data[array->size];
}

// Removes a contact and releases its impact. The last contact fills the gap.
// If its surface was a moving one, the surface velocity of the body is worked out again.
// @retail 0x1d06c0
void __stdcall physlib_contact_remove_by_index(s_physlib_component *component, long contact_index)
{
	// The arguments' addresses are taken, and contact_index is used again for the index of the body, to match
	// the original's code.
	s_physlib_component *const *component_reference = &component;
	long const *index_reference = &contact_index;
	long removed_index = contact_index;
	s_physlib_component_contact *contact = &component->contacts.data[contact_index];
	bool update_surface = (bool)((contact->surface_flags >> k_physlib_contact_moving_surface_bit) & 1);
	contact_index = contact->rigid_body_index_a;
	long impact_index = contact->impact_index;
	if (impact_index != NONE)
	{
		impact_release(impact_index, (s_impact *)(g_impacts->data +
			(impact_index & k_record_pool_index_mask) * (long)sizeof(s_impact)));
		contact->impact_index = NONE;
	}
	physlib_component_contact_swap_remove(&component->contacts, removed_index);
	if (update_surface)
		physlib_body_update_surface_velocity(&component->rigid_bodies.data[contact_index], contact_index, component);
}

// Finds and removes one contact by its id and the rigid bodies on both sides.
// @retail 0x1d05d0
void physlib_contact_remove_by_id(c_physlib_entity_view const *entity_a, c_physlib_entity_view const *entity_b,
	s_physlib_component *component, short const *contact_id)
{
	long component_b = physlib_entity_property_get(entity_b, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	long body_a = physlib_entity_property_get(entity_a, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
	long body_b = physlib_entity_property_get(entity_b, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
	for (long i = 0; i < component->contacts.size; i++)
	{
		s_physlib_component_contact *contact = &component->contacts.data[i];
		if ((short)contact->contact_id == *contact_id && contact->component_b == component_b &&
			body_a == contact->rigid_body_index_a && body_b == contact->rigid_body_index_b)
		{
			physlib_contact_remove_by_index(component, i);
			return;
		}
	}
}

// Adds a contact and returns its index, or NONE if there is no room.
// At 28 contacts, a biped tries to drop the contact whose normal points up the least.
// The caller passes the bits of mass_scale in unused_mass_scale_bits. This function never reads them.
// For the other parameters see physlib_component_contact_initialize.
// @retail 0x1d0400
long __stdcall physlib_component_contact_add(s_physlib_component *component, short contact_id,
	void const *unused_mass_scale_bits, long key, long surface_index, long object_index, char contact_surface_flags,
	c_physlib_entity_view *entity_a, c_physlib_entity_view *entity_b, real friction, real restitution,
	short material_a, short material_b)
{
	// Taking the argument's address matches the original code.
	void const *const *mass_scale_bits_reference = &unused_mass_scale_bits;
	bool has_room = component->contacts.size < k_maximum_component_contacts;
	long result = NONE;
	if (!has_room && ((1 << ((s_object_header_datum *)g_object_headers->data)[
		component->object_index & k_record_pool_index_mask].type) & k_object_biped_flag))
	{
		real lowest_normal_z = FLT_MAX;
		long remove_index = NONE;
		for (long i = 0; i < component->contacts.size; i++)
		{
			s_physlib_component_contact *contact = &component->contacts.data[i];

			if (contact->normal.k < lowest_normal_z)
			{
				lowest_normal_z = contact->normal.k;
				remove_index = i;
			}
		}
		if (remove_index != NONE)
		{
			physlib_contact_remove_by_index(component, remove_index);
			has_room = true;
		}
	}
	if (has_room)
	{
		result = component->contacts.size;
		s_physlib_component_contact_array *array = &component->contacts;
		long old_size = array->size;
		long new_size = old_size + 1;
		long capacity = array->capacity_and_flags & k_physlib_array_capacity_mask;
		if (capacity < new_size)
		{
			capacity *= 2;
			physlib_array_set_capacity(array, new_size >= capacity ? new_size : capacity, sizeof(s_physlib_component_contact));
		}
		// Initialization takes the signed ID and flag bytes through its own view.
		s_component_contact_view *entry = (s_component_contact_view *)&array->data[old_size];
		array->size = new_size;
		if (entry)
			physlib_component_contact_initialize(entry, contact_id, surface_index, key, entity_a, entity_b,
				object_index, contact_surface_flags, friction, restitution, material_a, material_b);
		// A contact with a moving surface changes how the body is carried. The calculation can read the new
		// contact's normal, which physlib_component_update_contact sets only later.
		if (array->data[result].surface_flags & k_physlib_contact_moving_surface_flag)
		{
			long body_index = physlib_entity_property_get(entity_a, PHYSLIB_PROPERTY_RIGID_BODY_INDEX);
			physlib_body_update_surface_velocity(&component->rigid_bodies.data[body_index], body_index, component);
		}
	}
	return result;
}

// Returns the index of the component's last rigid body with a nonempty model body list, or NONE.
// A character body's single entry of -1 counts too.
// node_index has no influence on that. Two searches for the node's model body come first, but nothing uses
// what they find. On the console the first one keeps reading the parent of the original node and can loop
// forever if that parent exists and neither node has a model body.
// @retail 0x1cfe70
long physlib_component_last_mapped_body(s_physlib_component *component, long node_index)
{
	s_object_definition *definition = (s_object_definition *)g_tag_instances[
		((s_object_header_datum *)g_object_headers->data)[
			component->object_index & k_record_pool_index_mask].object->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model =
		(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
	s_physics_model_tag *physics =
		(s_physics_model_tag *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
	long model_body_index = NONE;
	if (node_index < physics->node_count)
	{
		long current_node = node_index;
		s_physics_model_node *node = &physics->physics_nodes[current_node];
		do
		{
			for (long i = 0; i < physics->body_count; i++)
			{
				if (physics->rigid_bodies[i].node_index == current_node)
				{
					model_body_index = i;
					break;
				}
			}
			current_node = node->parent;
			PORT_ONLY(break;) // The search cannot change the result and can loop forever.
		} while (node->parent != NONE && model_body_index == NONE);
	}
	if (model_body_index == NONE)
	{
		for (long i = 0; i < physics->body_count; i++)
		{
			if (physics->rigid_bodies[i].node_index == NONE)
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

// The start of c_child_transform, the wrapper that places one shape inside a list.
struct s_component_child_frame
{
	byte shape_header[0xc];
	void *child;
	s_physlib_pose transform;
};

// The list shape of a rigid body that stands for several model bodies, one child for each. Body assembly
// places a child in the frame of the first model body with a wrapper, but only if its node differs from
// the first one's. So get_frame may be asked only for such a child.
// The preceding slots preserve its position in the virtual table.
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
PRIVATE inline void component_frame_matrix(s_physlib_pose const *frame, transform4x3f *matrix)
{
	matrix->scale = 1.0f;
	vector3d_from_physlib(&matrix->forward, &frame->m_rotation.m_col0);
	vector3d_from_physlib(&matrix->left, &frame->m_rotation.m_col1);
	vector3d_from_physlib(&matrix->up, &frame->m_rotation.m_col2);
	vector3d_from_physlib((vector3f *)&matrix->position, &frame->m_translation);
}

/* Reads a list child's transform. The list returns its own child and leaves the buffer alone. */
PRIVATE __forceinline void component_child_frame_matrix(c_component_child_frames *shape, long index, transform4x3f *matrix)
{
	s_physlib_vector4 buffer[k_physlib_collection_child_buffer_vectors];
	s_component_child_frame *frame = shape->get_frame(index, buffer);
	component_frame_matrix(&frame->transform, matrix);
}

/* Poses the model by its rigid bodies: copies body poses to the model nodes, raised by height_offset, and
   marks those nodes in updated. The node of a body's first model body takes the body's pose. A node of
   its other model bodies also takes the child shape's transform, unless it lies below the first node.
   This pass skips those descendants. Nodes marked already, keyframed bodies and components
   with a single root body are skipped.
   At the end physlib_component_rebuild_node_subtree restores unposed ancestors below the root and saves
   relative poses if the object has orientation storage. */
// @retail 0x1d3920
void __stdcall physlib_component_update_node_matrices(byte *component_bytes, dword *updated, real height_offset)
{
	/* The arguments are read through their addresses to match the original's code. */
	byte *const *component_reference = &component_bytes;
	dword *const *updated_reference = &updated;
	real const *offset_reference = &height_offset;
	s_physlib_component *component = (s_physlib_component *)*component_reference;
	if (TEST_FIELD_BIT(component->is_single_root_body) || component->rigid_bodies.size <= 0)
		return;
	long object_index = component->object_index;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model =
		(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
	s_physics_model_tag *physics = (s_physics_model_tag *)g_tag_instances[
		model->physics_model_index & k_tag_index_mask].bytes;
	s_render_model_tag_view *render_model =
		(s_render_model_tag_view *)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
	long orientation_count = 0;
	rigid_transform_scaled *orientations = NULL;
	bool changed = false;
	dword restore_mask[k_node_mask_dword_count] = {};
	// This reads object->orientations_offset through a second lookup.
	// This form stands to match the original's code.
	// The second lookup uses the physics view, but the orientation offset belongs to the object.
	if (((s_object_common_datum *)physlib_object_get(object_index))->orientations_offset != NONE)
	{
		// Each rigid_transform_scaled is 32 bytes.
		orientation_count = (dword)object->orientations_size >> k_physlib_orientation_size_shift;
		orientations = (rigid_transform_scaled *)((byte *)object + object->orientations_offset);
	}
	for (long i = 0; i < component->rigid_bodies.size; i++)
	{
		// The first model body supplies the reference node for the whole group.
		s_physics_rigid_body *first_body = &physics->rigid_bodies[component->rigid_bodies.data[i].model_body_indices[0]];
		if (component->rigid_bodies.data[i].model_body_count > 0)
		{
			for (long j = 0; j < component->rigid_bodies.data[i].model_body_count; j++)
			{
				s_physics_rigid_body *model_body = &physics->rigid_bodies[component->rigid_bodies.data[i].model_body_indices[j]];
				if (model_body->node_index == NONE || physlib_component_rigid_body_get(i, component)->m_motion->kind_code() == _physlib_motion_kind_keyframed)
					continue;
				long node = model_body->node_index;
				if ((*updated_reference)[node >> k_bit_vector_dword_shift] & (1 << (node & k_bit_vector_dword_mask)))
					continue;
				/* Skip descendants of the body's first node in this pass. */
				long ancestor = model_body->node_index;
				bool is_first_node_or_descendant = false;
				for (; ancestor != NONE; ancestor = physics->physics_nodes[ancestor].parent)
				{
					if (ancestor == first_body->node_index)
					{
						is_first_node_or_descendant = true;
						break;
					}
				}
				if (is_first_node_or_descendant && model_body->node_index != first_body->node_index)
					continue;
				long parent = physics->physics_nodes[node].parent;
				transform4x3f *matrix = &component_node_matrices(component->object_index)[node];
				component->rigid_body_matrix_get(i, matrix);
				matrix->position.z += *offset_reference;
				if (model_body->node_index != first_body->node_index)
				{
					transform4x3f frame_matrix;
					c_component_child_frames *shape =
						(c_component_child_frames *)component->rigid_bodies.data[i].rigid_body->m_collision_shape;
					/* The helper holds the child frame buffer to match the original's code. */
					component_child_frame_matrix(shape, j, &frame_matrix);
					matrix4x3_concatenate(matrix, &frame_matrix, matrix);
				}
				(*updated_reference)[model_body->node_index >> k_bit_vector_dword_shift] |= 1 << (model_body->node_index & k_bit_vector_dword_mask);
				changed = true;
				restore_mask[model_body->node_index >> k_bit_vector_dword_shift] |= 1 << (model_body->node_index & k_bit_vector_dword_mask);
				while (parent != NONE)
				{
					s_physics_model_node *above = &physics->physics_nodes[parent];
					restore_mask[parent >> k_bit_vector_dword_shift] |= 1 << (parent & k_bit_vector_dword_mask);
					parent = above->parent;
				}
			}
		}
	}
	// The subtree pass fills missing ancestors once all body poses are known.
	if (changed && render_model->node_count > 0)
		component->physlib_component_rebuild_node_subtree(0, *updated_reference, restore_mask, orientations, orientation_count);
}

// Computes a transform from the child frames of two nodes of one rigid body. The body's list shape has
// a child for each of its model bodies, placed relative to the first one. The only caller passes the node
// of the first one as node_a, so the result is the child transform of node_b. That transform also
// contains the shape's own if the shape had one. With node_b first the result is node_a's child transform
// inverted. With neither first, the inverse of node_a's transform applies before node_b's.
// The body is read through the component at each use to match the original's code.
// @retail 0x1d83e0
void physlib_body_relative_node_transform(s_physlib_component *component, long body_index, long node_a, long node_b,
	transform4x3f *matrix)
{
	s_object_definition *definition = (s_object_definition *)g_tag_instances[
		((s_object_header_datum *)g_object_headers->data)[
			component->object_index & k_record_pool_index_mask].object->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model =
		(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
	s_physics_model_tag *physics =
		(s_physics_model_tag *)g_tag_instances[model->physics_model_index & k_tag_index_mask].bytes;
	long child_a = NONE;
	long child_b = NONE;
	for (long i = 0; i < component->rigid_bodies.data[body_index].model_body_count && (child_a == NONE || child_b == NONE); i++)
	{
		s_physics_rigid_body *model_body = &physics->rigid_bodies[component->rigid_bodies.data[body_index].model_body_indices[i]];
		if (model_body->node_index == node_a && child_a == NONE)
			child_a = i;
		if (model_body->node_index == node_b && child_b == NONE)
			child_b = i;
	}
	c_component_child_frames *shape =
		(c_component_child_frames *)component->rigid_bodies.data[body_index].rigid_body->m_collision_shape;
	s_physlib_vector4 buffer_a[k_physlib_collection_child_buffer_vectors];
	s_physlib_vector4 buffer_b[k_physlib_collection_child_buffer_vectors];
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
		s_physlib_pose inverse;
		s_extent_transform relative;
		inverse.transform_set_to_inverse(frame_a->transform);
		relative.compose((s_extent_transform const *)&frame_b->transform, (s_extent_transform const *)&inverse);
		component_frame_matrix((s_physlib_pose const *)&relative, matrix);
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
void physlib_component_step_velocities(s_physlib_component *component)
{
	if (TEST_FIELD_BIT(component->is_in_world) && physlib_component_any_rigid_body_active(component))
	{
		vector3f gravity_change;
		real tick_seconds = g_game_time_globals->seconds_per_tick;
		real gravity = g_physics_globals->gravity;
		gravity_change.i = 0.0f;
		gravity_change.j = 0.0f;
		gravity_change.k = 0.0f - tick_seconds * gravity;
		object_request_late_update(component->object_index);
		if (!TEST_FIELD_BIT(component->ignores_gravity) &&
			((1 << ((s_object_header_datum *)g_object_headers->data)[
				component->object_index & k_record_pool_index_mask].type) & k_object_vehicle_flag))
			vehicle_scale_gravity(component->object_index, &gravity_change);
		for (long i = 0; i < component->rigid_bodies.size; i++)
		{
			if (physlib_component_rigid_body_get(i, component)->m_motion->kind_code() != _physlib_motion_kind_keyframed)
			{
				vector3f linear;
				vector3f angular;
				rigid_body_velocities_get(physlib_component_rigid_body_get(i, component), &linear, &angular);
				if (velocity_limit_length(&linear, k_physlib_maximum_linear_speed))
					physlib_component_rigid_body_linear_velocity_set(i, component, &linear);
				if (velocity_limit_length(&angular, k_physlib_maximum_angular_speed))
					physlib_component_rigid_body_angular_velocity_set(i, component, &angular);
			}
			physlib_component_rigid_body_state_update(i, component);
			if (physlib_component_rigid_body_get(i, component)->body_is_simulating().m_bool &&
				!TEST_FIELD_BIT(component->ignores_gravity) &&
				physlib_component_rigid_body_get(i, component)->m_motion->kind_code() !=
				_physlib_motion_kind_keyframed && !physlib_component_rigid_body_get(i, component)->m_fixed)
				component->rigid_body_linear_velocity_change(i, &gravity_change);
		}
	}
}

// Finds the two bodies of a joint and the joint's frame in each. The model gives a frame relative to a node.
// For a node other than that of its body's first model body, the frame is converted to the first one's.
// Without a body for the second node the joint holds to the fixed body of the world, in the place where the
// first frame is now. The two searches for a child have no effect.
// @retail 0x1d7ef0
void physlib_constraint_resolve_body_frames(s_physlib_pose *frame_a, s_physlib_component *component,
	s_component_frame_owner *owner, s_node_component_bodies const *mapping, s_physlib_pose *frame_b,
	c_physlib_rigid_body_view **body_a, c_physlib_rigid_body_view **body_b, s_component_frame_pair const *pair)
{
	long node_a = pair->node_a;
	long index_a = node_a == NONE ? mapping->unlisted : mapping->bodies[node_a];
	long model_body_count = component->rigid_bodies.data[index_a].model_body_count;
	s_physics_rigid_body *first = &owner->physics->rigid_bodies[component->rigid_bodies.data[index_a].model_body_indices[0]];
	long child = 0;
	for (; child < model_body_count; child++)
	{
		if (owner->physics->rigid_bodies[component->rigid_bodies.data[index_a].model_body_indices[child]].node_index == pair->node_a)
			break;
	}
	// The first model body supplies the reference frame.
	if (first->node_index != pair->node_a)
	{
		transform4x3f relative;
		transform4x3f matrix;
		physlib_body_relative_node_transform(component, index_a, first->node_index, node_a, &relative);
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
		s_physics_rigid_body *other_first = &owner->physics->rigid_bodies[component->rigid_bodies.data[index_b].model_body_indices[0]];
		long other_child = 0;
		for (; other_child < other_model_body_count; other_child++)
		{
			if (owner->physics->rigid_bodies[component->rigid_bodies.data[index_b].model_body_indices[other_child]].node_index == pair->node_b)
				break;
		}
		if (other_first->node_index != pair->node_b)
		{
			transform4x3f relative;
			transform4x3f matrix;
			physlib_body_relative_node_transform(component, index_b, other_first->node_index, node_b, &relative);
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
		*body_b = (c_physlib_rigid_body_view *)physlib_world_get_fixed_body(g_physics_simulation_world);
	}
}

// One contact point as the solver keeps it. The fourth lane of position holds the separation.
struct s_physlib_contact_geometry
{
	s_physlib_vector4 position;
	s_physlib_vector4 normal;
};

/* The contact manager looks up points by id. physlib_contact_get_properties returns a record starting
   with the impulse. physlib_contact_get_geometry supplies the position, separation and normal. */
class c_physlib_contact_manager_view
{
public:
	virtual void destroy() = 0;
	virtual void physlib_contact_manager_add_point() = 0;
	virtual void physlib_contact_manager_remove_point() = 0;
	virtual void physlib_contact_manager_refresh_points() = 0;
	virtual void physlib_contact_manager_cleanup() = 0;
	virtual s_physlib_contact_property_view *physlib_contact_get_properties(word contact_id) = 0;
	virtual s_physlib_contact_geometry *physlib_contact_get_geometry(word contact_id) = 0;
};

// Puts the sum of the first three coordinates in the first lane.
PRIVATE __forceinline __m128 physlib_vector_sum_xyz(__m128 vector)
{
	__m128 sum_xy = _mm_add_ss(_mm_shuffle_ps(vector, vector, k_physlib_splat_y), vector);
	return _mm_add_ss(_mm_shuffle_ps(vector, vector, k_physlib_splat_z), sum_xy);
}

// Returns true if the stored impact time is less than 0.35 seconds old, rounded to ticks.
// After physlib_component_expire_last_impact only the current tick qualifies.
PRIVATE __forceinline bool physlib_component_has_recent_impact(s_physlib_component const *component)
{
	long current_time = g_game_time_globals->game_time;
	return current_time - component->last_impact_time < real_to_long(g_game_time_globals->ticks_per_second * k_physlib_recent_impact_seconds);
}

// Copies the three spatial coordinates, leaving out the fourth lane that can hold separation.
PRIVATE __forceinline void physlib_vector_copy_xyz(s_physlib_vector4 const *source, real *destination)
{
	real x = (*source)(0);
	real z = (*source)(2);
	real y = (*source)(1);
	destination[0] = x;
	destination[1] = y;
	destination[2] = z;
}

// This view names bit 11 of the object's rigid_body_flags word.
struct s_physlib_collision_damage_flags
{
	word flags_before_damage_check : 11;
	word needs_collision_damage_check : 1;
	word flags_after_damage_check : 4;
};

// Copies a contact's position, normal, separation and impulse from the physics library to the component's record of it.
// The stored impulse is its magnitude divided by the body's mass or 1, whichever is greater.
// A nonfinite impulse counts as zero.
// The record calls the component's own body A. If the physics library lists that body second, the normal is reversed.
// If first, the contact's friction and restitution go to the solver.
// A strong impulse, a breakable surface or a recent impact anywhere on the component asks for a check of
// collision damage. A contact with a moving surface can also push a supported body.
// @retail 0x1cf520
void physlib_component_update_contact(s_physlib_component_contact *contact, c_physlib_contact_manager_view *contact_manager, bool is_new_contact, bool is_second_body, long component_index, long rigid_body_index)
{
	s_physlib_contact_geometry *geometry = contact_manager->physlib_contact_get_geometry(contact->contact_id);
	s_physlib_contact_property_view *contact_properties = contact_manager->physlib_contact_get_properties(contact->contact_id);
	s_physlib_component *component = physlib_component_get(component_index);
	contact->separation = geometry->position(s_physlib_closest_hit::k_physlib_hit_distance_lane);
	physlib_vector_copy_xyz(&geometry->position, contact->position.n);
	physlib_vector_copy_xyz(&geometry->normal, contact->normal.n);
	// The original calls the motion kind method even though it discards the result.
	component->rigid_bodies.data[rigid_body_index].rigid_body->m_motion->kind_code();
	c_physlib_rigid_body_view *body = component->rigid_bodies.data[rigid_body_index].rigid_body;
	real mass = MAX(1.0f, body->m_motion->getMass());
	real impulse_magnitude = contact_properties->impulse >= 0.0f ? contact_properties->impulse : 0.0f - contact_properties->impulse;
	if (!real_value_is_finite(impulse_magnitude))
		impulse_magnitude = 0.0f;
	contact->impulse = impulse_magnitude / mass;
	if (is_second_body)
		vector3f_scale(&contact->normal, -1.0f, &contact->normal);
	else
		physlib_component_write_contact_coefficients(contact_properties, component_index, contact);
	if (contact->impulse > k_collision_damage_impulse_threshold ||
		(contact->surface_flags & k_physlib_contact_breakable_surface_flag) ||
		physlib_component_has_recent_impact(component))
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(component->object_index);
		s_physlib_collision_damage_flags *object_flags = (s_physlib_collision_damage_flags *)&object->rigid_body_flags;
		object_flags->needs_collision_damage_check = true;
	}
	// In supported mode, an existing moving contact can push the body unless it ignores surface velocity
	// or the target speed is too small. The target is 60% of conveyor_motion. The impulse is one fifth
	// of the body mass times the difference between target and contact point speeds along that direction.
	// It opposes motion faster than the target.
	if (!is_new_contact && (contact->surface_flags & k_physlib_contact_moving_surface_flag))
	{
		if (component->rigid_bodies.data[contact->signed_rigid_body_index_a].surface_velocity_mode == _surface_velocity_supported &&
			!TEST_FIELD_BIT(component->ignores_surface_velocity))
		{
			s_physlib_component_rigid_body *body_entry = &component->rigid_bodies.data[contact->signed_rigid_body_index_a];
			s_physlib_vector4 push_velocity;
			vector3f conveyor_velocity;
			vector3d_from_physlib(&conveyor_velocity, &body_entry->conveyor_motion);
			physlib_from_vector3d(&push_velocity, &conveyor_velocity);
			c_physlib_rigid_body_view *pushed_body = body_entry->rigid_body;
			__m128 speed_fraction = _mm_set_ss(k_conveyor_push_speed_fraction);
			push_velocity.m_quad =
				_mm_mul_ps(_mm_shuffle_ps(speed_fraction, speed_fraction, k_physlib_splat_x), push_velocity.m_quad);
			__m128 velocity_squares = _mm_mul_ps(push_velocity.m_quad, push_velocity.m_quad);
			real speed_squared;
			_mm_store_ss(&speed_squared,
				physlib_vector_sum_xyz(_mm_mul_ps(push_velocity.m_quad, push_velocity.m_quad)));
			if (speed_squared > k_conveyor_push_minimum_speed_squared)
			{
				s_physlib_vector4 push_impulse;
				s_physlib_vector4 point_velocity;
				push_impulse.m_quad = push_velocity.m_quad;
				pushed_body->m_motion->getPointVelocity(geometry->position, point_velocity);
				__m128 length_squared = physlib_vector_sum_xyz(velocity_squares);
				// One Newton step refines the reciprocal length before the push direction is formed.
				__m128 inverse_length_estimate = _mm_rsqrt_ss(length_squared);
				__m128 inverse_length = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(length_squared, inverse_length_estimate), inverse_length_estimate));
				inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse_length_estimate), inverse_length);
				__m128 push_direction =
					_mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, k_physlib_splat_x), push_velocity.m_quad);
				__m128 direction_products = _mm_mul_ps(point_velocity.m_quad, push_direction);
				real speed;
				_mm_store_ss(&speed, physlib_vector_sum_xyz(direction_products));
				__m128 speed_along_push = _mm_set_ss(speed);
				push_impulse.m_quad = _mm_sub_ps(push_impulse.m_quad,
					_mm_mul_ps(_mm_shuffle_ps(speed_along_push, speed_along_push, k_physlib_splat_x), push_direction));
				// The push calls s_body_mass_view::get_body_mass through this body view.
				// It returns zero for zero inverse mass, without the minimum of one used above.
				real impulse_scale = ((s_body_mass_view *)pushed_body)->get_body_mass() * k_conveyor_push_impulse_fraction;
				__m128 impulse_factor = _mm_set_ss(impulse_scale);
				push_impulse.m_quad =
					_mm_mul_ps(_mm_shuffle_ps(impulse_factor, impulse_factor, k_physlib_splat_x), push_impulse.m_quad);
				((s_physlib_body_motion_control *)pushed_body)->physlib_body_apply_point_impulse(push_impulse, geometry->position);
			}
		}
	}
}

// The update reads only the ID of each s_physlib_agent_contact_point. Byte arrays preserve this view's alignment.
struct s_physlib_contact_point_entry
{
	byte position_separation_and_normal[sizeof(s_physlib_contact_geometry)];
	word contact_id;
	byte pad22[0xe];
};

CHECK_SIZE(s_physlib_contact_point_entry, 0x30);
CHECK_OFFSET(s_physlib_contact_point_entry, contact_id, 0x20);

struct s_physlib_contact_point_list
{
	s_physlib_contact_point_entry *points;
	long point_count;
};

// Updates the component's stored contacts when the physics library reports new geometry for a pair of bodies.
// A contact matches a reported point if it has the same ID, the same other component and the same two bodies.
// Nothing happens unless the event's body_a itself, without its parents, names a rigid body.
// @retail 0x1d0770
void physlib_component_refresh_pair_contacts(s_physlib_contact_update_event *event, s_physlib_component *component, long component_index,
	long other_component_index, long rigid_body_index, long other_rigid_body_index)
{
	for (long point_index = 0; point_index < (*event->contact_points)->point_count; ++point_index)
	{
		s_physlib_contact_point_entry *point = &(*event->contact_points)->points[point_index];
		for (long contact_index = 0; contact_index < component->contacts.size; ++contact_index)
		{
			s_physlib_component_contact *contact = &component->contacts.data[contact_index];
			if (contact->contact_id == point->contact_id && contact->component_b == other_component_index &&
				rigid_body_index == contact->rigid_body_index_a && other_rigid_body_index == contact->signed_rigid_body_index_b &&
				event->body_a->collidable_kind == _physlib_collidable_kind_rigid_body && event->body_a->entity)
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
				physlib_component_update_contact(contact, event->contact_manager,
					false, side.is_second_body, component_index, rigid_body_index);
			}
		}
	}
}

// Builds a crate's bodies from its physics model, which gives each body a level. crate_flags notes whether
// the highest level is at most 1. That is also so without a model.
// @retail 0x1d56a0
void physlib_component_build_crate_bodies(s_physlib_component *component)
{
	s_component_crate *object = (s_component_crate *)
		((s_object_header_datum *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
	component->maximum_body_level = physlib_component_build_from_model(component,
		/* all_fixed */ false, /* all_keyframed */ false, /* uses_sweep */ true);
	if (component->maximum_body_level <= k_maximum_low_body_level)
		object->crate_flags |= k_crate_low_body_level_flag;
	else
		object->crate_flags &= ~k_crate_low_body_level_flag;
}

// Builds a creature's single body from the character physics in its definition and its physics state.
// Bit 5 of the character physics flags tells the builder to skip body creation
// and clear the main body index.
// @retail 0x1d6ca0
void physlib_component_build_creature_body(s_physlib_component *component)
{
	s_creature_datum *object = (s_creature_datum *)
		((s_object_header_datum *)g_object_headers->data)[component->object_index & k_record_pool_index_mask].object;
	physlib_component_add_character_body(component,
		&((s_creature_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->physics,
		object->physics, _collision_layer_creature, _collision_layer_creature, false,
		(byte)object->mode == _biped_physics_fallen);
}

/* The directions in which the search for a clear position steps away from the target, as the bits of
   three reals each. The first is zero and tests the target itself.
   0x3f800000 is 1, 0x3f3504f3 is 1/sqrt(2) and 0x3f13cd3a is 1/sqrt(3). With 0xbf in place of 0x3f the value
   is negative.
   The axes and diagonals follow, with the nine downward directions last. */
const dword g_physlib_component_placement_direction_table[k_placement_direction_count * 3] =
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

/* Finds a clear placement near target. Tries the target itself, then points at distance radius from it in the
   directions of the table above. The downward ones need allow_downward. A positive minimum_radius leaves out
   the target and the vertical directions and changes the distances, as include/physics/physlib_components.h describes.
   The shape must fit at the body origin, and the origin plus offset
   must lie outside solids and have a clear bounded ray from root_point if supplied. Returns true if the
   object origin lies in a level region (cluster). On success, clear_position gets the object origin
   and location gets its cluster. Even failed tests can write both outputs. */
// @retail 0x1d48f0
bool s_physlib_component::physlib_component_find_clear_position(point3f *clear_position, long rigid_body_index, long collision_layer, point3f const *target,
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
		real half_extent = radius + k_physlib_bounds_margin;
		reach_info.minimum.set(target->x - half_extent, target->y - half_extent, target->z - half_extent);
		reach_info.maximum.set(target->x + half_extent, target->y + half_extent, target->z + half_extent);
		if (reach_info.minimum(0) + k_physlib_bounds_margin > root_point->x)
			reach_info.minimum(0) = root_point->x - k_physlib_bounds_margin;
		if (root_point->x > reach_info.maximum(0) - k_physlib_bounds_margin)
			reach_info.maximum(0) = root_point->x + k_physlib_bounds_margin;
		if (reach_info.minimum(1) + k_physlib_bounds_margin > root_point->y)
			reach_info.minimum(1) = root_point->y - k_physlib_bounds_margin;
		if (root_point->y > reach_info.maximum(1) - k_physlib_bounds_margin)
			reach_info.maximum(1) = root_point->y + k_physlib_bounds_margin;
		if (reach_info.minimum(2) + k_physlib_bounds_margin > root_point->z)
			reach_info.minimum(2) = root_point->z - k_physlib_bounds_margin;
		if (root_point->z > reach_info.maximum(2) - k_physlib_bounds_margin)
			reach_info.maximum(2) = root_point->z + k_physlib_bounds_margin;
		// Both query filters put the object slot plus one in the upper 16 bits.
		// The low five bits select the collision layer.
		reach_info.collision_filter = ((object_index + 1) << k_collision_filter_group_shift) | collision_layer;
		reach_volume = new c_contact_query_bounds_volume(&reach_info);
		((c_contact_query_world *)g_physics_simulation_world)->add(reach_volume);
		if (root_object_index != NONE)
			root_component_index = physlib_object_get(root_object_index)->physlib_component_index;
	}
	bool is_found = false;
	long direction_count = k_placement_direction_count - (allow_downward ? 0 : k_placement_downward_direction_count);
	s_physlib_pose body_transform;
	c_contact_query_transform_volume *shape_volume;
	{
		c_contact_query_transform_info shape_info;
		c_physlib_rigid_body_view *rigid_body = physlib_component_rigid_body_get(rigid_body_index, this);
		c_extent_shape *body_shape = (c_extent_shape *)rigid_body->m_collision_shape;
		// A swept shape gives way to the shape inside it.
		if (body_shape->shape_kind() == _physlib_shape_type_convex_sweep)
			body_shape = (c_extent_shape *)((c_physlib_swept_shape *)body_shape)->child;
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
		vector3f direction = ((vector3f const *)g_physlib_component_placement_direction_table)[direction_index];
		// A positive minimum skips vertical and zero directions. The added horizontal offset is scaled by
		// radius along with the direction.
		if (minimum_radius > 0.0f)
		{
			vector3f flat_direction =
				((vector3f const *)g_physlib_component_placement_direction_table)[direction_index];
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
		((c_physlib_placed_query_volume *)shape_volume)->query_shape_set_transform(body_transform);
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
			// Only the hit test matters for placement. The ray test clamps both endpoints to the search box.
			// It ignores the root component only when root_component_index is not NONE. The test of is_found
			// changes nothing, because the loop ends as soon as is_found is set.
			s_vehicle_ray reach_ray;
			reach_ray.point = *root_point;
			vector3d_from_points3d(&reach_ray.point, &offset_point, &reach_ray.vector);
			if (((c_physlib_bounds_volume_ray_query *)reach_volume)->physlib_bounded_ray_find_nearest(&reach_ray, root_component_index) && !is_found)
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
		physlib_component_body_to_object(this, &body_matrix, &object_matrix);
		*clear_position = object_matrix.position;
		location_find_for_position(location, clear_position);
		is_found = location->cluster_index != NONE;
		if (is_found)
			break;
	}
	((c_contact_query_world *)g_physics_simulation_world)->remove(shape_volume);
	physlib_reference_remove_inlined((c_physlib_reference_counted *)shape_volume);
	if (reach_volume)
	{
		((c_contact_query_world *)g_physics_simulation_world)->remove(reach_volume);
		physlib_reference_remove((c_physlib_reference_counted *)reach_volume);
	}
	_mm_setcsr(_mm_getcsr() & k_sse_clear_exception_flags_mask);
	_clearfp();
	_control87(k_fpu_default_control, k_fpu_all_control_mask);
	return is_found;
}
