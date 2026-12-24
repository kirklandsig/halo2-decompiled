// @flags /O2 /arch:SSE /Gr
/* SCENERY.CPP: the scenery object type (its definition is at g_object_type_scenery) */

#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "matrix_products.h"
#include "animation_graph_lookups.h"
#include "animation_playback_sampling.h"
#include "animation_state.h"
#include "breakable_surface_destruction.h"

/* the scenery definition (the tag data) */
struct s_scenery_definition
{
	byte unknown000[0x38];
	long model_index;
	byte unknown03c[0xbc - 0x3c];
	short pathfinding_policy;
	byte unknown0be[2];
	short lightmap_policy;
};

struct s_model_definition_view
{
	byte unknown00[4];
	long collision_model_index;
};

struct s_collision_model_view
{
	byte unknown00[8];
	long checksum;
};

/* where a scenery is placed */
struct s_scenery_location
{
	long value_00;
	short value_04;
	byte value_06;
	byte value_07;
};

struct s_scenery_placement
{
	byte unknown00[0x4c];
	short pathfinding_policy;
	byte unknown4e[2];
	long entry_count;
	struct s_scenery_bsp_entry *entries;
};

struct s_scenery_bsp_entry
{
	short field_0;
	short value;
};

/* the scenery (the object data) */
struct s_scenery
{
	long definition_index;
	union
	{
		dword object_flags;
		struct { dword : 22; dword flag22 : 1; dword flag23 : 1; };
	};
	byte unknown008[0x1a - 8];
	short placement_index;
	byte unknown01c[0xa4 - 0x1c];
	s_scenery_location location;
	byte unknown0ac[0x116 - 0xac];
	short node_matrices_offset;
	byte unknown118[0x12a - 0x118];
	short animation_state_offset;
	dword flags;
	short pathfinding_owner_index;
	short pathfinding_policy;
	long lightmap_entry_index;
	long attached_object_index;
};

struct s_scenery_header
{
	short identifier;
	byte flags;
	byte type;
	short cluster_index;
	byte unknown06[2];
	s_scenery *scenery;
};

/* the animation state of an object (a view of animation_state.cpp's) */
struct s_animation_view
{
	byte unknown00[0x14];
	short frame_count;
};

struct s_scenery_animation_state
{
	c_animation_channel channels[3];
	byte unknown60[8];
	long graph_tag_index;
};

/* g_level_baked_lighting: the structure bsp's entries (the first of the array at +0x84
   has a count at +0x58 and 12 byte entries at +0x5c) */
struct s_bsp_location_entry
{
	long value_00;
	short value_04;
	byte value_06;
	byte value_07;
	long value_08;
};

struct s_bsp_locations
{
	byte unknown00[0x58];
	long count;
	s_bsp_location_entry *entries;
};

s_structure_bsp_globals *g_level_baked_lighting;

#define SCENERY_GET(index) (((s_scenery_header *)g_object_headers->data)[(index) & 0xffff].scenery)
#define TAG_DATA(type, index) ((type *)g_tag_instances[(index) & 0xffff].bytes)

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

/* lightmap_find_object_entry is in lightmap_object_lookup.cpp: retail calls it out of line, which
   needs an /Ob1 file */
long lightmap_find_object_entry(s_scenery_location *location, long value);

short scenery_get_lightmap_policy(long scenery_index);

// Finds and stores which baked lighting of the map belongs to the scenery, or NONE if it has none.
// @retail 0x10a820
void scenery_find_lightmap_entry(long scenery_index)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);
	s_scenery_definition *definition = TAG_DATA(s_scenery_definition, scenery->definition_index);
	long result = NONE;

	if (definition->model_index != NONE && scenery_get_lightmap_policy(scenery_index) != 2)
	{
		long collision_model_index = TAG_DATA(s_model_definition_view, definition->model_index)->collision_model_index;
		if (collision_model_index != NONE)
			result = lightmap_find_object_entry(&scenery->location, TAG_DATA(s_collision_model_view, collision_model_index)->checksum);
	}
	scenery->lightmap_entry_index = result;
}

