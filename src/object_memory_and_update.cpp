// @flags /O2 /Ob1 /Gr
/* The memory and the updating of single objects: allocating and freeing them, growing their data, the garbage
   collection that keeps room for new ones, their update before and after physics, and small functions that
   read or set an object's flags, name, owner and attachments. */
#include "object_masks_storage.h"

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

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

struct s_object_script_flags_view
{
	byte unknown00[4];
	dword flags;
};

struct s_object_script_flags_header
{
	byte unknown00[8];
	s_object_script_flags_view *object;
};

inline s_object_script_flags_view *object_get_script_flags_view(long object_index)
{
	return ((s_object_script_flags_header *)g_object_headers->data)[object_index & 0xffff].object;
}

// Sets whether an object stays opaque at any distance.
// @retail 0xbbf40
void object_set_never_fades(long object_index, bool flag)
{
	if (object_index != NONE)
	{
		dword *flags = &object_get_script_flags_view(object_index)->flags;
		SET_FLAG(*flags, 19, flag);
	}
}

// Sets whether an object is lit by the scripted lights instead of the light of its place.
// @retail 0xbbf80
void object_set_uses_scripted_lighting(long object_index, bool flag)
{
	if (object_index != NONE)
	{
		dword *flags = &object_get_script_flags_view(object_index)->flags;
		SET_FLAG(*flags, 24, flag);
	}
}

// Sets whether an object is entered in every cluster when it is connected to the map.
// @retail 0xbc150
void object_set_in_all_clusters(long object_index, bool flag)
{
	if (object_index != NONE)
	{
		dword *flags = &object_get_script_flags_view(object_index)->flags;
		SET_FLAG(*flags, 21, flag);
	}
}

void object_refresh_cluster_record(long object_index);

struct s_slot_entry_list;
struct s_bsp3d;
extern s_slot_entry_list *g_structure_collision_bsp;

struct s_bsp_index_list
{
    long count;
    long indices[256];
};
struct s_bsp_sphere_hits
{
    s_bsp_index_list field_0;
    s_bsp_index_list field_404;
    s_bsp_index_list field_808;
    s_bsp_index_list touched_leaves;
};

void location_find_for_position(s_location *location, point3f const *point);
void location_from_leaf(s_location *location, long leaf_index);
bool collision_bsp_sphere_gather_hits(s_bsp3d const *bsp, short count, dword const *mask,
    point3f const *centre, real radius, s_bsp_sphere_hits *hits);

// Tries the sphere center, then the first leaf touched by the sphere. Only if no leaf is touched
// does it try the object's position. Returns true if the location has a cluster.
// @retail 0xbf510
bool object_find_location(long object_index, s_location *location)
{
    s_bsp_sphere_hits hits;
    byte *object = (byte *)((s_object_script_flags_header *)g_object_headers->data)[object_index & 0xffff].object;
    point3f const *centre = (point3f const *)(object + 0x40);
    location_find_for_position(location, centre);
    if (location->cluster_index == NONE)
    {
        collision_bsp_sphere_gather_hits((s_bsp3d const *)g_structure_collision_bsp, 0, 0, centre, *(real *)(object + 0x4c), &hits);
        if (hits.touched_leaves.count)
            location_from_leaf(location, hits.touched_leaves.indices[0]);
        else
            location_find_for_position(location, (point3f const *)(object + 0x64));
    }
    return location->cluster_index != NONE;
}

// Sets a flag by which collision tests that ask for it leave the object out.
// @retail 0xbc100
void object_set_collision_exclusion(long object_index, bool flag)
{
	if (object_index != NONE)
	{
		dword *flags = &object_get_script_flags_view(object_index)->flags;
		SET_FLAG(*flags, 20, flag);
		object_refresh_cluster_record(object_index);
	}
}

struct s_predicted_resource_block;
bool predicted_resources_request(s_predicted_resource_block const *block, short mode);

struct s_object_definition_resources_view
{
	byte unknown00[0xb4];
	byte preload_list[0xc];
};

struct s_object_children_view
{
	long definition_index;
	byte unknown04[0xc - 4];
	long next_object_index;
	long first_child_index;
};

struct s_object_children_header
{
	byte unknown00[8];
	s_object_children_view *object;
};

/* A true load flag skips bitmaps. A false flag requests lightmap bitmaps and predicts ordinary
   textures. Ordinary texture predictions do not affect the readiness result. */
