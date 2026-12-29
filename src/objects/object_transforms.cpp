// @flags /O2 /Ob1 /arch:SSE /Gr
/* Where an object and its nodes, the joints of its model, are in the world. Start at object_nodes_build_from_pose,
   near the end, which builds the matrices of the nodes from the animation, the object's place and its parent.
   The rest, by subject:
   - The object itself: its matrix in the world, its velocities, taking it into the physics world and out again, and the
     markers that its attachments sit at. object_set_position_and_axes moves it and object_apply_impulse pushes it.
   - Clusters, the regions of the level: the list of objects that each one keeps, and objects_search_by_radius, which
     finds nearby objects through these lists.
   - New and placed objects: the defaults for a new one, and the lookup of the scenario placement an object came from.
   - The pose: object_sample_animation_pose puts it together, with the animations that follow a value of the object.
     object_orientations_from_matrices goes the other way and gets a pose from the matrices.
   - Drawing: object_nodes_complete_for_rendering adds the nodes that the last pose left out, speech and eye movement. */

#include "object_kinds.h"
#include "model_tag.h"
#include "render_model_tag.h"
#include "object_placement_data.h"
#include "object_lifecycle.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "object_attachment.h"
#include "biped_platform_contact.h"
#include "base_definitions.h"
#include "bit_vector.h"
#include "globals.h"
#include "real_math_types.h"
#include "effects.h"
#include "placement_identifier.h"
#include <string.h>
#include <xmmintrin.h>

#include "object_search_marks.h"
#include "slot_handler.h"
#include "animation_sampling.h"
#include "animation_graph_lookups.h"
#include "scratch_pose.h"
#include "partition_colliding_storage.h"
#include "partition_noncolliding_storage.h"

#include "matrix_products.h"
#include "simulation_entity_create.h"
#include "object_placement_flags.h"
#include "object_cluster_walk.h"
#include "physlib_component_removal.h"
#include "physlib_component_insertion.h"
#include "collision_queries.h"
#include "cluster_reference_lists.h"
#include "object_queries.h"
#include "structure_cluster_portals.h"
#include "object_function_lookup.h"
#include "matrix4x3.h"
#include "bitset.h"
#include "object_dispatch.h"
#include "animation_blend_counter.h"
#include "game_physlib_world.h"
#include "object_memory_and_update.h"
#include "object_set_placement.h"
#include "object_deletion.h"
#include "object_baked_lighting.h"
#include "unit_animation_access.h"
#include "unit_animation_layers.h"
#include "unit_animation_layer_sampling.h"
#include "unit_animation_control.h"
#include "object_drawing_state.h"
#include "game_loop.h"
#include "unit_record.h"
#include "physlib_components.h"
#include "object_base_type.h"
#include "simulation_object_state.h"
#include "scenario_object_placement.h"
#include "port_differences.h"

// Unit overlays use this shared copy of the node matrices and leave the stored pose alone.
struct s_overlay_node_matrices
{
	transform4x3f matrices[k_animation_node_limit];
};

CHECK_OFFSET(s_overlay_node_matrices, matrices, 0x0);
CHECK_SIZE(s_overlay_node_matrices, 0x33cc);

extern s_overlay_node_matrices g_overlay_node_matrices;

// The nodes to animate now, one bit each: all nodes except the deferred ones. The model marks its deferred nodes and
// the mesh sections that need them (s_model_tag_view). object_nodes_complete_for_rendering can sample them later if
// such a section is drawn.
struct s_sampled_node_mask
{
	dword mask[k_animation_node_mask_words];
};

CHECK_OFFSET(s_sampled_node_mask, mask, 0x0);
CHECK_SIZE(s_sampled_node_mask, 0x20);

extern s_sampled_node_mask g_sampled_node_mask;

/* The object ends in blocks of varying size, such as its node matrices, which are reached through offsets from its
   start. An offset is NONE when the object has no such block. */

// The first routine builds a matrix from a position and two axes. The second places it in the world.
// These declarations control which matrix operations the original compiler can inline.
__declspec(noinline) void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position,
	vector3f const *forward, vector3f const *up);

inline transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);

// Builds an object's matrix in the world from its position and axes and the parent node it is on. The
// object's scale and mirroring are not in it; object_build_root_matrix handles those.
// @retail 0xba160
transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix)
{
	// The axes routine receives the matrix through a pointer to the argument.
	transform4x3f *const *matrix_reference = &matrix;
	s_record_pool *objects = g_object_headers;
	s_object_common_datum *object = ((s_object_header_datum *)objects->data)[object_index & k_object_pool_index_mask].object;

	matrix4x3_from_position_and_axes(*matrix_reference, &object->position, &object->forward, &object->up);
	if (object->parent_index != NONE)
	{
		s_object_common_datum *parent = ((s_object_header_datum *)objects->data)[object->parent_index & k_object_pool_index_mask].object;
		transform4x3f *nodes = (transform4x3f *)((byte *)parent + parent->node_matrices_offset);

		matrix4x3_concatenate(&nodes[object->attached_node_index], matrix, matrix);
	}
	return matrix;
}

// Stores the velocities that are given and returns the update flags for them.
static __forceinline dword object_velocity_write(s_object_common_datum *object, vector3f const *linear, vector3f const *angular)
{
	dword mask = 0;
	if (linear)
	{
		object->linear_velocity = *linear;
		mask |= k_object_linear_velocity_flag;
	}
	if (angular)
	{
		object->angular_velocity = *angular;
		mask |= k_object_angular_velocity_flag;
	}
	return mask;
}

// Stores linear and angular velocity in the object's record. Its physics bodies keep their motion. NULL leaves that
// velocity unchanged. Unless skip_update is set, the host marks the supplied velocities to be compared and sent to
// the other machines, if it owns the object's replication entity (the record that keeps them up to date).
// @retail 0xb7740
void object_store_velocities(long object_index, vector3f const *linear_velocity,
	vector3f const *angular_velocity, bool skip_update)
{
	object_index &= k_object_pool_index_mask;
	s_object_common_datum *object = ((s_object_header_datum *)g_object_headers->data)[object_index].object;
	dword update_mask = object_velocity_write(object, linear_velocity, angular_velocity);
	if (!skip_update && update_mask)
	{
		long entity_index = ((s_object_header_datum *)g_object_headers->data)[object_index].object->replication_entity_index;
		if (entity_index != NONE)
			simulation_entity_mark_changed(entity_index, update_mask);
	}
}

