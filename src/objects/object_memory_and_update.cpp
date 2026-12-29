// @flags /O2 /Ob1 /Gr
/* An object's life in memory and its two updates in each tick. Every object has a header, which stays in its
   slot, and data, which can move in memory.
   Storage: object_allocate, object_memory_append and object_free. objects_collect_garbage deletes discarded
   objects to win back space.
   Updates: object_tick_before_physics and object_update_after_physics, near the end.
   The short functions between them set an object's flags, find its place in the map, request the resources that
   it needs, give and take its scenario name, find it by its identifier, wake it, reconnect its lights, create its
   widgets, create and release its attachments and tell who owns it and whether it is tied to a player. */
#include "object_kinds.h"
#include "scenario_named_objects.h"
#include "object_search_marks.h"
#include "unit_record.h"

#include "base_definitions.h"
#include "globals.h"
#include "object_memory_and_update.h"
#include "object_iterator.h"
#include "loop_allocator.h"
#include "animation_state.h"
#include "object_queries.h"
#include "bit_vector.h"
#include "placement_identifier.h"
#include <string.h>

#include "object_transforms.h"
#include "breakable_surface_groups.h"
#include "structure_location.h"
#include "collision_bsp_queries.h"
#include "record_pool.h"
#include "resource_requests.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "model_tag.h"
#include "damage_report.h"
#include "animation_sampling.h"
#include "biped_platform_contact.h"
#include "game_loop.h"
#include "object_lifecycle.h"
#include "ai.h"
#include "swarm_garbage_collection.h"
#include "ai_actor_removal.h"
#include "object_attachment.h"
#include "object_base_type.h"
#include "object_nodes_access.h"
#include "object_dispatch.h"
#include "object_widgets.h"
#include "simulation_entity_create.h"
#include "physlib_components.h"
#include "object_dispatch_sse.h"
#include "dynamic_lights.h"
#include "simulation_objects.h"
#include "damage.h"
#include "effect_instances.h"
#include "contrail_points.h"
#include "campaign_players.h"
#include "port_differences.h"

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

#define OBJECT_HEADER_GET(index) (&((s_object_header_datum *)g_object_headers->data)[(index) & k_object_pool_index_mask])

// The number of 32-bit words in a mask with one bit for each node (joint) of a model.
#define NODE_MASK_WORDS(count) (((count) + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift)

enum
{
	_component_has_movable_body_bit = 15,  // the bit of k_physlib_component_has_movable_body_flag
	k_object_smoothing_active = 1  // in smoothing_flags: the displayed position or orientation is being smoothed
};

// Sets whether the object and its shadow skip distance fading. The flag also requests detail level 5,
// the highest. First-person models request level 4. The renderer can fall back to a previous level.
// @retail 0xbbf40
void object_set_never_fades(long object_index, bool never_fades)
{
	if (object_index != NONE)
	{
		dword *flags = &OBJECT_DATUM_AT(object_index)->object_flags;
		SET_FLAG(*flags, _object_never_fades_bit, never_fades);
	}
}

// Sets whether the object is drawn in the lighting that scripts set up for all such objects.
// Without the flag it has light stored in the level or sampled where it is. An attached object without stored
// light is drawn in the lighting worked out for its root, the topmost parent.
// @retail 0xbbf80
void object_set_uses_scripted_lighting(long object_index, bool use_scripted_lighting)
{
	if (object_index != NONE)
	{
		dword *flags = &OBJECT_DATUM_AT(object_index)->object_flags;
		SET_FLAG(*flags, _object_uses_scripted_lighting_bit, use_scripted_lighting);
	}
}

// Sets whether the object asks to join every cluster (region of the level) when it connects to the map.
// @retail 0xbc150
void object_set_in_all_clusters(long object_index, bool in_all_clusters)
{
	if (object_index != NONE)
	{
		dword *flags = &OBJECT_DATUM_AT(object_index)->object_flags;
		SET_FLAG(*flags, _object_all_clusters_bit, in_all_clusters);
	}
}

// Finds the object's map location and returns true if it has a cluster (region of the level).
// Tries the bounding sphere's center, then the first leaf (end of a branch) that a walk through the level's
// geometry tree lists for the sphere. Only if the walk lists none does it try the object's position.
// @retail 0xbf510
bool object_find_location(long object_index, s_location *location)
{
	s_bsp_sphere_hits hits;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	point3f const *center = &object->world_bounding_sphere_center;
	location_find_for_position(location, center);
	if (location->cluster_index == NONE)
	{
		// The sphere query needs the tree behind the level's collision surfaces.
		collision_bsp_sphere_gather_hits(g_structure_collision_bsp, 0, 0, center,
			object->world_bounding_sphere_radius, &hits);
		if (hits.touched_leaves.count)
			location_from_leaf(location, hits.touched_leaves.indices[0]);
		else
			location_find_for_position(location, &object->position);
	}
	return location->cluster_index != NONE;
}