// @retail 0xbbe00
bool object_definition_request_resources(long definition_index, bool load)
{
	bool result = true;
	if (definition_index != NONE)
	{
		if (load)
		{
			s_predicted_resource_block const *block = (s_predicted_resource_block const *)((s_object_definition_resources_view *)g_tag_instances[definition_index & 0xffff].bytes)->preload_list;
			result = predicted_resources_request(block, 1);
		}
		else
		{
			s_predicted_resource_block const *block = (s_predicted_resource_block const *)((s_object_definition_resources_view *)g_tag_instances[definition_index & 0xffff].bytes)->preload_list;
			result = predicted_resources_request(block, 2);
		}
	}
	return result;
}

struct s_object_list;
extern s_object_list *g_object_globals;
struct s_data_header_40;
extern s_data_header_40 *g_object_memory;

struct s_object_gc_globals_ab
{
	long unknown00;
	short count;
	short unknown06;
	long first_index;
};

struct s_object_gc_buffer_ab
{
	dword count;
	long indices[0x800];
};

struct s_object_gc_view_ab
{
	byte unknown00[0x14];
	long parent_index;
	long unknown18;
	long next_index;
	byte unknown20[0xb4];
	long simulation_index;
};

// Levels 0 and 1 always continue. Level 2 continues above 30 garbage objects. Level 3 continues with
// fewer than 104,857 bytes after the last block or 204 header slots beyond the high water mark.
// At level 3, fewer than 26,214 such bytes or 51 such slots sets critical_out.
// @retail 0xbf1c0
bool garbage_collection_must_go_on(long level, bool *critical_out)
{
	bool critical = false;
	bool result;
	if (level > 1)
	{
		if (level != 2)
		{
			s_loop_allocator *loop = (s_loop_allocator *)g_object_memory;
			long used;
			if (!loop->last)
				used = 0;
			else
				used = (byte *)loop->last + loop->last->size - loop->base;
			// The thresholds are about 10% for continuing and 2.5% for a critical shortage.
			long remaining = loop->size - used;
			long free_headers = g_object_headers->maximum_count - g_object_headers->high_water_index;
			result = remaining < 0x19999 || free_headers < 0xcc;
			critical = remaining < 0x6666 || free_headers < 0x33;
		}
		else
			result = ((s_object_gc_globals_ab *)g_object_globals)->count > 30;
	}
	else
		result = true;
	*critical_out = critical;
	return result;
}

// Collects up to 2048 parentless garbage objects. Clients (mode 4) skip objects with a simulation index.
// @retail 0xbf240
void __stdcall garbage_gather_objects(long level, s_object_gc_buffer_ab *buffer, long size)
{
	buffer->count = 0;
	long index = ((s_object_gc_globals_ab *)g_object_globals)->first_index;
	while (index != NONE && buffer->count < 0x800)
	{
		s_object_gc_view_ab *object = (s_object_gc_view_ab *)((s_object_script_flags_header *)g_object_headers->data)[index & 0xffff].object;
		bool simulation_attached = false;
		if (g_current_game_options->mode == 4)
			simulation_attached = object->simulation_index != NONE;
		if (!simulation_attached && object->parent_index == NONE)
			buffer->indices[buffer->count++] = index;
		index = object->next_index;
	}
}

void loop_compact(s_loop_allocator *loop);

// Moves the objects together in memory, so that the free space is in one piece.
// @retail 0xbf360
long __stdcall garbage_compact_memory(long level, void *buffer, long size, bool *again, void *unused, long maximum)
{
	loop_compact((s_loop_allocator *)g_object_memory);
	return 0;
}

struct s_ai_importance_list;
void __stdcall ai_importance_list_build(long level, s_ai_importance_list *buffer, long size);
long __stdcall garbage_delete_next_object(long level, void *buffer, long size, bool *again, void *unused, long maximum);
long __stdcall garbage_delete_swarms(long level, void *buffer, long size, bool *again, void *unused, long maximum);
long __stdcall garbage_remove_next_ai_entry(long level, void *buffer, long size, bool *again, void *unused, long maximum);

bool object_is_seen_by_player(long object_index);
void object_list_update(long object_index, bool add, long delta);
void __stdcall object_prepare_for_freeing(long object_index, bool flag);
void __stdcall object_free_with_children(long object_index, bool flag);

// Deletes the next listed garbage object if its time is over and no player is near or sees it. Level 0 does
// not ask about players, and level 2 deletes only active objects.
// @retail 0xbf2c0
long __stdcall garbage_delete_next_object(long level, void *buffer, long size, bool *again, void *unused, long maximum)
{
    long result = 0;
    s_object_gc_buffer_ab *entries = (s_object_gc_buffer_ab *)buffer;
    if ((long)entries->count > 0)
    {
        long object_index = entries->indices[--entries->count];
        s_object_script_flags_header *header = &((s_object_script_flags_header *)g_object_headers->data)[object_index & 0xffff];
        bool remove = true;
        if (g_game_time_globals->game_time < *(long *)((byte *)header->object + 0x20))
            remove = false;
        if (level == 2 && !(((byte *)header)[2] & 1))
            remove = false;
        if ((level == 0 || !object_is_seen_by_player(object_index)) && remove)
        {
            object_list_update(object_index, false, NONE);
            object_prepare_for_freeing(object_index, true);
            object_free_with_children(object_index, true);
            result = 1;
        }
    }
    *again = (long)entries->count > 0;
    return result;
}