// Returns 1 while a section of the level is loaded for objects to enter, otherwise 0. The flag is set just before
// the objects are connected to the section and cleared once they have left it.
// @retail 0xb8820
long objects_are_connected_to_map()
{
	if (g_object_globals && g_object_globals->structure_loaded)
		return 1;
	return 0;
}

/* In rigid_body_flags_low: the object's physics component belongs in the physics world when present. */
enum { k_rigid_body_physics_active_flag = 1 << _object_physics_active_bit };

// Takes an object out of the physics world: removes its physics component, which holds its rigid bodies and joints, if
// it has one, and always clears the physics flag. A locked world queues removal of bodies and joints.
// @retail 0xb8840
void object_physics_remove_from_world(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long component_index = object->physlib_component_index;
	if (component_index != NONE)
	{
		s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data + (component_index & k_record_pool_index_mask) * sizeof(s_physlib_component));
		physlib_component_remove_from_world(component);
	}
	object->rigid_body_flags_low &= ~k_rigid_body_physics_active_flag;
}

// Puts an object into the physics world: adds its physics component if it has one, and always sets the physics flag.
// @retail 0xb8890
void __stdcall object_physics_add_to_world(long object_index)
{
	// The lookup reads the index through a pointer to the argument.
	long const *index_reference = &object_index;
	s_object_common_datum *object =
		((s_object_header_datum *)g_object_headers->data)[*index_reference & k_object_pool_index_mask].object;
	long component_index = object->physlib_component_index;
	if (component_index != NONE)
	{
		s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data + (component_index & k_record_pool_index_mask) * sizeof(s_physlib_component));
		physlib_component_add_to_world(component);
	}
	object->rigid_body_flags_low |= k_rigid_body_physics_active_flag;
}

// The marker lookup reads s_object_definition::attachments through this short view. The full tag changes the
// order of the pool and tag reads here.
struct s_object_attachment_definitions
{
	byte fields_before_attachments[offsetof(s_object_definition, attachments)];
	long attachment_count;
	s_attachment_definition *attachments;
};
CHECK_OFFSET(s_object_attachment_definitions, attachments, 0x98);