// Sets a flag by which collision tests that ask for it leave the object out.
// @retail 0xbc100
void object_set_collision_exclusion(long object_index, bool excluded)
{
	if (object_index != NONE)
	{
		dword *flags = &OBJECT_DATUM_AT(object_index)->object_flags;
		SET_FLAG(*flags, _object_collision_exclusion_bit, excluded);
		object_refresh_cluster_record(object_index);
	}
}

// Points to the predicted resources in an object's tag: the bitmaps, sounds and geometry that it will need.
// The tag declares this list as a generic array.
#define OBJECT_PRELOAD_LIST(index) \
	((s_predicted_resource_block const *)&((s_object_definition *)g_tag_instances[(index) & k_tag_index_mask].bytes)->preload_list)

/* Requests the resources that the object's tag lists and returns true if the geometry, lighting and sounds
   among them are ready. A definition of NONE gives true.
   With skip_bitmaps it leaves out all bitmaps and takes only the first detail level of each version of a model
   region. Otherwise every section of a model must be ready, and so must the lightmap bitmaps, which hold the
   level's baked light. A level without a matching lightmap and an entry without a bitmap count as ready.
   Ordinary textures are requested but can finish loading later.
   Sounds are only checked, never requested. The cache must report a finished read for the first chunk
   of each variation. Even a short read counts. */
// @retail 0xbbe00
bool object_definition_request_resources(long definition_index, bool skip_bitmaps)
{
	bool result = true;
	if (definition_index != NONE)
	{
		if (skip_bitmaps)
		{
			s_predicted_resource_block const *block = OBJECT_PRELOAD_LIST(definition_index);
			result = predicted_resources_request(block, _predicted_resources_without_bitmaps);
		}
		else
		{
			s_predicted_resource_block const *block = OBJECT_PRELOAD_LIST(definition_index);
			result = predicted_resources_request(block, _predicted_resources_prioritize_textures);
		}
	}
	return result;
}

enum
{
	// The level of a collection says why it runs.
	_garbage_forced = 0,  // a script asks for it, and objects in a player's sight can go too
	_garbage_requested = 1,  // a script asks for it
	_garbage_active_limit = 2,  // too many objects on the garbage list are active
	_garbage_low_memory = 3,  // object memory or headers run short
	k_low_memory_only = 1 << _garbage_low_memory,
	k_all_garbage_levels = (1 << (_garbage_low_memory + 1)) - 1,

	// Object memory takes a megabyte. Low-memory collection starts with about 5% of the memory or headers left.
	// It aims for 10% free at the end of both pools and counts a shortage below 2.5% in either as critical.
	k_start_collection_bytes = 0xcccc,
	k_continue_collection_bytes = 0x19999,
	k_critical_bytes = 0x6666,
	k_start_collection_headers = 0x66,
	k_continue_collection_headers = 0xcc,
	k_critical_headers = 0x33,
	// Collection for the active limit starts at 50 active objects on the list and aims to reduce the count to 30.
	k_start_active_garbage = 0x32,
	k_stop_active_garbage = 30,
	k_garbage_scratch_size = 0x2800,
	k_garbage_unused_buffer_size = 0x200
};

// What garbage_gather_objects writes to the scratch buffer.
struct s_garbage_object_list
{
	dword count;
	long indices[k_object_capacity];
};

// Tells whether a garbage collection still has to go on. One that a script requested runs to completion. An automatic
// one checks the active garbage count again, or the space after the last block and the last occupied header.
// Writes true to *critical_out only for a critical shortage during low-memory collection.
// @retail 0xbf1c0
bool garbage_collection_must_go_on(long level, bool *critical_out)
{
	bool critical = false;
	bool result;
	if (level > _garbage_requested)
	{
		if (level != _garbage_active_limit)
		{
			s_loop_allocator *loop = g_object_memory;
			long used;
			if (!loop->last)
				used = 0;
			else
				used = (byte *)loop->last + loop->last->size - loop->base;
			long remaining = loop->size - used;
			long headers_after_last_occupied = g_object_headers->maximum_count - g_object_headers->high_water_index;
			result = remaining < k_continue_collection_bytes ||
				headers_after_last_occupied < k_continue_collection_headers;
			critical = remaining < k_critical_bytes ||
				headers_after_last_occupied < k_critical_headers;
		}
		else
			result = g_object_globals->active_garbage_count > k_stop_active_garbage;
	}
	else
		result = true;
	*critical_out = critical;
	return result;
}

// Lists the objects on the garbage list that have no parent, from the newest to the oldest.
// Deletion takes them from the other end, so the oldest go first.
// A distributed client (a console in a game that another one hosts) leaves out the objects that the host
// replicates.
// @retail 0xbf240
void __stdcall garbage_gather_objects(long level, s_garbage_object_list *buffer, long size)
{
	buffer->count = 0;
	long index = g_object_globals->first_garbage_index;
	while (index != NONE && buffer->count < (long)k_object_capacity)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(index);
		bool replicated = false;
		if (g_current_game->simulation_mode == _simulation_distributed_client)
			replicated = object->replication_entity_index != NONE;
		if (!replicated && object->parent_index == NONE)
			buffer->indices[buffer->count++] = index;
		index = object->next_garbage_index;
	}
}