// A step of the garbage collection. levels has a bit for each level the step belongs to; gather fills the
// scratch buffer once, and action is then called again as long as it asks for it. A step with critical_only
// set runs only when garbage_collection_must_go_on finds the shortage critical.
typedef void (__stdcall *object_gc_gather_ab)(long, void *, long);
typedef long (__stdcall *object_gc_action_ab)(long, void *, long, bool *, void *, long);
struct s_object_gc_entry_ab
{
    dword levels;
    bool critical_only;
    object_gc_gather_ab gather;
    object_gc_action_ab action;
};

s_object_gc_entry_ab g_object_garbage_collection_table[6] =
{
    {8, false, 0, garbage_compact_memory},
    {15, false, (object_gc_gather_ab)garbage_gather_objects, garbage_delete_next_object},
    {8, false, 0, garbage_compact_memory},
    {8, true, 0, garbage_delete_swarms},
    {8, true, (object_gc_gather_ab)ai_importance_list_build, garbage_remove_next_ai_entry},
    {0, false, 0, 0}
};

/* Forced and ordinary script requests select levels 0 and 1. Otherwise, at most 52,428 bytes after
   the last block or at most 102 free headers selects level 3. Failing that, 50 or more garbage objects
   select level 2. The request flags are cleared when collection ends. */