// Returns the name of the marker (a named place on the model) for one attachment of an object, such as a light or an
// effect. An index outside the definition's list gives NONE.
// @retail 0xb8c40
long object_definition_attachment_marker(long object_index, short attachment_index)
{
	long result = NONE;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_attachment_definitions *definition =
		(s_object_attachment_definitions *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	if (attachment_index >= 0 && attachment_index < definition->attachment_count)
		result = definition->attachments[attachment_index].marker_name;
	return result;
}

// Returns the next cluster occupied by the object's topmost parent, or NONE at the end.
// object_cluster_walk_begin starts the walk. Each step asks the processor to load the following entry early.
// @retail 0xb8b20
short object_cluster_walk_advance(s_object_link_iterator *iterator)
{
	short result;
	s_record_pool *references = iterator->owner->cluster_references;
	if (iterator->index != NONE)
	{
		long size = references->size;
		byte *data = references->data;
		s_data_reference *entry = (s_data_reference *)(data + (iterator->index & k_record_pool_index_mask) * size);
		long next = entry->next_reference_index;
		if (next != NONE)
			_mm_prefetch((char const *)(data + (next & k_record_pool_index_mask) * size), _MM_HINT_T0);
		iterator->index = next;
		result = entry->cluster_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}

// Fills the type, collision flags and bounding sphere kept for an object in each cluster it is in.
// @retail 0xb88e0
void object_build_cluster_record(long object_index, s_object_cluster_record *record)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	word flags = 0;
	if ((bool)((object->object_flags >> _object_is_collidable_bit) & 1))
		flags = collision_object_flags(object_index);
	record->type = object->signed_object_type;
	record->flags = flags;
	record->center = object->world_bounding_sphere_center;
	record->radius = object->world_bounding_sphere_radius;
}

// The inline declaration lets the original compiler expand object_refresh_cluster_record at its callers.
inline void object_refresh_cluster_record(long object_index);

// Brings the record that each cluster keeps for an object (type, collision flags and bounds) up to date.
// Does nothing unless the object can collide and is in clusters already.
// @retail 0xb8b70
void object_refresh_cluster_record(long object_index)
{
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_object_common_datum *object = header->object;
	if ((header->flags & k_object_header_in_clusters) && (bool)((object->object_flags >> _object_is_collidable_bit) & 1))
	{
		s_object_cluster_record record;
		object_build_cluster_record(object_index, &record);
		cluster_partition_update_payload(&g_partition_colliding_storage,
			object->cluster_partition_index, object_index, sizeof(record), &record);
	}
}

/* one object in the list of a cluster, with the record kept for it there */
struct s_cluster_object_link
{
	long salt_and_padding;  // The low word identifies this use of the pool slot.
	long object_index;
	long next;
	s_object_cluster_record record;
};

// Returns the next object index, points *record at its cluster record and advances the walk.
// At the end it returns NONE and leaves *record unchanged.
static __forceinline long object_cluster_walk_next(s_record_pool *array, s_object_cluster_iterator *iterator, s_object_cluster_reference **record)
{
	long result;
	if (iterator->next != NONE)
	{
		long *size = &array->size;
		byte **data = &array->data;
		s_cluster_object_link *link = (s_cluster_object_link *)(*data + (iterator->next & k_record_pool_index_mask) * *size);
		long next = link->next;
		// Cluster walks read only the low byte of the stored object type.
		*record = (s_object_cluster_reference *)&link->record;
		if (next != NONE)
			_mm_prefetch((char const *)(*data + (next & k_record_pool_index_mask) * *size), _MM_HINT_T0);
		iterator->next = next;
		result = link->object_index;
	}
	else
	{
		result = NONE;
	}
	return result;
}

// Starts a walk over the collidable objects in a cluster and returns the first one's index and its record.
// An empty list returns NONE and leaves *record unchanged.
// @retail 0xb8940
long cluster_first_collidable_object(long cluster_index, s_object_cluster_reference **record, s_object_cluster_iterator *iterator)
{
	iterator->next = g_partition_colliding_storage.cluster_first_data_references[(short)cluster_index];
	return object_cluster_walk_next(g_partition_colliding_storage.data_references, iterator, record);
}

// Returns the next collidable object index and sets *record, or returns NONE at the end.
// @retail 0xb89b0
long cluster_next_collidable_object(s_object_cluster_reference **record, s_object_cluster_iterator *iterator)
{
	return object_cluster_walk_next(g_partition_colliding_storage.data_references, iterator, record);
}

// Starts a walk over the objects in a cluster that cannot collide and returns the first one's index and its record.
// An empty list returns NONE and leaves *record unchanged.
// @retail 0xb8a10
long cluster_first_noncollidable_object(long cluster_index, s_object_cluster_reference **record, s_object_cluster_iterator *iterator)
{
	iterator->next = g_partition_noncolliding_storage.cluster_first_data_references[(short)cluster_index];
	return object_cluster_walk_next(g_partition_noncolliding_storage.data_references, iterator, record);
}

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

// Sets placement defaults for a new object. creator_index is the object that creates it, or NONE.
// A biped or vehicle passes on its team and player. owner gets the credit for damage that the new object does.
// A null owner sets the owner object, player and team indices to NONE.
// @retail 0xb7930
void object_placement_set_defaults(void *placement_data, long tag_index, long creator_index, s_effect_owner const *owner)
{
	s_object_placement_data *placement = (s_object_placement_data *)placement_data;
	memset(placement, 0, sizeof(*placement));
	placement->tag_index = tag_index;
	placement->model_variant_override = 0;
	memset(&placement->flags, 0, sizeof(placement->flags));
	placement->forward = *g_real_math_forward3d;
	placement->up = *g_real_math_up3d;
	placement->scale = 1.0f;
	placement->tint_mask = 0;
	short *controller_type = &placement->signed_controller_type; /* Keep the indirect store, to match the original's code. */
	*controller_type = NONE;
	// The live object's policy 0 allows transitions between map sections.
	// scenario_object_placement.cpp calls it _object_bsp_policy_allow_transitions.
	placement->bsp_policy = 0;
	s_unit_record *creator = (s_unit_record *)object_try_get(creator_index, NONE);
	placement->team = NONE;
	placement->player_index = NONE;
	if (creator)
	{
		placement->object_index = creator_index;
		// A creator riding a platform gives the new object its initial was_carried_by_platform flag.
		SET_FLAG(placement->flags, _placement_was_carried_bit,
			(bool)((creator->rigid_body_flags >> (long)_carried_by_platform_bit) & 1));
		if ((1 << creator->object_type) & k_object_unit_mask)
		{
			placement->player_index = creator->controlling_player;
			placement->team = creator->team;
		}
	}
	else
		placement->object_index = NONE;
	if (owner)
		placement->owner = *owner;
	else
	{
		placement->owner.object_index = NONE;
		placement->owner.player_index = NONE;
		placement->owner.team = NONE;
	}
	// With no source here the object gets a new identifier when it is created.
	s_placement_identifier *identifier = &placement->identifier;
	identifier->type = NONE;
	identifier->source = NONE;
	identifier->origin_bsp = NONE;
	identifier->unique_id = NONE;
	placement->scenario_placement_index = NONE;
	placement->has_location = 0;
}

// Returns the first scenario placement matching the identifier and optionally writes its index within the type.
// For _placement_source_with_origin_bsp the origin BSP, the map section where the object began, has to match as well.
// _placement_source_ignoring_origin_bsp accepts any. Other sources and unmatched identifiers return NULL.
// @retail 0xb7a40
void *__stdcall scenario_find_placed_object(s_placement_identifier const *identifier, long *index_out)
{
	char source = identifier->source;
	void *result = NULL;
	long source_kind = source;
	if (source_kind == _placement_source_ignoring_origin_bsp || source_kind == _placement_source_with_origin_bsp)
	{
		char type = identifier->type;
		if (g_object_type_definition_table[type]->scenario_datums_offset != NONE)
		{
			long size = g_object_type_definition_table[type]->scenario_datum_size;
			s_scenario_block *block = (s_scenario_block *)((byte *)g_scenario +
				g_object_type_definition_table[type]->scenario_datums_offset);
			for (long i = 0; i < block->count; i++)
			{
				byte *element = block->elements + i * size;
				// The identifier starts at the unique ID, whatever the type of the placement.
				s_placement_identifier *current =
					(s_placement_identifier *)(element + (long)offsetof(s_scenario_object_placement, unique_id));
				if (placement_identifier_equal(current, identifier))
				{
					if (index_out)
						*index_out = i;
					result = element;
					break;
				}
			}
		}
	}
	return result;
}

// Sets a transform with unit scale, no rotation and no displacement.
static inline void identity_transform_set(transform4x3f *matrix)
{
	matrix->scale = 1.0f;
	matrix->forward.i = 1.0f;
	matrix->forward.j = 0.0f;
	matrix->forward.k = 0.0f;
	matrix->left.i = 0.0f;
	matrix->left.j = 1.0f;
	matrix->left.k = 0.0f;
	matrix->up.i = 0.0f;
	matrix->up.j = 0.0f;
	matrix->up.k = 1.0f;
	matrix->position.x = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.z = 0.0f;
}

// Builds a matrix from position, axes, scale and mirroring, below a parent matrix if there is one. The
// parent's scale only moves the object: its size and mirroring do not pass to the object.
// @retail 0xbdc40
void object_build_root_matrix(point3f const *position, vector3f const *forward, vector3f const *up, real scale, bool mirrored, transform4x3f const *parent, bool parent_mirrored, transform4x3f *out)
{
	transform4x3f translation;
	transform4x3f rotation;
	transform4x3f temporary;
	identity_transform_set(&translation);
	translation.position = *position;
	rotation.scale = 1.0f;
	rotation.forward = *forward;
	vector3f const *f = forward; /* Keep the separate pointer for the first component, to match the original's code. */
	rotation.left.i = up->j * f->k - f->j * up->k;
	rotation.left.j = forward->i * up->k - up->i * forward->k;
	rotation.left.k = forward->j * up->i - forward->i * up->j;
	rotation.up = *up;
	rotation.position.x = 0.0f;
	rotation.position.y = 0.0f;
	rotation.position.z = 0.0f;
	// Mirroring reverses only the object's left axis.
	if (mirrored)
	{
		rotation.left.i = 0.0f - rotation.left.i;
		rotation.left.j = 0.0f - rotation.left.j;
		rotation.left.k = 0.0f - rotation.left.k;
	}
	// The object's scale leaves its offset unchanged.
	if (scale != 1.0f)
	{
		temporary.scale = scale;
		temporary.forward.i = 1.0f;
		temporary.forward.j = 0.0f;
		temporary.forward.k = 0.0f;
		temporary.left.i = 0.0f;
		temporary.left.j = 1.0f;
		temporary.left.k = 0.0f;
		temporary.up.i = 0.0f;
		temporary.up.j = 0.0f;
		temporary.up.k = 1.0f;
		temporary.position.x = 0.0f;
		temporary.position.y = 0.0f;
		temporary.position.z = 0.0f;
		matrix4x3_concatenate(&rotation, &temporary, &rotation);
	}
	// Only the offset inherits the parent's scale.
	if (parent)
	{
		if (parent->scale != 1.0f || parent_mirrored)
		{
			temporary = *parent;
			if (temporary.scale != 1.0f)
			{
				translation.position.x *= temporary.scale;
				translation.position.y *= temporary.scale;
				translation.position.z *= temporary.scale;
				temporary.scale = 1.0f;
			}
			if (parent_mirrored)
			{
				temporary.left.i = 0.0f - temporary.left.i;
				temporary.left.j = 0.0f - temporary.left.j;
				temporary.left.k = 0.0f - temporary.left.k;
			}
			parent = &temporary;
		}
		matrix4x3_concatenate(parent, &translation, out);
		matrix4x3_concatenate(out, &rotation, out);
	}
	else
		matrix4x3_concatenate(&translation, &rotation, out);
}

#include "cluster_marks_storage.h"

// Lists distinct objects whose bounding spheres touch the search sphere and returns the count written.
// partition_mask selects collidable or noncollidable objects and type_mask has one bit per type. Zero selects all
// for either mask. The search spreads from the cluster in location, an s_location, and finds nothing if that is NONE.
// The first match beyond maximum_count ends the search.
// @retail 0xbb050
short __stdcall objects_search_by_radius(long partition_mask, dword type_mask, void const *location, point3f const *position, real radius, long *objects, short maximum_count)
{
	short count = 0;
	if (!type_mask)
		type_mask = k_object_all_bits_mask;
	if (!partition_mask)
		partition_mask = NONE;
	short start_cluster = ((s_location const *)location)->cluster_index;
	short cluster_count = 0;
	short clusters[k_maximum_clusters];
	// The clusters that the sphere reaches from the starting one
	if (start_cluster != NONE)
	{
		if (radius > 0.0f)
		{
			++g_cluster_marks_storage.current_cluster_stamp;
			g_cluster_marks_storage.is_cluster_walk_active = true;
			cluster_count = structure_flood_from_sphere(start_cluster, position, radius, k_maximum_clusters, clusters);
			g_cluster_marks_storage.is_cluster_walk_active = false;
		}
		else
		{
			cluster_count = 1;
			clusters[0] = start_cluster;
		}
	}
	if (cluster_count > k_maximum_clusters)
		cluster_count = k_maximum_clusters;
	// The search stamp keeps an object's bounding sphere from being tested twice.
	++g_object_search_marks.stamp;
	g_object_search_marks.active = true;
	for (short i = 0; i < cluster_count; ++i)
	{
		short cluster = clusters[i];
		s_object_cluster_iterator colliding_iterator;
		s_object_cluster_iterator noncolliding_iterator;
		if (partition_mask & k_search_collidable_objects_flag)
		{
			s_object_cluster_reference *record = 0;
			for (long object_index = cluster_first_collidable_object(cluster, &record, &colliding_iterator);
				 object_index != NONE;
				 object_index = object_cluster_walk_next(g_partition_colliding_storage.data_references,
					 &colliding_iterator, &record))
			{
				if (!(type_mask & (1 << record->type)))
					continue;
				long slot = object_index & k_object_pool_index_mask;
				if (g_object_search_marks.marks[slot] == g_object_search_marks.stamp)
					continue;
				g_object_search_marks.marks[slot] = g_object_search_marks.stamp;
				// An object's center can lie outside the search sphere.
				real combined = record->radius + radius;
				real dx = record->center.x - position->x;
				real dy = record->center.y - position->y;
				real dz = record->center.z - position->z;
				if (dz * dz + dy * dy + dx * dx <= combined * combined)
				{
					if (count >= maximum_count)
					{
						g_object_search_marks.active = false;
						return count;
					}
					objects[count] = object_index;
					++count;
				}
			}
		}
		// Objects that cannot collide still count when their spheres touch.
		if (partition_mask & k_search_noncollidable_objects_flag)
		{
			s_object_cluster_reference *record = 0;
			for (long object_index = cluster_first_noncollidable_object(cluster, &record, &noncolliding_iterator);
				 object_index != NONE;
				 object_index = object_cluster_walk_next(g_partition_noncolliding_storage.data_references,
					 &noncolliding_iterator, &record))
			{
				if (!(type_mask & (1 << record->type)))
					continue;
				long slot = object_index & k_object_pool_index_mask;
				if (g_object_search_marks.marks[slot] == g_object_search_marks.stamp)
					continue;
				g_object_search_marks.marks[slot] = g_object_search_marks.stamp;
				real combined = record->radius + radius;
				vector3f delta;
				vector3d_from_points3d(position, &record->center, &delta);
				if (length_sq3f(&delta) <= combined * combined)
				{
					if (count >= maximum_count)
					{
						g_object_search_marks.active = false;
						return count;
					}
					objects[count] = object_index;
					++count;
				}
			}
		}
	}
	g_object_search_marks.active = false;
	return count;
}

#include "animation_state.h"
#include "channel_start_out_of_line.h"
#include <math.h>
struct s_render_model_default_nodes;

/* Repeating function animations advance one frame per 30 seconds of game time. */
#define k_function_animation_frames_per_second 0.033333335f

/* How a value of an object drives an animation */
enum
{
	_function_animation_value_picks_frame = 0,
	_function_animation_value_is_weight = 1,
};

/* A walk over the function animations of an animation graph: the current animation, the name of the object
   value that drives it, and how */
struct s_function_animation_walk
{
	c_animation_in_graph animation_id;
	long value_name;
	short kind;
	short unused_index;
	short entry_index;
};

/* Blends animations driven by named object values into selected node orientations.
   A value selects a frame (0 for first, 1 for last) or weights an animation that repeats with game time.
   Adding the object index to the tick count keeps identical objects from moving in step. */
// @retail 0xbd970 standard
void __stdcall object_apply_function_animations(long object_index, s_render_model_default_nodes *render_model, s_animation_state *state, long node_mask, long node_count, byte *orientations)
{
	s_function_animation_walk iterator;
	iterator.entry_index = NONE;
	c_animation_channel channel;
	for (;;)
	{
		s_graph_tag *graph = graph_tag_get(state->graph_tag_index);
		short index = iterator.entry_index + 1;
		if (index >= graph->function_animation_count)
			break;
		iterator.entry_index = index;
		s_graph_function_animation *entry = &graph->function_animations[index];
		iterator.animation_id = entry->animation_id;
		iterator.value_name = entry->value_name;
		iterator.kind = entry->kind;
		if (iterator.animation_id.index != NONE)
			animation_graph_request_variants(graph, iterator.animation_id);
		if (iterator.value_name && state->graph_tag_index != NONE &&
			channel_start_out_of_line(state, &channel, iterator.animation_id, NONE, NONE, NONE, NONE,
				k_channel_usual_flags | k_channel_interpolates_flag))
		{
			s_animation *animation = 0;
			if (channel.animation_id.index != NONE)
				animation = animation_graph_resolve_and_request(graph_tag_get(channel.graph_tag_index), channel.animation_id);
			real value;
			object_find_named_value(object_index, iterator.value_name, &value);
			if (iterator.kind == _function_animation_value_picks_frame)
			{
				channel.set_frame_position((animation->frame_count - 1) * value);
				channel.sample(render_model, 1.0f, (dword const *)node_mask, node_count,
					(real_quaternion_transform *)orientations, 0, object_index);
			}
			else if (iterator.kind == _function_animation_value_is_weight)
			{
				real frame = fmod((real)(dword)(g_game_time_globals->game_time + object_index) *
					g_game_time_globals->seconds_per_tick * k_function_animation_frames_per_second, (real)animation->frame_count);
				channel.set_frame_position(frame);
				channel.sample(render_model, value, (dword const *)node_mask, node_count,
					(real_quaternion_transform *)orientations, 0, object_index);
			}
		}
	}
}

// Recovers node orientations from matrices so animation can continue where physics left the nodes.
// A node's orientation is its rotation, position and scale relative to its parent node, or for a node without one to
// the object's root matrix. node_mask points to selection bits or is zero for all nodes. Does nothing for an object
// without stored orientations, a model or a render model.
// @retail 0xbfa40
void object_orientations_from_matrices(long object_index, long node_mask)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (OBJECT_DATUM_AT(object_index)->orientations_offset == NONE)
		return;
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	long model_index = definition->model_tag_index;
	if (model_index == NONE)
		return;
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
	if (model->render_model_index == NONE)
		return;
	transform4x3f *parent = 0;
	bool parent_mirrored = false;
	transform4x3f *matrices = (transform4x3f *)((byte *)object + object->node_matrices_offset);
	rigid_transform_scaled *orientations = (rigid_transform_scaled *)((byte *)object + object->orientations_offset);
	long count = (dword)(long)object->orientations_size / sizeof(rigid_transform_scaled);
	// The port can make room for more nodes than the model lists (object_new_from_placement). The loop below reads
	// each node's parent from the model, so the port limits the count to the model's node count.
	PORT_SET_IF(count > model->node_count, count, model->node_count);
	long parent_index = object->parent_index;
	if (parent_index != NONE)
	{
		parent = object_node_transform(parent_index, object->attached_node_index);
		s_object_common_datum *attachment_parent = OBJECT_DATUM_AT(parent_index);
		parent_mirrored = (attachment_parent->object_flags >> _object_is_mirrored_bit) & 1;
	}
	transform4x3f relative, root, inverse_parent, inverse_root;
	object_build_root_matrix(&object->position, &object->forward, &object->up,
		object->scale, (object->object_flags >> _object_is_mirrored_bit) & 1, parent, parent_mirrored, &root);
	matrix4x3_invert(&root, &inverse_root);
	for (long i = 0; i < count; ++i)
	{
		if (!node_mask || (((dword *)node_mask)[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask))))
		{
			short node_parent = model->nodes[i].parent_node_index;
			if ((dword)(long)node_parent != (dword)NONE) // unsigned, to match the original's code
			{
				matrix4x3_invert(&matrices[node_parent], &inverse_parent);
				matrix4x3_concatenate(&inverse_parent, &matrices[i], &relative);
				quaternion_from_matrix3x3(&relative.rotation, &orientations[i].rotation);
				orientations[i].position = relative.position;
				orientations[i].scale = relative.scale;
			}
			else
			{
				matrix4x3_concatenate(&inverse_root, &matrices[i], &relative);
				orientation_from_matrix4x3(&relative, &orientations[i]);
			}
		}
	}
}