// Moves the objects together in memory, so that the free space is in one piece. Returns zero deletions.
// @retail 0xbf360
long __stdcall garbage_compact_memory(long level, void *buffer, long size, bool *again,
	void *unused, long unused_size)
{
	loop_compact(g_object_memory);
	return 0;
}

// Takes the next object off the gathered list and deletes it with its children if its cleanup time has come and
// no player could notice. Returns one if it deletes the object and zero otherwise.
// object_is_seen_by_player judges by visible clusters, distance and aim and does not test the line of sight.
// Forced collection skips this test. For the active limit an inactive object stays, but inactive children go
// with their parent. A distributed client detaches children that the host replicates and leaves them to the host.
// Sets again if more entries remain.
// @retail 0xbf2c0
long __stdcall garbage_delete_next_object(long level, void *buffer, long size, bool *again,
	void *unused, long unused_size)
{
	long result = 0;
	s_garbage_object_list *entries = (s_garbage_object_list *)buffer;
	if ((long)entries->count > 0)
	{
		long object_index = entries->indices[--entries->count];
		s_object_header_datum *header = OBJECT_HEADER_GET(object_index);
		bool remove = true;
		if (g_game_time_globals->game_time < header->object->garbage_time)
			remove = false;
		if (level == _garbage_active_limit && !(header->flags & k_object_header_active))
			remove = false;
		if ((level == _garbage_forced || !object_is_seen_by_player(object_index)) && remove)
		{
			object_garbage_update(object_index, false, NONE);
			object_prepare_for_freeing(object_index, true);
			object_free_with_children(object_index, true);
			result = 1;
		}
	}
	*again = (long)entries->count > 0;
	return result;
}

// The two functions of a step. Each action returns its own count of removals. Deleting a garbage root
// counts as one even when its children go with it.
typedef void (__stdcall *object_gc_gather)(long level, void *buffer, long size);
typedef long (__stdcall *object_gc_action)(long level, void *buffer, long size, bool *again,
	void *unused, long unused_size);

// One step of a collection. It runs for the levels whose bits are set in levels.
// gather, if the step has one, fills the scratch buffer once. The action can then ask for another turn with the
// same buffer. No action uses the second buffer.
struct s_object_gc_step
{
	dword levels;
	bool critical_only;
	object_gc_gather gather;
	object_gc_action action;
};

// The steps in order. Only low-memory collection compacts memory. It can do so before and after garbage
// removal if the shortage persists. Only a critical shortage then removes swarms (groups of small creatures)
// and other characters.
s_object_gc_step g_object_garbage_collection_table[] =
{
	{k_low_memory_only, false, 0, garbage_compact_memory},
	{k_all_garbage_levels, false, (object_gc_gather)garbage_gather_objects, garbage_delete_next_object},
	{k_low_memory_only, false, 0, garbage_compact_memory},
	{k_low_memory_only, true, 0, garbage_delete_swarms},
	{k_low_memory_only, true, (object_gc_gather)ai_importance_list_build, garbage_remove_next_ai_entry},
	{0, false, 0, 0}
};

// Collects garbage on request, when memory runs low or when too many garbage objects are active.
// A script request takes precedence. Collection for low memory can move surviving objects in memory.
// @retail 0xbf380
void objects_collect_garbage()
{
	byte unused[k_garbage_unused_buffer_size];
	byte scratch[k_garbage_scratch_size];
	long level = NONE;
	s_object_globals *globals = g_object_globals;
	// The two request levels are numbered so a forced request selects zero.
	if (globals->garbage_collection_requested)
		level = !globals->force_garbage_collection;
	else
	{
		long used;
		if (!g_object_memory->last)
			used = 0;
		else
			used = (byte *)g_object_memory->last +
				g_object_memory->last->size - g_object_memory->base;
		// The initial 5% check counts all unused headers, including gaps below the high water mark.
		if (g_object_memory->size - used <= k_start_collection_bytes ||
			k_object_capacity - g_object_headers->actual_count <= k_start_collection_headers)
			level = _garbage_low_memory;
		else if (g_object_globals->active_garbage_count >= k_start_active_garbage)
			level = _garbage_active_limit;
	}

	// Recheck the reason for automatic collection before each action, even a single deletion.
	if (level != NONE)
	{
		bool critical = false;
		bool again;
		bool gathered = false;
		s_object_gc_step *entry = g_object_garbage_collection_table;
		for (;;)
		{
			bool has_action = false;
			if (entry->action)
				has_action = true;
			if (!has_action)
			{
				g_object_globals->garbage_collection_requested = 0;
				g_object_globals->force_garbage_collection = 0;
				return;
			}
			if (!garbage_collection_must_go_on(level, &critical))
			{
				g_object_globals->garbage_collection_requested = 0;
				g_object_globals->force_garbage_collection = 0;
				return;
			}

			// Save swarm and AI removal for a critical shortage.
			bool advance = true;
			if ((entry->levels & (1 << level)) && (!entry->critical_only || critical))
			{
				if (!gathered)
				{
					if (entry->gather)
						entry->gather(level, scratch, sizeof(scratch));
					gathered = true;
				}
				again = false;
				entry->action(level, scratch, sizeof(scratch), &again, unused, sizeof(unused));
				advance = !again;
			}
			if (advance)
			{
				entry++;
				gathered = false;
			}
		}
	}
	g_object_globals->garbage_collection_requested = 0;
	g_object_globals->force_garbage_collection = 0;
}