// @retail 0xbf380
void objects_collect_garbage()
{
    byte unused[0x200];
    byte scratch[0x2800];
    long level = NONE;
    byte *globals = (byte *)g_object_globals;
    if (globals[1])
        level = !globals[2];
    else
    {
        long used;
        if (!((s_loop_allocator *)g_object_memory)->last)
            used = 0;
        else
            used = (byte *)((s_loop_allocator *)g_object_memory)->last + ((s_loop_allocator *)g_object_memory)->last->size - ((s_loop_allocator *)g_object_memory)->base;
        // The initial 5% check counts all unused headers, including gaps below the high water mark.
        if (((s_loop_allocator *)g_object_memory)->size - used <= 0xcccc || 0x800 - g_object_headers->actual_count <= 0x66)
            level = 3;
        else if (((s_object_gc_globals_ab *)g_object_globals)->count >= 0x32)
            level = 2;
    }
    if (level != NONE)
    {
        bool critical = false;
        bool again;
        bool gathered = false;
        s_object_gc_entry_ab *entry = g_object_garbage_collection_table;
        for (;;)
        {
            bool valid = false;
            if (entry->action)
                valid = true;
            if (!valid)
            {
                ((byte *)g_object_globals)[1] = 0;
                ((byte *)g_object_globals)[2] = 0;
                return;
            }
            if (!garbage_collection_must_go_on(level, &critical))
            {
                ((byte *)g_object_globals)[1] = 0;
                ((byte *)g_object_globals)[2] = 0;
                return;
            }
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
    ((byte *)g_object_globals)[1] = 0;
    ((byte *)g_object_globals)[2] = 0;
}

struct s_model_reference_ab
{
	byte unknown00[0x38];
	long model_index;
};

struct s_model_render_ab
{
	long unknown00;
	long render_model;
	byte unknown08[0xc];
	long animation_graph_index;
};

transform4x3f *object_nodes_get(long object_index, long *node_count);
void object_dispatch_adjust_node_matrices(long object_index, long count, long nodes);

// Lets an object's type change its finished node matrices, when it has an animated model.
// @retail 0xbe1d0
void object_adjust_node_matrices(long object_index)
{
	s_object_children_view *object = ((s_object_children_header *)g_object_headers->data)[object_index & 0xffff].object;
	s_model_reference_ab *definition = (s_model_reference_ab *)g_tag_instances[object->definition_index & 0xffff].bytes;
	if (definition->model_index != NONE)
	{
		s_model_render_ab *model = (s_model_render_ab *)g_tag_instances[definition->model_index & 0xffff].bytes;
		if (model->render_model != NONE && model->animation_graph_index != NONE)
		{
			long count;
			transform4x3f *nodes = object_nodes_get(object_index, &count);
			object_dispatch_adjust_node_matrices(object_index, count, (long)nodes);
		}
	}
}

/* Requests resources for the entire attachment tree. Each definition contributes its readiness
   result from object_definition_request_resources, even if an earlier request failed. */
// @retail 0xbbec0 standard
bool __stdcall object_request_resources(long object_index, bool load)
{
	bool result = true;
	if (object_index != NONE)
	{
		s_object_children_view *object = ((s_object_children_header *)g_object_headers->data)[object_index & 0xffff].object;
		long child_index;

		result = object_definition_request_resources(object->definition_index, load) & 1;
		for (child_index = object->first_child_index; child_index != NONE; child_index = object->next_object_index)
		{
			object = ((s_object_children_header *)g_object_headers->data)[child_index & 0xffff].object;
			result &= object_request_resources(child_index, load);
		}
	}
	return result;
}

// Includes lightmap bitmaps in the readiness check. Ordinary textures are predicted without waiting.
// @retail 0xbbe60
bool object_definition_request_with_bitmaps(long definition_index)
{
	bool result = true;
	if (definition_index != NONE)
	{
		s_predicted_resource_block const *block = (s_predicted_resource_block const *)((s_object_definition_resources_view *)g_tag_instances[definition_index & 0xffff].bytes)->preload_list;
		result = predicted_resources_request(block, 2);
	}
	return result;
}

// Requests the resources an object definition will need, but no bitmaps. Returns whether all are loaded.
// @retail 0xbbe90
bool object_definition_request_without_bitmaps(long definition_index)
{
	bool result = true;
	if (definition_index != NONE)
	{
		s_predicted_resource_block const *block = (s_predicted_resource_block const *)((s_object_definition_resources_view *)g_tag_instances[definition_index & 0xffff].bytes)->preload_list;
		result = predicted_resources_request(block, 1);
	}
	return result;
}

struct s_object_owner_view
{
	byte unknown00[0xa4];
	s_scenario_identifier_ab identifier;
	short name_index;
	byte unknownae[0xc2 - 0xae];
	short team;
	long player_index;
	long owner_index;
	byte unknowncc[0x112 - 0xcc];
	short orientations_offset;
	byte unknown114[0x12a - 0x114];
	short animation_offset;
};

struct s_object_owner_header
{
	byte unknown00[8];
	s_object_owner_view *object;
};

struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
};

// Reads the player, object and team that own an object.
// @retail 0xbc190
void object_get_owner(long object_index, s_damage_owner *owner)
{
	s_object_owner_view *object = ((s_object_owner_header *)g_object_headers->data)[object_index & 0xffff].object;
	owner->object_index = object->owner_index;
	owner->player_index = object->player_index;
	owner->team = object->team;
}

// @retail 0xbf5a0
bool object_has_animation_state(long object_index)
{
	s_object_owner_view *object = ((s_object_owner_header *)g_object_headers->data)[object_index & 0xffff].object;
	long result = object->animation_offset != NONE;
	return result != 0;
}

// Checks whether an object keeps the orientations of its nodes.
// @retail 0xbf5d0
bool object_stores_pose(long object_index)
{
	s_object_owner_view *object = ((s_object_owner_header *)g_object_headers->data)[object_index & 0xffff].object;
	long result = object->orientations_offset != NONE;
	return result != 0;
}

static __forceinline bool object_stamp_ab(long index, long stamp)
{
    bool result = false;
    if (g_object_masks_storage.marks[index] != stamp)
    {
        g_object_masks_storage.marks[index] = stamp;
        result = true;
    }
    return result;
}

// Marks an object as seen in the current search; returns true only the first time.
// @retail 0xbec70
bool object_mark_once(long object_index)
{
    return object_stamp_ab(object_index & 0xffff, g_object_masks_storage.stamp);
}

extern long *g_object_indices_by_name;

// Gives a scenario object name to an object, when no other object bears it.
// @retail 0xbf050
void object_claim_scenario_name(long object_index, short name_index)
{
	s_object_owner_view *object = ((s_object_owner_header *)g_object_headers->data)[object_index & 0xffff].object;
	if (g_object_indices_by_name[name_index] == NONE)
	{
		g_object_indices_by_name[name_index] = object_index;
		object->name_index = name_index;
	}
}

// Takes an object out of a chain of siblings that starts at the given link.
// @retail 0xbe650
void object_list_unlink(long *list, long object_index)
{
	while (*list != NONE)
	{
		s_object_children_view *object = ((s_object_children_header *)g_object_headers->data)[*list & 0xffff].object;
		if (*list == object_index)
		{
			*list = object->next_object_index;
			object->next_object_index = NONE;
			break;
		}
		list = &object->next_object_index;
	}
}

struct s_scenario_name_count_view
{
	byte unknown00[0x48];
	long count;
};

// Takes the scenario object name away from an object.
// @retail 0xbf090
void object_release_scenario_name(long object_index)
{
	s_object_owner_view *object = ((s_object_owner_header *)g_object_headers->data)[object_index & 0xffff].object;
	if (object->name_index != NONE)
	{
		s_scenario_name_count_view *scenario = (s_scenario_name_count_view *)g_scenario;
		object->name_index = NONE;
		for (short i = 0; i < scenario->count; i++)
		{
			if (g_object_indices_by_name[i] == object_index)
				g_object_indices_by_name[i] = NONE;
		}
	}
}

struct s_object_typed_header
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	s_object_children_view *object;
};