// Samples the object's animation and animations driven by its named values into node orientations.
// Each type in the hierarchy can adjust them, base first. An active blend starts from the saved pose.
// node_mask points to the selection bits or is zero for all nodes.
// @retail 0xbdb60
void object_sample_animation_pose(long object_index, s_render_model_default_nodes *render_model, s_animation_state *state,
	long node_mask, long node_count, byte *orientations)
{
	// Nodes past the last selected one are not sampled.
	if (node_mask)
	{
		long highest = bit_vector_highest_set_bit((dword const *)node_mask, node_count);
		if (highest >= 0 && highest + 1 < node_count)
			node_count = highest + 1;
	}
	if (node_count)
	{
		c_animation_channel *channel = &state->channels[_animation_channel_base];
		if (state->graph_tag_index != NONE && channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
		{
			animation_graph_resolve_and_request(graph_tag_get(channel->graph_tag_index), channel->animation_id);
			state->sample((long)render_model, 1.0f, (dword const *)node_mask,
				(real_quaternion_transform *)orientations, 0, object_index, node_count);
		}
		object_apply_function_animations(object_index, render_model, state, node_mask, node_count, orientations);
		object_dispatch_adjust_node_orientations(object_index, node_mask, node_count, (long)orientations);
		if (state->pose_blend.duration_ticks && !(state->pose_blend.blend_flags & k_animation_blend_has_finished_flag))
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			s_blend_orientation *previous_orientations = (s_blend_orientation *)((byte *)object + object->previous_orientations_offset);
			animation_blend_node_orientations((s_blend_counter const *)&state->pose_blend,
				(short)node_count, (dword const *)node_mask, previous_orientations, (s_blend_orientation *)orientations);
		}
	}
}