// Finds the scenery's baked lighting again when a new part of the map is in use.
// @retail 0x10a030
void __stdcall scenery_on_structure_loaded(long scenery_index)
{
	scenery_find_lightmap_entry(scenery_index);
}

// Returns the pathfinding policy the placement asks for, or the one of the definition.
// @retail 0x10a040
short __fastcall scenery_get_pathfinding_policy(long definition_index, s_scenery_placement *placement)
{
	s_scenery_placement *const *placement_reference = &placement;
	short result = 3;

	if (definition_index != NONE)
	{
		switch ((*placement_reference)->pathfinding_policy)
		{
		case 0:
			result = TAG_DATA(s_scenery_definition, definition_index)->pathfinding_policy;
			break;
		case 1:
			result = 2;
			break;
		case 2:
			result = 0;
			break;
		case 3:
			result = 1;
			break;
		default:
			result = 3;
			break;
		}
	}
	return result;
}

// Returns how the definition wants the scenery lit; for 2 it has no baked lighting of its own.
// @retail 0x10a0b0
short scenery_get_lightmap_policy(long scenery_index)
{
	return TAG_DATA(s_scenery_definition, SCENERY_GET(scenery_index)->definition_index)->lightmap_policy;
}

void object_refresh_cluster_record(long object_index);

/* sets or clears one bit of a flags word */
static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

// Sets the pathfinding policy of placed scenery, its flags and its entry for the current map part.
// @retail 0x10a0f0
void __stdcall scenery_apply_scenario_placement(long scenery_index, s_scenery_placement *placement)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);
	scenery->pathfinding_owner_index = NONE;
	flags_set_bit(&scenery->object_flags, 22, false);
	flags_set_bit(&scenery->object_flags, 23, false);
	scenery->pathfinding_policy = scenery_get_pathfinding_policy(scenery->definition_index, placement);
	switch (scenery->pathfinding_policy)
	{
	case 1:
		if (g_scenario_loaded_structure >= 0 && g_scenario_loaded_structure < placement->entry_count)
		{
			s_scenery_bsp_entry *entry = &placement->entries[g_scenario_loaded_structure];
			scenery->pathfinding_owner_index = entry->value;
			if (entry->value != NONE)
				flags_set_bit(&scenery->object_flags, 22, true);
		}
	case 0:
	case 3:
		flags_set_bit(&scenery->object_flags, 23, true);
		break;
	default:
		break;
	}
	object_refresh_cluster_record(scenery_index);
}

// Puts the scenery's root matrix in the space of the object its animation is relative to.
// @retail 0x10a390
void __stdcall scenery_adjust_root_matrix(long scenery_index, transform4x3f *matrix)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);

	if (scenery->attached_object_index != NONE && object_try_get(scenery->attached_object_index, NONE))
	{
		s_scenery *object = SCENERY_GET(scenery->attached_object_index);
		transform4x3f *nodes = (transform4x3f *)((byte *)object + object->node_matrices_offset);

		matrix4x3_concatenate(nodes, matrix, matrix);
	}
}