void object_widgets_new(long object_index);
void __stdcall object_start_attachments(long object_index);
void __stdcall object_nodes_build_from_pose(long object_index);
bool __stdcall object_update_bounding_sphere(long object_index);

// Creates the widgets and the attachments of an object. A projectile gets no widgets.
// @retail 0xbe690
void object_widgets_and_attachments_new(long object_index)
{
	s_object_typed_header *header = (s_object_typed_header *)g_object_headers->data + (object_index & 0xffff);
	if (header->type != 5)
		object_widgets_new(object_index);
	else
		*(long *)((byte *)header->object + 0xdc) = NONE;
	object_start_attachments(object_index);
}

// Rebuilds nodes and bounds for the starting object and its descendants. A machine encountered as
// a child is skipped along with its entire subtree.
// @retail 0xbd020
void __stdcall object_refresh_nodes_and_bounds(long object_index)
{
	s_object_children_view *object = ((s_object_children_header *)g_object_headers->data)[object_index & 0xffff].object;
	object_nodes_build_from_pose(object_index);
	object_update_bounding_sphere(object_index);
	long child_index = object->first_child_index;
	while (child_index != NONE)
	{
		s_object_children_view *child = ((s_object_children_header *)g_object_headers->data)[child_index & 0xffff].object;
		char type = *(char *)((byte *)child + 0xaa);
		if (!((1 << type) & 0x80))
			object_refresh_nodes_and_bounds(child_index);
		child_index = child->next_object_index;
	}
}

void object_wake_with_parents(long object_index);

// Wakes every biped, vehicle and creature among an object and those attached to it.
// @retail 0xbc7b0
void __stdcall object_wake_attached_units(long object_index)
{
	s_object_typed_header *header = (s_object_typed_header *)g_object_headers->data + (object_index & 0xffff);
	s_object_children_view *object = header->object;
	if ((1 << header->type) & 0x1003)
		object_wake_with_parents(object_index);
	long child_index = object->first_child_index;
	while (child_index != NONE)
	{
		header = (s_object_typed_header *)g_object_headers->data + (child_index & 0xffff);
		object_wake_attached_units(child_index);
		child_index = header->object->next_object_index;
	}
}

// Finds the object placed in the scenario with the given identifier, the last one if several match, or -1.
// @retail 0xbf760
long object_find_by_identifier(long const *unique_id)
{
	s_scenario_identifier_ab const *identifier = (s_scenario_identifier_ab const *)unique_id;
	long result = NONE;
	if (identifier->source != NONE)
	{
		struct
		{
			s_object_owner_view *object;
			s_object_table_cursor iterator;
		} state;
		object_iterator_new(&state.iterator, 1 << identifier->type, 0);
		while ((state.object = (s_object_owner_view *)object_advance_walk(&state.iterator)) != 0)
		{
			if (placement_identifier_equal(identifier, &state.object->identifier))
				result = state.iterator.object_index;
		}
	}
	return result;
}

bool loop_allocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);
bool loop_reallocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);

struct s_object_memory_header_ab
{
	short salt;
	byte flags;
	byte type;
	short cluster;
	short size;
	void *object;
};

struct s_object_block_ab
{
	short size;
	short offset;
};