// Pushes and spins an object: applies the velocity change and the spin to the movable bodies of its outermost parent, or
// to its own if it has none. Nothing happens unless the object and that parent both have a physics component.
// Only a hit on the component's main body, the one that gives the object its place, wakes the object that owns the
// component, requests its update after physics and stores both velocities on it.
// @retail 0xb7880
void __stdcall object_apply_impulse(long object_index, long node_index, point3f const *point,
	vector3f const *velocity_change, vector3f const *spin)
{
	long owner_index;
	vector3f linear, angular;
	if (physlib_object_apply_impulse(object_index, node_index, point, velocity_change, spin,
		&owner_index, &linear, &angular))
	{
		s_object_common_datum *owner =
			((s_object_header_datum *)g_object_headers->data)[owner_index & k_object_pool_index_mask].object;
		/* by its offset, to match the original's code */
		*((byte *)owner + offsetof(s_object_common_datum, motion_state_flags)) &= ~(long)k_motion_at_rest;
		object_wake_with_parents(owner_index);
		object_request_late_update(owner_index);
		owner->linear_velocity = linear;
		owner->angular_velocity = angular;
	}
}

// Moves and turns an object. A NULL point keeps the position. A NULL forward keeps both axes.
// Supply up with forward. A position beyond the limits of the world is rejected unless the object is attached to
// another. The turn still takes effect. The rejection also requests the object's deletion, except for a replicated
// object on a distributed client.
// @retail 0xb75a0
inline void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool forces_physics_update)
{
	point3f saved_point;
	vector3f saved_forward, saved_up;
	point3f *position_copy = 0;
	vector3f *forward_copy = 0;
	vector3f *up_copy = 0;
	if (point)
	{
		saved_point = *point;
		position_copy = &saved_point;
	}
	if (forward)
	{
		saved_forward = *forward;
		forward_copy = &saved_forward;
	}
	if (up)
	{
		saved_up = *up;
		up_copy = &saved_up;
	}
	// The callbacks of the object's types can adjust the copies before the move is made.
	object_dispatch_adjust_move(object_index, (long)position_copy, (long)forward_copy, (long)up_copy);
	// Nodes and bounds follow the move. Objects already in clusters rejoin them.
	// The bodies follow too, with three exceptions. The bodies of a
	// machine follow only with force. Bodies that an animation moves (point tracking) never follow. Bodies with locked
	// rotation do not follow a turn without a position.
	if (!object_set_placement(object_index, position_copy, forward_copy, up_copy, location,
		/* update */ true, /* physics */ true, /* force */ forces_physics_update, /* keep_partition */ false))
	{
		// A client leaves the deletion of a replicated object to the host.
		bool replicated_on_client = false;
		if (g_current_game->simulation_mode == _simulation_distributed_client)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			replicated_on_client = object->replication_entity_index != NONE;
		}
		if (!replicated_on_client)
			object_request_deletion(object_index);
	}
	object_wake_with_parents(object_index);
}