// Returns how many frames of its animation the scenery has left, less two, and not below 0.
// @retail 0x10a460
long scenery_get_animation_frames_left(long object_index)
{
	long result = 0;

	if (object_index != NONE)
	{
		if (((s_scenery_header *)g_object_headers->data)[object_index & 0xffff].type == 6)
		{
			s_scenery *scenery = SCENERY_GET(object_index);

			if (SCENERY_GET(object_index)->animation_state_offset != NONE)
			{
				s_scenery_animation_state *state = (s_scenery_animation_state *)((byte *)scenery + scenery->animation_state_offset);
				c_animation_channel *channel = &state->channels[0];

				if (state->graph_tag_index != NONE && channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
				{
					s_animation_view *animation = (s_animation_view *)channel->animation_channel_get_clip();
					real time = 0.0f;
					real remaining;
					long frames;

					if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
						time = channel->frame_position * (1.0f / 30.0f);
					remaining = ((real)animation->frame_count * (1.0f / 30.0f) - time) * 30.0f;
					frames = real_to_long(remaining);
					result = ((short)frames - 2 > 0) ? (short)frames - 2 : 0;
				}
			}
		}
	}
	return result;
}

/* the scenery object type definition: its callbacks, then its type list
   (object, then scenery) */
bool __stdcall scenery_create(long scenery_index, void *placement, bool *result);
bool __stdcall scenery_advance_animation(long scenery_index);
void __stdcall scenery_on_removal(long scenery_index);

struct s_scenery_type_definition
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	short unknown0c;
	short unknown0e;
	void *unknown10[4];
	void (__stdcall *handler20)(long);
	void *unknown24[2];
	bool (__stdcall *handler2c)(long, void *, bool *);
	void (__stdcall *handler30)(long, s_scenery_placement *);
	void *unknown34[2];
	void (__stdcall *handler3c)(long);
	bool (__stdcall *handler40)(long);
	void *unknown44[11];
	void (__stdcall *handler70)(long, transform4x3f *);
	void *unknown74[4];
	void *types[2];
	byte unknown8c[0xc8 - 0x8c];
};

struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
extern s_scenery_type_definition g_object_type_scenery;

s_scenery_type_definition g_object_type_scenery =
{
	"scenery",
	'scen',
	0x13c,
	0x50,
	0x58,
	0x5c,
	{ 0, 0, 0, 0 },
	scenery_on_structure_loaded,
	{ 0 },
	scenery_create,
	scenery_apply_scenario_placement,
	{ 0 },
	scenery_on_removal,
	scenery_advance_animation,
	{ 0 },
	scenery_adjust_root_matrix,
	{ 0 },
	{ &g_object_type_base, &g_object_type_scenery }
};

bool scenery_animation_begin(long object_index, long animation_name, short frame, long attached_object_index, bool interpolate, bool loop, long animation_graph_index);

/* starts a scenery's default looping animation; flag 0 says it plays */
// @retail 0x10a3f0
void scenery_play_default_animation(long scenery_index)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);

	scenery->flags &= ~1;
	if (SCENERY_GET(scenery_index)->animation_state_offset != NONE)
	{
		long graph_tag_index = ((s_scenery_animation_state *)((byte *)scenery + scenery->animation_state_offset))->graph_tag_index;

		if (graph_tag_index != NONE &&
			scenery_animation_begin(scenery_index, 0x400000c, 0, NONE, false, true, graph_tag_index))
		{
			scenery->flags |= 1;
		}
	}
}

struct s_scenery_placement_entry
{
	byte unknown00[0x58];
	short name_index;
	byte unknown5a[2];
};

struct s_scenery_scenario_view
{
	byte unknown00[0x54];
	s_scenery_placement_entry *entries;
};

extern long *g_havok_scenery_map;
struct c_shape_global_owner;
extern c_shape_global_owner *g_havok_bsp_shape_collection;
void havok_object_wake_neighbors(long object_index);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_request_late_update(long object_index);
void __stdcall object_play_animation_event(long user, real frame, s_animation_frame_event const *event);

// Sets up new scenery: lighting, default animation, and its place in the table that surfaces look up.
// @retail 0x10a1b0
bool __stdcall scenery_create(long scenery_index, void *placement, bool *result)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);
	long name_index = NONE;
	if (scenery->placement_index != NONE)
		name_index = ((s_scenery_scenario_view *)g_scenario)->entries[scenery->placement_index].name_index - 1;
	scenery_find_lightmap_entry(scenery_index);
	scenery->attached_object_index = NONE;
	scenery->pathfinding_policy = 3;
	object_set_physics_at_rest(scenery_index, true);
	scenery_play_default_animation(scenery_index);
	scenery->flags = 0;
	if (name_index != NONE)
		g_havok_scenery_map[name_index] = scenery_index;
	return true;
}