// Lets an object's type change its finished node matrices, when it has an animated model.
// @retail 0xbe1d0
void object_adjust_node_matrices(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition =
		(s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	if (definition->model_tag_index != NONE)
	{
		s_model_tag_view *model =
			(s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
		if (model->render_model_index != NONE && model->animation_graph_index != NONE)
		{
			long count;
			transform4x3f *nodes = object_nodes_get(object_index, &count);
			object_dispatch_adjust_node_matrices(object_index, count, (long)nodes);
		}
	}
}

/* Requests resources for the object and its descendants and returns true if every definition
   reports that its resources are ready. Calls object_definition_request_resources for each
   definition even if an earlier request failed. An object index of NONE gives true. */
// @retail 0xbbec0 standard
bool __stdcall object_request_resources(long object_index, bool skip_bitmaps)
{
	bool result = true;
	if (object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		long child_index;

		result = object_definition_request_resources(object->definition_index, skip_bitmaps) & 1;
		for (child_index = object->first_child_index; child_index != NONE; child_index = object->next_sibling_index)
		{
			object = OBJECT_DATUM_AT(child_index);
			result &= object_request_resources(child_index, skip_bitmaps);
		}
	}
	return result;
}

// Requests the resources that the object's tag lists, with the bitmaps, and returns true if the geometry,
// lighting and sounds among them are ready. Ordinary textures can finish loading later. NONE gives true.
// object_definition_request_resources does the same without skip_bitmaps and says what counts as ready.
// @retail 0xbbe60
bool object_definition_request_with_bitmaps(long definition_index)
{
	bool result = true;
	if (definition_index != NONE)
	{
		s_predicted_resource_block const *block = OBJECT_PRELOAD_LIST(definition_index);
		result = predicted_resources_request(block, _predicted_resources_prioritize_textures);
	}
	return result;
}

// Requests the resources that the object's tag lists, without the bitmaps, and returns true if the geometry,
// vertex colors and sounds among them are ready. NONE gives true.
// Higher detail levels and later sound chunks need not be ready: it takes the first detail level of each version
// of a model region and checks the first chunk of each sound variation. Sounds are never requested here, and
// missing geometry gives false even if the geometry cache has no room to note the request.
// @retail 0xbbe90
bool object_definition_request_without_bitmaps(long definition_index)
{
	bool result = true;
	if (definition_index != NONE)
	{
		s_predicted_resource_block const *block = OBJECT_PRELOAD_LIST(definition_index);
		result = predicted_resources_request(block, _predicted_resources_without_bitmaps);
	}
	return result;
}

// Reads the player, object and team stored as the object's damage owner.
// object_get_damage_owner also checks for a driver or a controlled unit.
// @retail 0xbc190
void object_get_owner(long object_index, s_damage_owner *owner)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	owner->object_index = object->owner_object_index;
	owner->player_index = object->credited_player_index;
	owner->team = object->owner_team;
}

// Checks whether an object holds an animation state.
// @retail 0xbf5a0
bool object_has_animation_state(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long result = object->animation_state_offset != NONE;
	return result != 0;
}

// Checks whether an object keeps the orientations of its nodes.
// @retail 0xbf5d0
bool object_stores_pose(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long result = object->orientations_offset != NONE;
	return result != 0;
}

// Marks a slot with the stamp of a search and returns true only for the first visit to this slot.
// Every search has a new stamp, so old marks need no clearing.
static __forceinline bool object_mark_for_search(long index, long stamp)
{
	bool result = false;
	if (g_object_search_marks.marks[index] != stamp)
	{
		g_object_search_marks.marks[index] = stamp;
		result = true;
	}
	return result;
}

// Marks an object as seen in the current search and returns true only on the first visit.
// @retail 0xbec70
bool object_mark_once(long object_index)
{
	return object_mark_for_search(object_index & k_object_pool_index_mask, g_object_search_marks.stamp);
}

// Gives a scenario object name to an object, when no other object bears it.
// @retail 0xbf050
void object_claim_scenario_name(long object_index, short name_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (g_object_indices_by_name[name_index] == NONE)
	{
		g_object_indices_by_name[name_index] = object_index;
		object->name_index = name_index;
	}
}

// Takes an object out of a chain of siblings that starts at the given link.
// @retail 0xbe650
void object_sibling_list_unlink(long *list, long object_index)
{
	while (*list != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(*list);
		if (*list == object_index)
		{
			*list = object->next_sibling_index;
			object->next_sibling_index = NONE;
			break;
		}
		list = &object->next_sibling_index;
	}
}

// Takes the scenario object name away from an object.
// @retail 0xbf090
void object_release_scenario_name(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if (object->name_index != NONE)
	{
		// This view exposes the scenario's object name count.
		s_scenario_name_table *scenario = (s_scenario_name_table *)g_scenario;
		object->name_index = NONE;
		for (short i = 0; i < scenario->object_name_count; i++)
		{
			if (g_object_indices_by_name[i] == object_index)
				g_object_indices_by_name[i] = NONE;
		}
	}
}

// Builds the matrices of an object's nodes, the joints of its model, from its pose, its placement and its parent.
// Defined in object_transforms.cpp.
void __stdcall object_nodes_build_from_pose(long object_index);

// Creates the object's widgets (antennas, cloth and liquids) and the lights, looping sounds, effects and
// contrails that its tag attaches to it. Projectiles get no widgets. A widget that fails to start is left out.
// An attachment that fails to start keeps its slot, with an index of NONE.
// An attached beam, lens flare or liquid gets no instance here.
// @retail 0xbe690
void object_widgets_and_attachments_new(long object_index)
{
	s_object_header_datum *header = OBJECT_HEADER_GET(object_index);
	if (header->type != _object_kind_projectile)
		object_widgets_new(object_index);
	else
		header->object->widget_head = NONE;
	object_start_attachments(object_index);
}

// Updates the node matrices and bounds of the object and its descendants, except child machines and whatever is
// attached to those. The object itself can be a machine.
// A biped with a frozen ragdoll keeps its matrices, but its bounds are updated.
// @retail 0xbd020
void __stdcall object_refresh_nodes_and_bounds(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	object_nodes_build_from_pose(object_index);
	object_update_bounding_sphere(object_index);
	long child_index = object->first_child_index;
	while (child_index != NONE)
	{
		s_object_common_datum *child = OBJECT_DATUM_AT(child_index);
		char type = child->signed_object_type;
		if (!((1 << type) & k_object_machine_flag))
			object_refresh_nodes_and_bounds(child_index);
		child_index = child->next_sibling_index;
	}
}

// Wakes sleeping bipeds, vehicles and creatures in this subtree along with their ancestors.
// @retail 0xbc7b0
void __stdcall object_wake_attached_units(long object_index)
{
	s_object_header_datum *header = OBJECT_HEADER_GET(object_index);
	s_object_common_datum *object = header->object;
	if ((1 << header->type) & (k_object_unit_mask | k_object_creature_flag))
		object_wake_with_parents(object_index);
	long child_index = object->first_child_index;
	while (child_index != NONE)
	{
		header = OBJECT_HEADER_GET(child_index);
		object_wake_attached_units(child_index);
		child_index = header->object->next_sibling_index;
	}
}

// Finds an object by its placement identifier. Returns the last match in table order or NONE.
// identifier_words points to the first word of an s_placement_identifier. One whose source is unset matches
// nothing. Only _placement_source_with_origin_bsp also compares the level section where the object began.
// @retail 0xbf760
long object_find_by_identifier(long const *identifier_words)
{
	s_placement_identifier const *identifier = (s_placement_identifier const *)identifier_words;
	long result = NONE;
	if (identifier->source != NONE)
	{
		struct
		{
			s_object_common_datum *object;
			s_object_table_cursor iterator;
		} state;
		object_iterator_new(&state.iterator, 1 << identifier->type, 0);
		while ((state.object = (s_object_common_datum *)object_advance_walk(&state.iterator)) != 0)
		{
			if (placement_identifier_equal(identifier, &state.object->placement_identifier))
				result = state.iterator.object_index;
		}
	}
	return result;
}

// The same record as s_object_header_datum, with the object pointer as a void *. The allocator keeps the address
// of this pointer and updates it when it moves the object.
struct s_object_allocation_header
{
	short identifier;
	byte flags;
	byte type;
	short cluster_index;
	short size;
	void *object;
};
CHECK_SIZE(s_object_allocation_header, 0xc);
CHECK_OFFSET(s_object_allocation_header, size, 6);
CHECK_OFFSET(s_object_allocation_header, object, 8);

// Returns the current address of the object's common data. A reallocation can move the object.
// Keep this lookup inline. Expanding it at the two block writes and at release changes the generated code.
inline s_object_common_datum *object_get_common_datum(long object_index)
{
	return OBJECT_DATUM_AT(object_index);
}

// Says where one of an object's extra blocks lies. The object has such a pair for each kind of block, such as
// attachments_size and attachments_offset, and object_memory_append fills it in.
struct s_object_block_reference
{
	short size;  // in bytes
	short offset;  // from the start of the object, NONE for an empty block
};
CHECK_SIZE(s_object_block_reference, 4);

// Allocates an object of size bytes, all zero, and returns its index or NONE.
// If the memory runs out, the new header is released again.
// @retail 0xbc280
long __stdcall object_allocate(short size)
{
	long index = record_pool_allocate(g_object_headers);
	if (index != NONE)
	{
		s_object_allocation_header *header =
			(s_object_allocation_header *)g_object_headers->data + (index & k_object_pool_index_mask);
		if (loop_allocate(g_object_memory, &header->object, size, 0, 0))
		{
			header->size = size;
			memset(header->object, 0, size);
		}
		else
		{
			record_pool_release(g_object_headers, index);
			index = NONE;
		}
	}
	return index;
}

// Frees the block whose allocator header immediately precedes the object.
static __forceinline void object_unlink_memory_block(s_loop_allocator *loop, void *object)
{
	s_loop_block *block = (s_loop_block *)object - 1;
	loop->free += block->size;
	if (block->previous)
		block->previous->next = block->next;
	else
		loop->first = block->next;
	if (block->next)
		block->next->previous = block->previous;
	else
		loop->last = block->previous;
}

// Releases the memory and the header of an object.
// @retail 0xbc300
void __stdcall object_free(long object_index)
{
	s_object_allocation_header *header =
		(s_object_allocation_header *)g_object_headers->data + (object_index & k_object_pool_index_mask);
	header->flags = 0;
	if (header->object)
	{
		object_unlink_memory_block(g_object_memory, header->object);
		header->object = 0;
	}
	record_pool_release(g_object_headers, object_index);
}

// Adds a cleared block to the end of an object's memory and returns true on success.
// The block starts at a multiple of 1 << alignment_bits bytes from the start of the object.
// Stores the block's size and offset in the s_object_block_reference that lies offset_of_block_reference bytes into the
// object. Callers pass the offsetof of its size field, such as attachments_size.
// The object may move in memory. A size of 0 succeeds without taking memory and gives offset NONE.
// @retail 0xbc380
bool object_memory_append(long object_index, long offset_of_block_reference, short size, long alignment_bits)
{
	bool result = false;
	s_object_allocation_header *header =
		(s_object_allocation_header *)g_object_headers->data + (object_index & k_object_pool_index_mask);
	if ((short)size == 0)
	{
		s_object_block_reference *reference =
			(s_object_block_reference *)((byte *)object_get_common_datum(object_index) + (short)offset_of_block_reference);
		reference->offset = NONE;
		reference->size = 0;
		return true;
	}

	// Reserve the maximum padding, then round the block's offset up to the requested alignment.
	long mask = (1 << (byte)alignment_bits) - 1;
	long extra = (short)size + mask;
	long new_size = header->size + extra;
	if (loop_reallocate(g_object_memory, &header->object, new_size, 0, 0))
	{
		short old_size = header->size;
		header->size += (short)extra;
		s_object_block_reference *reference =
			(s_object_block_reference *)((byte *)object_get_common_datum(object_index) + (short)offset_of_block_reference);
		reference->offset = (short)((old_size + mask) & ~mask);
		reference->size = (short)size;
		memset((byte *)header->object + old_size, 0, extra);
		result = true;
	}
	return result;
}

// Wakes the root object and requests its update after physics (the late update) if the root is active.
// The root is the topmost parent or the object itself if unattached.
// The walk to wake attached units runs even if the root is inactive.
// @retail 0xbba20
void object_request_late_update(long object_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_object_header_datum *header =
		&headers[object_index & k_object_pool_index_mask];
	if (TEST_FIELD_BIT(header->has_parent))
	{
		object_index = object_get_root(object_index);
		header = &headers[object_index & k_object_pool_index_mask];
	}
	if (header->flags & k_object_header_active)
	{
		object_wake_with_parents(object_index);
		header->flags |= (long)k_object_header_late_update;
	}
	object_wake_attached_units(object_index);
}

// The first word of an item's own data, right after the common object data (s_item_data::flags in items.cpp).
// item_update_held_by_player records whether a player controls the carrier.
struct s_item_player_flags
{
	word : 3;
	word is_held_by_player : 1;
	word : 12;
};

// The full item layout is private to items.cpp. Only items have this flag after the common data.
struct s_item_player_view
{
	s_object_common_datum object;
	s_item_player_flags item;
};
CHECK_OFFSET(s_item_player_view, item, 0x12c);

// Returns true if a child is tied to a player or an ancestor is a player-controlled unit.
static __forceinline bool object_relative_has_player(s_object_common_datum *object)
{
	long index = object->first_child_index;
	while (index != NONE)
	{
		s_object_common_datum *child = OBJECT_DATUM_AT(index);
		if (object_is_tied_to_player(index))
			return true;
		index = child->next_sibling_index;
	}
	index = object->parent_index;
	while (index != NONE)
	{
		s_object_common_datum *parent = OBJECT_DATUM_AT(index);
		s_unit_record *parent_unit = (s_unit_record *)object_try_get(index, k_object_unit_mask);
		if (parent_unit && parent_unit->controlling_player != NONE)
			return true;
		index = parent->parent_index;
	}
	return false;
}

// Returns true if the object or a descendant is a player-controlled biped or vehicle or an item
// carried by one, or if an ancestor is a player-controlled biped or vehicle.
// Carried items include stowed items.
// The PC version also counts a root unit kept for a campaign player's respawn and everything attached to it.
// @retail 0xbeb30
bool __stdcall object_is_tied_to_player(long object_index)
{
	// A kept unit has no controlling player and its weapons lose is_held_by_player, so the tests below miss them.
	// Scripts could then delete them, and a change of the level's section could hide or delete them.
	PORT_RETURN_IF(campaign_unit_is_kept(object_get_root(object_index)), true);
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
	long player_index = NONE;
	if (unit)
		player_index = unit->controlling_player;
	bool result = player_index != NONE;
	if (!result)
	{
		if (object_relative_has_player(object))
			result = true;
		else if (((1 << object->object_type) & k_object_item_mask))
		{
			if (TEST_FIELD_BIT(((s_item_player_view *)object)->item.is_held_by_player))
				result = true;
		}
	}
	return result;
}

// Removes the lit lights of an object and its descendants from the map, connects them to it, or does both in
// that order. With siblings set, the objects after this one in its parent's list follow.
// A hidden object or one pending deletion ends the walk at that level. Unless parents_visible is true, a hidden
// or pending ancestor of an object ends it too. Only the low bytes of remove, add and siblings count.
// @retail 0xbef30
void __stdcall object_relink_attached_lights(long object_index, long remove, long add, long siblings, bool parents_visible)
{
	do
	{
		s_object_header_datum *header = OBJECT_HEADER_GET(object_index);
		s_object_common_datum *object = header->object;
		bool hidden;
		if ((byte)parents_visible)
		{
			if ((header->flags & k_object_header_pending_deletion) || TEST_FIELD_BIT(object->is_hidden))
				return;
			hidden = false;
		}
		else
		{
			hidden = object_or_parent_hidden(object_index);
			if (hidden)
				return;
		}
		if (TEST_FIELD_BIT(object->has_attached_light))
		{
			long count = (dword)(long)object->attachments_size / sizeof(s_object_attachment_slot);
			s_object_attachment_slot *links = (s_object_attachment_slot *)((byte *)object + object->attachments_offset);
			for (long i = 0; i < count; ++i)
			{
				if (links[i].kind == _attachment_light && links[i].index != NONE && !hidden)
				{
					if ((byte)remove)
						light_remove_from_cluster_partition(links[i].index);
					if ((byte)add)
						light_connect_to_map(links[i].index);
				}
			}
		}
		// Lights that effects put on the object's nodes have no attachment slot.
		if (TEST_FIELD_BIT(object->has_effect_lights))
			lights_reconnect_on_object(object_index, remove, add);
		if (object->first_child_index != NONE)
			object_relink_attached_lights(object->first_child_index, remove, add, 1, !hidden);
		if (!(byte)siblings || object->next_sibling_index == NONE)
			return;
		object_index = object->next_sibling_index;
	} while (true);
}

// Copies motion from physics when available and updates the object's nodes, bounds, lights and children.
// A machine (a door or a lift, for example) skips object_nodes_build_from_pose. It takes node matrices from its
// physics bodies if its physics is active and one of them can move. Keyframed bodies (their motion is prescribed)
// supply none, and neither does a single root body.
// @retail 0xbc820
void __stdcall object_update_after_physics(long object_index)
{
	dword node_mask[k_animation_node_mask_words];
	s_object_header_datum *header = OBJECT_HEADER_GET(object_index);
	s_object_common_datum *object = header->object;
	if (object->physlib_component_index != NONE)
		object_copy_physics_motion(object_index);
	if (!((1 << header->type) & k_object_machine_flag))
		object_nodes_build_from_pose(object_index);
	else if (object->physlib_component_index != NONE && TEST_FIELD_BIT(object->physics_active))
	{
		s_physlib_component *component = (s_physlib_component *)(g_physlib_components->data +
			(object->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component));
		if ((bool)((component->flags >> _component_has_movable_body_bit) & 1))
		{
			long count = (dword)(long)object->node_matrices_size / sizeof(transform4x3f);
			memset(node_mask, 0, NODE_MASK_WORDS(count) * sizeof(dword));
			physlib_component_update_node_matrices((byte *)component, node_mask, 0.0f);
		}
	}

	object_dispatch_late_update(object_index);

	// Save this tick's platform contact for the next tick, then clear the current contact. The volatile read matches
	// the original's code.
	if (TEST_FIELD_BIT(((s_object_common_datum volatile *)object)->carried_by_platform))
		object->rigid_body_flags |= (long)k_was_carried_by_platform;
	else
		object->rigid_body_flags &= ~(long)k_was_carried_by_platform;
	object->carried_by_platform = false;

	// A change of bounds can already have reconnected the lights.
	bool cluster_sphere_updated = object_update_bounding_sphere(object_index);
	if ((header->flags & k_object_header_in_clusters) && !cluster_sphere_updated)
		object_relink_attached_lights(object_index, k_remove_attached_lights, k_add_attached_lights, 0, false);

	long child = object->first_child_index;
	while (child != NONE)
	{
		object_update_after_physics(child);
		child = OBJECT_DATUM_AT(child)->next_sibling_index;
	}
	object_adjust_node_matrices(object_index);
}

// Ticks an awake object and its children before physics and returns true to keep the object and its ancestors
// awake. A sleeping object returns false and an awake one attached during this tick returns true, and neither of
// them nor their children are ticked.
// A pending update after physics can keep the object awake even when the function returns false.
// @retail 0xbc470
bool __stdcall object_tick_before_physics(long object_index)
{
	s_object_header_datum *header = OBJECT_HEADER_GET(object_index);
	bool keep_awake = false;
	if (header->flags & k_object_header_awake)
	{
		if (header->flags & k_object_header_attached_this_tick)
			keep_awake = true;
		else
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			// Each tick drops the object's request for an update after physics. If a platform carries the
			// object, the request goes to its root, which takes it only if active.
			header->flags &= ~(long)k_object_header_late_update;
			if (TEST_FIELD_BIT(object->carried_by_platform))
				object_request_late_update(object_index);

			// In a distributed game, smoothing advances the displayed position or orientation, or both.
			// It ends if the object is attached to another. Blends advance only with an animation graph.
			long mode = g_current_game->simulation_mode;
			if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority &&
				(object->smoothing_flags & k_object_smoothing_active))
				simulation_object_update_smoothing(object_index);
			if (OBJECT_DATUM_AT(object_index)->animation_state_offset != NONE)
			{
				s_animation_state *animation = (s_animation_state *)((byte *)object + object->animation_state_offset);
				if (animation->graph_tag_index != NONE)
					keep_awake = animation->blend_counters_update();
			}

			// The tick of the object's type comes before damage and tint colors.
			keep_awake |= object_dispatch_update(object_index);
			keep_awake |= object_advance_timers(object_index);
			keep_awake |= object_update_tint_colors(object_index);

			// A child that returns true keeps its parent awake.
			long child = object->first_child_index;
			while (child != NONE)
			{
				keep_awake |= object_tick_before_physics(child);
				child = OBJECT_DATUM_AT(child)->next_sibling_index;
			}

			// With an active body in the world, physics limits the speeds of nonfixed, nonkeyframed bodies.
			// A rotation lock leaves angular velocity alone.
			// Gravity applies only to simulating, nonfixed, nonkeyframed bodies that accept it.
			if (object->physlib_component_index != NONE && TEST_FIELD_BIT(object->physics_active))
				physlib_component_step_velocities((s_physlib_component *)(g_physlib_components->data +
					(object->physlib_component_index & k_record_pool_index_mask) * (long)sizeof(s_physlib_component)));

			// The object falls asleep once awake_ticks has run out and nothing else keeps it awake.
			if (object->awake_ticks > 0)
			{
				object->awake_ticks--;
				keep_awake = true;
			}
			else if (!keep_awake && !(header->flags & k_object_header_late_update))
				header->flags &= ~(long)k_object_header_awake;
		}
	}
	return keep_awake;
}