// Returns node matrices for drawing. If a selected mesh section needs a node left out of the last pose,
// the object can sample all these deferred nodes and update input_matrices in place. Unit overlays such as
// lip motion use a shared copy that the next unit with overlays overwrites. Eye movement changes the matrices
// that are returned, input_matrices or that copy.
// @retail 0xbd610
transform4x3f const *__stdcall object_nodes_complete_for_rendering(long object_index, byte const *region_sections,
	transform4x3f const *input_matrices)
{
	transform4x3f const *result = input_matrices;
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	if (header->object->orientations_offset != NONE && !object_is_settling_after_creation(object_index))
	{
		s_object_common_datum *object = (s_object_common_datum *)object_get(object_index);
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		long model_index = definition->model_tag_index;
		if (model_index != NONE)
		{
			s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
			s_animation_state *state = (s_animation_state *)((byte *)object + object->animation_state_offset);
			long node_count = object->orientations_size / sizeof(rigid_transform_scaled);
			s_render_model_tag_view *render_model =
				(s_render_model_tag_view *)g_tag_instances[model->render_model_index & k_tag_index_mask].bytes;
			rigid_transform_scaled *object_orientations = (rigid_transform_scaled *)((byte *)object + object->orientations_offset);
			bool needs_sampling = false;
			dword rebuild_mask[k_animation_node_mask_words];
			memcpy(rebuild_mask, model->deferred_node_mask, sizeof(rebuild_mask));
			transform4x3f const *final_matrices = input_matrices;
			transform4x3f *matrices = 0;
			rigid_transform_scaled *orientations = 0;
			// Check whether any selected section needs deferred nodes. Reread the object through its header to match
			// the original's code.
			if ((bool)((object->object_flags >> _object_has_deferred_nodes_bit) & 1) &&
				!((bool)((header->object->object_flags >> _object_keeps_node_orientations_bit) & 1)) &&
				(!((1 << definition->object_type) & k_object_biped_flag) || !((s_biped_record *)header->object)->ragdoll_mode))
			{
				for (long region_index = 0; !needs_sampling && region_index < render_model->region_count; ++region_index)
				{
					byte section_index = region_sections[region_index];
					if (section_index != k_no_render_model_section && bit_vector_has_bit(model->deferred_section_mask, section_index))
						needs_sampling = true;
				}
				if (needs_sampling)
				{
					dword_flag_set(&object->object_flags, _object_has_deferred_nodes_bit, false);
					object_sample_animation_pose(object_index, (s_render_model_default_nodes *)render_model, state,
						(long)model->deferred_node_mask, node_count, (byte *)object_orientations);
					orientations = object_orientations;
					matrices = (transform4x3f *)input_matrices;
					final_matrices = input_matrices;
				}
			}
			// Speech and other overlays work on copies and add their nodes to those to rebuild.
			if (((1 << header->type) & k_object_unit_mask) &&
				(unit_animation_periodic_layer_active(object_index) || unit_animation_channel_blend_active(object_index)))
			{
				memcpy(g_scratch_pose.orientations, object_orientations, node_count * sizeof(rigid_transform_scaled));
				memcpy(g_overlay_node_matrices.matrices, input_matrices, node_count * sizeof(transform4x3f));
				unit_animation_channel_blend_sample(object_index, state, (long)render_model, 0,
					node_count, (real_quaternion_transform *)g_scratch_pose.orientations, (byte *)rebuild_mask);
				unit_animation_periodic_layer_sample(object_index, state, (long)render_model, 0,
					node_count, (real_quaternion_transform *)g_scratch_pose.orientations, (byte *)rebuild_mask);
				matrices = g_overlay_node_matrices.matrices;
				final_matrices = g_overlay_node_matrices.matrices;
				orientations = g_scratch_pose.orientations;
			}
			// The matrices of the nodes to rebuild, each below its parent
			if (matrices && orientations)
			{
				for (long node = 1; node < node_count; ++node)
				{
					if (bit_vector_test(rebuild_mask, node))
					{
						s_render_model_node *render_node = TABLE_ENTRY(s_render_model_node, render_model->nodes, node);
						matrix4x3_from_rigid_transform(&matrices[node], &orientations[node]);
						matrix4x3_concatenate(&matrices[render_node->parent_node_index], &matrices[node], &matrices[node]);
					}
				}
				result = matrices;
			}
			// Eye movement uses the original deferred node mask.
			if (final_matrices && ((1 << header->type) & k_object_unit_mask))
				unit_eyes_look_at_target(object_index, model->deferred_node_mask, node_count, (transform4x3f *)final_matrices);
		}
	}
	return result;
}