// Wakes the bodies around the scenery and takes it out of the table that surfaces look up, once.
// @retail 0x10a250
void __stdcall scenery_unregister(long scenery_index)
{
    s_scenery *scenery = SCENERY_GET(scenery_index);
    havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
    if (!(scenery->flags & 2))
    {
        s_scenery *current = SCENERY_GET(scenery_index);
        if (current->placement_index != NONE)
        {
            long name_index = ((s_scenery_scenario_view *)g_scenario)->entries[current->placement_index].name_index - 1;
            if (name_index != NONE)
            {
                if (g_havok_bsp_shape_collection != NULL)
                    havok_object_wake_neighbors(scenery_index);
                g_havok_scenery_map[name_index] = NONE;
            }
        }
        scenery->flags |= 2;
    }
}

// Advances the scenery's animation by a tick; true when that has more than one frame.
// @retail 0x10a2f0
bool __stdcall scenery_advance_animation(long scenery_index)
{
	bool result = false;
	s_scenery *scenery = SCENERY_GET(scenery_index);
	switch (SCENERY_GET(scenery_index)->animation_state_offset)
	{
	case NONE:
		break;
	default:
		{
			s_animation_state *state = (s_animation_state *)((byte *)scenery + scenery->animation_state_offset);
			state->update(object_play_animation_event, scenery_index, 0, NULL, NULL);
			c_animation_channel *channel = &state->channels[0];
			if (state->graph_tag_index != NONE && channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
			{
				s_animation *animation = animation_graph_resolve_and_request(graph_tag_get(channel->graph_tag_index), channel->animation_id);
				if (((s_animation_view *)animation)->frame_count > 1)
				{
					object_request_late_update(scenery_index);
					result = true;
				}
			}
		}
	}
	return result;
}

struct s_scenery_model_part
{
	byte unknown00[5];
	char index;
	byte unknown06[2];
};

struct s_scenery_model_region
{
	long name;
	char index;
	byte unknown05[3];
	long count;
	s_scenery_model_part *parts;
};

struct s_scenery_model_view
{
	byte unknown00[0xc];
	long graph_index;
	byte unknown10[0x70 - 0x10];
	long count;
	s_scenery_model_region *regions;
};

struct s_scenery_graph_part
{
	byte unknown00[0xc];
	long value;
	byte unknown10[4];
};

struct s_scenery_graph_region
{
	long name;
	long count;
	s_scenery_graph_part *parts;
};

struct s_scenery_graph_view
{
	byte unknown00[0x20];
	s_scenery_graph_region *regions;
};

struct s_physics_node_matrices;
bool object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index);

// Tells whether placed scenery has physics shapes, or one collision shape in every variant of its regions.
// @retail 0x10a520
bool scenery_has_collision_surfaces(long object_index)
{
	s_scenery_header *header = &((s_scenery_header *)g_object_headers->data)[object_index & 0xffff];
	s_scenery_definition *definition = TAG_DATA(s_scenery_definition, header->scenery->definition_index);
	bool result = false;
	byte info[0x54];
	if (header->cluster_index != NONE)
	{
		if (object_model_bind_transforms((s_physics_node_matrices *)info, object_index))
			result = true;
		else if (definition->model_index != NONE)
		{
			s_scenery_model_view *model = TAG_DATA(s_scenery_model_view, definition->model_index);
			if (model->graph_index != NONE && model->count > 0)
			{
				s_scenery_graph_view *graph = TAG_DATA(s_scenery_graph_view, model->graph_index);
				for (long i = 0; i < model->count; i++)
				{
					s_scenery_model_region *region = &model->regions[i];
					if (region->index != NONE)
					{
						s_scenery_graph_region *graph_region = &graph->regions[region->index];
						if (region->count > 0)
						{
							long count = 0;
							for (long j = 0; j < region->count; j++)
							{
								char index = region->parts[j].index;
								if (index != NONE && graph_region->parts[index].value == 1)
									count++;
							}
							if (region->count != count)
							{
								result = false;
								break;
							}
							result = true;
						}
					}
				}
			}
		}
	}
	return result;
}

// Takes scenery that is being removed out of the table that surfaces look up.
// @retail 0x10a240
void __stdcall scenery_on_removal(long scenery_index)
{
    scenery_unregister(scenery_index);
}