// Releases attached lights and looping sounds, stops effects and detaches contrails, and empties the slots.
// A stopped effect emits nothing more but lasts until its particle systems are gone.
// Returns the object's flags with the light and looping sound bits cleared.
// @retail 0xbee60
dword object_attachments_release(long object_index)
{
	s_object_common_datum *object = object_get_common_datum(object_index);
	long count = (dword)(long)object->attachments_size / sizeof(s_object_attachment_slot);
	s_object_attachment_slot *attachments = (s_object_attachment_slot *)((byte *)object + object->attachments_offset);
	for (long i = 0; i < count; i++)
	{
		if (attachments[i].signed_kind != NONE && attachments[i].index != NONE)
		{
			switch (attachments[i].signed_kind)
			{
			case _attachment_light:
				light_disconnect_and_release(attachments[i].index, true);
				break;
			case _attachment_looping_sound:
				record_pool_release(g_object_looping_sounds, attachments[i].index);
				break;
			case _attachment_effect:
				effect_finish(attachments[i].index);
				break;
			case _attachment_contrail:
				object_nodes_build_from_pose(object_index);
				contrail_update(attachments[i].index, true, 0.0f);
				break;
			}
		}
		attachments[i].signed_kind = NONE;
		attachments[i].index = NONE;
	}
	bit_vector_set(&object->object_flags, _object_has_attached_light_bit, false);
	bit_vector_set(&object->object_flags, _object_has_looping_sound_bit, false);
	return object->object_flags;
}