#include "quaternion_and_segment_math.h"

enum
{
	/* in g_object_animation_sample_mask_initialized: set before the first pose is sampled. Nothing else reads it. */
	k_object_animation_mask_initialized_flag = 1,
	/* in s_animation::internal_flags: the clip places the root node in the world, not relative to the object */
	_animation_clip_absolute_root_bit = 1
};
dword g_object_animation_sample_mask_initialized;
extern real_quaternion_transform *g_real_math_identity_transform;
void __stdcall physlib_component_update_node_matrices(byte *component, dword *mask, real height_offset);
real biped_ragdoll_get_node_offset(long object_index);
void render_model_get_default_orientations(s_render_model_tag_view const *definition, rigid_transform_scaled *orientations);
bool object_has_animation_state(long object_index);

// Redeclare s_bit_vector from object_baked_lighting.cpp without noinline on invert_all_bits
// and clear_bits_from to match the original's code.
#define s_pose_bit_vector_view s_bit_vector
struct s_pose_bit_vector_view
{
	dword bits[k_animation_node_mask_words];
	void invert_all_bits();
	void clear_bits_from(long count);
	bool is_empty() const;
};
#undef s_pose_bit_vector_view

bool animation_state_has_animation(s_animation_state const *state);

void object_dispatch_adjust_root_matrix(long object_index, long matrices);

void __stdcall matrix4x3_from_rigid_transform(transform4x3f *out, rigid_transform_scaled const *orientation);
bool simulation_object_get_smoothed_position(long index, vector3f *position);
bool simulation_object_get_smoothed_orientation(long index, vector3f *forward, vector3f *up);