// Allocates a header and zeroes the requested bytes. Failure releases any new header and returns -1.
// @retail 0xbc280
long __stdcall object_allocate(short size)
{
	long index = record_pool_allocate(g_object_headers);
	if (index != NONE)
	{
		s_object_memory_header_ab *header = (s_object_memory_header_ab *)g_object_headers->data + (index & 0xffff);
		if (loop_allocate((s_loop_allocator *)g_object_memory, &header->object, size, 0, 0))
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

static __forceinline void object_free_block_ab(s_loop_allocator *loop, void *object)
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
	s_object_memory_header_ab *header = (s_object_memory_header_ab *)g_object_headers->data + (object_index & 0xffff);
	header->flags = 0;
	if (header->object)
	{
		object_free_block_ab((s_loop_allocator *)g_object_memory, header->object);
		header->object = 0;
	}
	record_pool_release(g_object_headers, object_index);
}

// Adds a cleared block to the end of an object's memory and stores its size and offset in the object, at
// block_offset. The object may move in memory. A block of size 0 takes no memory and gets the offset -1.
// @retail 0xbc380
bool object_memory_append(long object_index, long block_offset, short size, long alignment_bits)
{
	bool result = false;
	s_object_memory_header_ab *header = (s_object_memory_header_ab *)g_object_headers->data + (object_index & 0xffff);
	if ((short)size == 0)
	{
		s_object_block_ab *block = (s_object_block_ab *)((byte *)object_get_script_flags_view(object_index) + (short)block_offset);
		block->offset = NONE;
		block->size = 0;
		return true;
	}
	long mask = (1 << (byte)alignment_bits) - 1;
	long extra = (short)size + mask;
	long new_size = header->size + extra;
	if (loop_reallocate((s_loop_allocator *)g_object_memory, &header->object, new_size, 0, 0))
	{
		short old_size = header->size;
		header->size += (short)extra;
		s_object_block_ab *block = (s_object_block_ab *)((byte *)object_get_script_flags_view(object_index) + (short)block_offset);
		block->offset = (short)((old_size + mask) & ~mask);
		block->size = (short)size;
		memset((byte *)header->object + old_size, 0, extra);
		result = true;
	}
	return result;
}

long object_get_root(long object_index);
void object_wake_with_parents(long object_index);
void __stdcall object_wake_attached_units(long object_index);

struct s_header_flag7_ab
{
    byte : 7;
    byte has_parent : 1;
};

// Requests a post-physics update and wakes the root if it is active. The walk to wake attached
// units runs even if the root is inactive.
// @retail 0xbba20
void object_request_late_update(long object_index)
{
	s_object_script_flags_header *headers = (s_object_script_flags_header *)g_object_headers->data;
	s_object_script_flags_header *header = &headers[object_index & 0xffff];
	if (TEST_FIELD_BIT(((s_header_flag7_ab *)((byte *)header + 2))->has_parent))
	{
		object_index = object_get_root(object_index);
		header = &headers[object_index & 0xffff];
	}
	if (*((byte *)header + 2) & 1)
	{
		object_wake_with_parents(object_index);
		*((byte *)header + 2) |= 4;
	}
	object_wake_attached_units(object_index);
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

static __forceinline byte *object_bytes_ab(long index)
{
    return (byte *)((s_object_script_flags_header *)g_object_headers->data)[index & 0xffff].object;
}

struct s_object_flags12c_ab
{
    word : 3;
    word is_held_by_player : 1;
    word : 12;
};

bool __stdcall object_is_tied_to_player(long object_index);

// Children get the full recursive check. Walking up the parent chain only tests for a player unit.
static __forceinline bool object_relative_has_player_ab(byte *object)
{
    long index = *(long *)(object + 0x10);
    while (index != NONE)
    {
        byte *child = object_bytes_ab(index);
        if (object_is_tied_to_player(index)) return true;
        index = *(long *)(child + 0xc);
    }
    index = *(long *)(object + 0x14);
    while (index != NONE)
    {
        byte *parent = object_bytes_ab(index);
        byte *parent_unit = (byte *)object_try_get(index, 3);
        if (parent_unit && *(long *)(parent_unit + 0x13c) != NONE) return true;
        index = *(long *)(parent + 0x14);
    }
    return false;
}

// Checks the object and its descendants for a player-controlled biped or vehicle or an item held
// by a player. For ancestors, only player-controlled bipeds and vehicles count.
// @retail 0xbeb30
bool __stdcall object_is_tied_to_player(long object_index)
{
    byte *object = object_bytes_ab(object_index);
    byte *unit = (byte *)object_try_get(object_index, 3);
    long player = NONE;
    if (unit) player = *(long *)(unit + 0x13c);
    bool result = player != NONE;
    if (!result)
    {
        if (object_relative_has_player_ab(object))
            result = true;
        else if (((1 << object[0xaa]) & 0x1c))
        {
            if (TEST_FIELD_BIT(((s_object_flags12c_ab *)(object + 0x12c))->is_held_by_player))
                result = true;
        }
    }
    return result;
}

struct s_post_physics_object_ab
{
    byte unknown00[0xc];
    long sibling;
    long child;
    byte unknown14[0xb3 - 0x14];
    byte awake_countdown;
    long component;
    byte unknownb8[0xc0 - 0xb8];
    word : 1;
    word flag1 : 1;
    word carried_by_platform : 1;
    word : 3;
    word physics_active : 1;
    word : 9;
    byte unknownc2[0x114 - 0xc2];
    short nodes_size;
};
struct s_post_physics_header_ab
{
    short salt;
    byte flags;
    byte type;
    byte unknown04[4];
    s_post_physics_object_ab *object;
};
void __stdcall object_copy_physics_motion(long object_index);
void __stdcall havok_component_update_node_matrices(byte *component, dword *mask, real value);
void object_dispatch_late_update(long object_index);
void __stdcall object_relink_attached_lights(long object_index, long remove, long add, long siblings, bool own_flags);

struct s_light_link_ab
{
    byte kind;
    byte unknown01[3];
    long light_index;
};

struct s_light_tree_object_ab
{
    long definition;
    dword is_hidden : 1;
    dword : 3;
    dword has_light_attachments : 1;
    dword : 1;
    dword has_node_lights : 1;
    dword : 25;
    long unknown08;
    long sibling;
    long child;
    byte unknown14[0x11c - 0x14];
    short links_size;
    short links_offset;
};

struct s_light_tree_header_ab
{
    word identifier;
    byte flags;
    byte type;
    dword unknown04;
    s_light_tree_object_ab *object;
};

void light_remove_from_cluster_partition(long light_index);
void __stdcall light_connect_to_map(long light_index);
long __stdcall lights_reconnect_on_object(long object_index, byte remove, byte add);

// Takes the lights attached to an object and its children out of the map, or puts them in, or both. It stops
// at hidden objects. siblings asks for the next siblings too; own_flags tells that the parents are known to
// be visible, so that only the object itself is checked.
// @retail 0xbef30
void __stdcall object_relink_attached_lights(long object_index, long remove, long add, long siblings, bool own_flags)
{
    do
    {
        s_light_tree_header_ab *header = &((s_light_tree_header_ab *)g_object_headers->data)[object_index & 0xffff];
        s_light_tree_object_ab *object = header->object;
        bool hidden;
        if ((byte)own_flags)
        {
            if ((header->flags & 0x10) || TEST_FIELD_BIT(object->is_hidden))
                return;
            hidden = false;
        }
        else
        {
            hidden = object_or_parent_hidden(object_index);
            if (hidden)
                return;
        }
        if (TEST_FIELD_BIT(object->has_light_attachments))
        {
            long count = (dword)(long)object->links_size / sizeof(s_light_link_ab);
            s_light_link_ab *links = (s_light_link_ab *)((byte *)object + object->links_offset);
            for (long i = 0; i < count; ++i)
            {
                if (!links[i].kind && links[i].light_index != NONE && !hidden)
                {
                    if ((byte)remove)
                        light_remove_from_cluster_partition(links[i].light_index);
                    if ((byte)add)
                        light_connect_to_map(links[i].light_index);
                }
            }
        }
        if (TEST_FIELD_BIT(object->has_node_lights))
            lights_reconnect_on_object(object_index, remove, add);
        if (object->child != NONE)
            object_relink_attached_lights(object->child, remove, add, 1, !hidden);
        if (!(byte)siblings || object->sibling == NONE)
            return;
        object_index = object->sibling;
    } while (true);
}

// Copies motion from physics when available and updates bounds, lights and children. Most objects
// rebuild nodes from their pose. Machines update nodes here only with active physics and bit 15
// set in the component flags.
// @retail 0xbc820
void __stdcall object_update_after_physics(long object_index)
{
    dword mask[8];
    s_post_physics_header_ab *header = &((s_post_physics_header_ab *)g_object_headers->data)[object_index & 0xffff];
    s_post_physics_object_ab *object = header->object;
    if (object->component != NONE)
        object_copy_physics_motion(object_index);
    if (!((1 << header->type) & 0x80))
        object_nodes_build_from_pose(object_index);
    else if (object->component != NONE && TEST_FIELD_BIT(object->physics_active))
    {
        byte *component = g_havok_components->data + (object->component & 0xffff) * 0xa0;
        if ((bool)((*(dword *)(component + 4) >> 15) & 1))
        {
            long count = (dword)(long)object->nodes_size / sizeof(transform4x3f);
            memset(mask, 0, ((count + 31) >> 5) * sizeof(dword));
            havok_component_update_node_matrices(component, mask, 0.0f);
        }
    }
    object_dispatch_late_update(object_index);
    // Records whether a platform carried the object this tick. The volatile read matches the original's code.
    if (TEST_FIELD_BIT(((s_post_physics_object_ab volatile *)object)->carried_by_platform))
        *(word *)((byte *)object + 0xc0) |= 2;
    else
        *(word *)((byte *)object + 0xc0) &= ~2;
    object->carried_by_platform = false;
    bool moved = object_update_bounding_sphere(object_index);
    if ((header->flags & 0x40) && !moved)
        object_relink_attached_lights(object_index, 1, 1, 0, false);
    long child = object->child;
    while (child != NONE)
    {
        object_update_after_physics(child);
        child = ((s_post_physics_header_ab *)g_object_headers->data)[child & 0xffff].object->sibling;
    }
    object_adjust_node_matrices(object_index);
}

void simulation_object_update_smoothing(long object_index);
bool object_dispatch_update(long object_index);
bool object_advance_timers(long object_index);
bool __stdcall object_update_tint_colors(long object_index);
struct s_havok_component;
void havok_component_step_velocities(s_havok_component *component);

// Ticks awake objects and their children. An object attached this tick (flag 0x20) skips the work
// and returns true. A false result normally puts the object to sleep, but a pending post-physics
// update keeps it awake.
// @retail 0xbc470
bool __stdcall object_tick_before_physics(long object_index)
{
    s_post_physics_header_ab *header = &((s_post_physics_header_ab *)g_object_headers->data)[object_index & 0xffff];
    bool active = false;
    if (header->flags & 2)
    {
        if (header->flags & 0x20)
            active = true;
        else
        {
            s_post_physics_object_ab *object = ((s_post_physics_header_ab *)g_object_headers->data)[object_index & 0xffff].object;
            header->flags &= ~4;
            if (TEST_FIELD_BIT(object->carried_by_platform))
                object_request_late_update(object_index);
            long mode = g_current_game_options->mode;
            if (mode >= 4 && mode <= 5 && (((byte *)object)[0xd8] & 1))
                simulation_object_update_smoothing(object_index);
            if (*(short *)((byte *)((s_post_physics_header_ab *)g_object_headers->data)[object_index & 0xffff].object + 0x12a) != NONE)
            {
                s_animation_state *animation = (s_animation_state *)((byte *)object + *(short *)((byte *)object + 0x12a));
                if (animation->graph_tag_index != NONE)
                    active = animation->blend_counters_update();
            }
            active |= object_dispatch_update(object_index);
            active |= object_advance_timers(object_index);
            active |= object_update_tint_colors(object_index);
            long child = object->child;
            while (child != NONE)
            {
                active |= object_tick_before_physics(child);
                child = ((s_post_physics_header_ab *)g_object_headers->data)[child & 0xffff].object->sibling;
            }
            if (object->component != NONE && TEST_FIELD_BIT(object->physics_active))
                havok_component_step_velocities((s_havok_component *)(g_havok_components->data + (object->component & 0xffff) * 0xa0));
            if (object->awake_countdown > 0)
            {
                object->awake_countdown--;
                active = true;
            }
            else if (!active && !(header->flags & 4))
                header->flags &= ~2;
        }
    }
    return active;
}

// An attachment's kind is 0 for a light, 1 a looping sound, 2 an effect, 3 a contrail, or -1 for none.
struct s_object_attachment_ab
{
    char kind;
    byte unknown01[3];
    long index;
};
void __stdcall light_disconnect_and_release(long light_index, bool clear_object_flag);
bool effect_finish(long effect_index);
void contrail_update(long contrail_index, bool detach, real dt);

// Releases an object's attached lights, looping sounds and effects, and cuts loose its contrails. Returns the
// object's flags.
// @retail 0xbee60
dword object_attachments_release(long object_index)
{
    s_object_script_flags_view *object = object_get_script_flags_view(object_index);
    long count = (dword)(long)*(short *)((byte *)object + 0x11c) / sizeof(s_object_attachment_ab);
    s_object_attachment_ab *attachments = (s_object_attachment_ab *)((byte *)object + *(short *)((byte *)object + 0x11e));
    for (long i = 0; i < count; i++)
    {
        if (attachments[i].kind != NONE && attachments[i].index != NONE)
        {
            switch (attachments[i].kind)
            {
            case 0:
                light_disconnect_and_release(attachments[i].index, true);
                break;
            case 1:
                record_pool_release(g_object_looping_sounds, attachments[i].index);
                break;
            case 2:
                effect_finish(attachments[i].index);
                break;
            case 3:
                object_nodes_build_from_pose(object_index);
                contrail_update(attachments[i].index, true, 0.0f);
                break;
            }
        }
        attachments[i].kind = NONE;
        attachments[i].index = NONE;
    }
    bit_vector_set(&object->flags, 4, false);
    bit_vector_set(&object->flags, 5, false);
    return object->flags;
}