// Builds an object's node matrices, its joints in the world, from its pose, its placement and the parent it is
// attached to. Nodes that physics has placed keep their matrices. Without a render model there is no pose, and only
// the root is built. A biped with a frozen ragdoll keeps all its matrices.
// @retail 0xbd090
void __stdcall object_nodes_build_from_pose(long object_index)
{
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_object_common_datum *object = header->object;
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	long node_count = (dword)object->node_matrices_size / sizeof(transform4x3f);
	transform4x3f *matrices = (transform4x3f *)((byte *)object + object->node_matrices_offset);
	dword_flag_set(&object->object_flags, _object_has_deferred_nodes_bit, false);
	bool stores_orientations = true;
	if (((1 << definition->object_type_low) & k_object_biped_flag) &&
		((s_biped_record *)OBJECT_DATUM_AT(object_index))->ragdoll_mode == _ragdoll_frozen)
		return;
	// Physics goes first. It writes the matrices of the nodes that its bodies place. It also fills in their missing
	// ancestors below the root from the default pose. It marks all of these in physics_mask, and the matrices of marked
	// nodes are not built again below.
	dword physics_mask[k_animation_node_mask_words];
	memset(physics_mask, 0, ((node_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
	long component_index = object->physlib_component_index;
	if (component_index != NONE && (bool)((object->rigid_body_flags >> (long)_object_physics_active_bit) & 1))
	{
		byte *component = g_physlib_components->data + (component_index & k_record_pool_index_mask) * sizeof(s_physlib_component);
		real height_offset = ((1 << definition->object_type_low) & k_object_biped_flag) ?
			biped_ragdoll_get_node_offset(object_index) : 0.0f;
		physlib_component_update_node_matrices(component, physics_mask, height_offset);
	}
	// Where the orientations go: into the object, or into a shared buffer if it does not keep them.
	// current is the same object, looked up again.
	s_object_common_datum *current = OBJECT_DATUM_AT(object_index);
	rigid_transform_scaled *orientations;
	if (current->orientations_offset != NONE)
		orientations = (rigid_transform_scaled *)((byte *)object + object->orientations_offset);
	else
	{
		orientations = g_scratch_pose.orientations;
		stores_orientations = false;
	}
	long model_index = definition->model_tag_index;
	s_model_tag_view *model = 0;
	long render_model_index = NONE;
	if (model_index != NONE)
	{
		model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
		render_model_index = model->render_model_index;
	}
	if (render_model_index != NONE)
	{
		s_render_model_tag_view *render_model =
			(s_render_model_tag_view *)g_tag_instances[render_model_index & k_tag_index_mask].bytes;
		transform4x3f const *parent = 0;
		bool parent_mirrored = false;
		bool root_absolute = false;
		long parent_index = object->parent_index;
		if (parent_index != NONE)
		{
			parent = object_node_transform(parent_index, object->attached_node_index);
			parent_mirrored = (bool)((((s_object_common_datum *)object_get(parent_index))->object_flags >> _object_is_mirrored_bit) & 1);
		}
		// The pose, from the default orientations and the animation
		if (!((bool)((current->object_flags >> _object_keeps_node_orientations_bit) & 1))
			&& (!((1 << definition->object_type_low) & k_object_biped_flag) || !((s_biped_record *)current)->ragdoll_mode))
		{
			render_model_get_default_orientations(render_model, orientations);
			if (object_has_animation_state(object_index) && !object_is_settling_after_creation(object_index))
			{
				s_animation_state *state = (s_animation_state *)((byte *)object + object->animation_state_offset);
				if (state->graph_tag_index != NONE)
				{
					if (!(g_object_animation_sample_mask_initialized & k_object_animation_mask_initialized_flag))
						g_object_animation_sample_mask_initialized |= k_object_animation_mask_initialized_flag;
					dword *sample_mask = 0;
					// Only objects that store orientations leave out the nodes that the model defers.
					// The flag below lets object_nodes_complete_for_rendering sample them if needed for drawing.
					if (stores_orientations && !((s_bit_vector const *)model->deferred_node_mask)->is_empty())
					{
						memcpy(g_sampled_node_mask.mask, model->deferred_node_mask, sizeof(g_sampled_node_mask.mask));
						((s_bit_vector *)g_sampled_node_mask.mask)->invert_all_bits();
						((s_bit_vector *)g_sampled_node_mask.mask)->clear_bits_from(node_count);
						sample_mask = g_sampled_node_mask.mask;
					}
					object_sample_animation_pose(object_index, (s_render_model_default_nodes *)render_model, state,
						(long)sample_mask, node_count, (byte *)orientations);
					dword_flag_set(&object->object_flags, _object_has_deferred_nodes_bit, sample_mask != 0);
					// The base clip alone decides whether the root is absolute, even for poses from other channels.
					if (state->graph_tag_index != NONE && animation_state_has_animation(state))
						root_absolute = (bool)((state->channels[_animation_channel_base].animation_channel_get_clip()->
							internal_flags >> (long)_animation_clip_absolute_root_bit) & 1);
				}
			}
		}
		if (!render_model->node_count)
			orientations[0] = *(rigid_transform_scaled *)g_real_math_identity_transform;
		// An absolute root gives its own world transform. Otherwise the root pose is relative
		// to the object's placement, including its attachment to a parent.
		if (!bit_vector_test(physics_mask, 0))
		{
			if (root_absolute)
				matrix4x3_from_rigid_transform(matrices, &orientations[0]);
			else
			{
				point3f position = object->position;
				vector3f forward = object->forward;
				vector3f up = object->up;
				// Bit 0 of smoothing_flags is set while an object that the network has moved is shown on its way from the
				// old place to the new one. An attached object is always shown at its own place.
				if (object->replication_entity_index != NONE && (object->smoothing_flags & 1))
				{
					point3f position_result;
					if (simulation_object_get_smoothed_position(object_index, (vector3f *)&position_result))
						position = position_result;
					vector3f forward_result, up_result;
					if (simulation_object_get_smoothed_orientation(object_index, &forward_result, &up_result))
					{
						forward = forward_result;
						up = up_result;
					}
				}
				transform4x3f base, root;
				object_build_root_matrix(&position, &forward, &up, object->scale,
					(bool)((object->object_flags >> _object_is_mirrored_bit) & 1), parent, parent_mirrored, &base);
				matrix4x3_from_rigid_transform(&root, &orientations[0]);
				matrix4x3_concatenate(&base, &root, matrices);
			}
			object_dispatch_adjust_root_matrix(object_index, (long)matrices);
		}
		// The matrices of the other nodes, each below its parent
		if (render_model->node_count > 0)
		{
			for (long node = 1; node < render_model->node_count; node++)
			{
				s_render_model_node *render_node = TABLE_ENTRY(s_render_model_node, render_model->nodes, node);
				if (!bit_vector_test(physics_mask, node))
				{
					matrix4x3_from_rigid_transform(&matrices[node], &orientations[node]);
					matrix4x3_concatenate(&matrices[render_node->parent_node_index], &matrices[node], &matrices[node]);
				}
			}
		}
	}
	else // Without a render model, only the root is rebuilt.
	{
		transform4x3f const *parent = 0;
		bool parent_mirrored = false;
		if (object->parent_index != NONE)
		{
			parent = object_node_matrix(object_get(object->parent_index), object->attached_node_index);
			parent_mirrored = (bool)((((s_object_common_datum *)object_get(object->parent_index))->object_flags >> _object_is_mirrored_bit) & 1);
		}
		object_build_root_matrix(&object->position, &object->forward, &object->up,
			object->scale, (bool)((object->object_flags >> _object_is_mirrored_bit) & 1), parent, parent_mirrored, matrices);
	}
}

__declspec(align(16)) s_scratch_pose g_scratch_pose;

s_overlay_node_matrices g_overlay_node_matrices;

s_sampled_node_mask g_sampled_node_mask;
