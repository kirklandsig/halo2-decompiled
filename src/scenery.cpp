// @flags /O2 /arch:SSE /Gr
/* Scenery objects use scenario placements to choose pathfinding and baked lighting for the current BSP.
   Their callbacks also control animation and register collision surfaces. */

#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "havok_tree_agent_reuse.h"
#include "x87_round.h"
#include "globals.h"
#include "matrix_products.h"
#include "animation_graph_lookups.h"
#include "animation_playback_sampling.h"
#include "animation_state.h"
#include "breakable_surface_destruction.h"

#include "scenery.h"
#include "object_queries.h"
#include "lightmap_object_lookup.h"
#include "object_transforms.h"
#include "object_base_type.h"
#include "scenery_animation.h"
#include "havok_scenery_map.h"
#include "havok_bsp_surface_shapes.h"
#include "game_havok_world.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "machine_object_type.h"
#include "object_model_transforms.h"

enum
{
	_tag_code_scenery = 'scen',
	k_scenery_scenario_placements_offset = 0x50,
	k_scenery_scenario_palette_offset = 0x58,
	k_scenery_scenario_placement_size = 0x5c,
	k_scenery_animation_channel_count = 3,
	k_physics_node_matrices_size = 0x54,
	_scenery_lightmap_policy_excluded = 2,
	_scenery_placement_pathfinding_inherit = 0,
	_scenery_pathfinding_bsp_owner = 1,
	_scenery_pathfinding_default = 3,
	k_object_has_pathfinding_bit = 22,
	k_object_skip_pathfinding_obstacle_bit = 23
};

#define k_animation_frames_per_second 30.0f
#define k_scenery_animation_frame_margin 2
#define k_scenery_default_animation_playing_flag 1
#define k_scenery_unregistered_flag 2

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
	long render_model_index;
};

struct s_scenery_render_model_view
{
	byte unknown00[8];
	long checksum;
};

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

struct s_animation_view
{
	byte unknown00[0x14];
	short frame_count;
};

struct s_scenery_animation_state
{
	c_animation_channel channels[k_scenery_animation_channel_count];
	byte unknown60[8];
	long graph_tag_index;
};

s_lightmap_tag_view *g_level_baked_lighting;

#define SCENERY_GET(index) (((s_scenery_header *)g_object_headers->data)[(index) & 0xffff].scenery)
#define TAG_DATA(type, index) ((type *)g_tag_instances[(index) & 0xffff].bytes)

/* Match the placement and render model checksum to a lightmap entry, or store NONE. */
// @retail 0x10a820
void scenery_find_lightmap_entry(long scenery_index)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);
	s_scenery_definition *definition = TAG_DATA(s_scenery_definition, scenery->definition_index);
	long result = NONE;

	if (definition->model_index != NONE && scenery_get_lightmap_policy(scenery_index) != _scenery_lightmap_policy_excluded)
	{
		long render_model_index = TAG_DATA(s_model_definition_view, definition->model_index)->render_model_index;
		if (render_model_index != NONE)
			result = lightmap_find_object_entry(&scenery->location, TAG_DATA(s_scenery_render_model_view, render_model_index)->checksum);
	}
	scenery->lightmap_entry_index = result;
}

/* Refresh the lightmap index because each BSP has its own baked lighting. */
// @retail 0x10a030
void __stdcall scenery_on_structure_loaded(long scenery_index)
{
	scenery_find_lightmap_entry(scenery_index);
}

/* Placement policy 0 inherits the definition's policy. The other placement values override it. */
// @retail 0x10a040
short __fastcall scenery_get_pathfinding_policy(long definition_index, s_scenery_placement *placement)
{
	/* Taking the address keeps placement on the stack to match the original's code. */
	s_scenery_placement *const *placement_reference = &placement;
	short result = _scenery_pathfinding_default;

	if (definition_index != NONE)
	{
		switch ((*placement_reference)->pathfinding_policy)
		{
		case _scenery_placement_pathfinding_inherit:
			result = TAG_DATA(s_scenery_definition, definition_index)->pathfinding_policy;
			break;
		case 1:
			result = 2;
			break;
		case 2:
			result = 0;
			break;
		case 3:
			result = _scenery_pathfinding_bsp_owner;
			break;
		default:
			result = _scenery_pathfinding_default;
			break;
		}
	}
	return result;
}

/* Policy 2 excludes the scenery from baked lighting lookup. */
// @retail 0x10a0b0
short scenery_get_lightmap_policy(long scenery_index)
{
	return TAG_DATA(s_scenery_definition, SCENERY_GET(scenery_index)->definition_index)->lightmap_policy;
}

static inline void flags_set_bit(dword *flags, long bit, bool value)
{
	if (value)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

/* Policy 1 looks up a pathfinding owner in the loaded BSP and marks pathfinding if valid, then falls
   through to skip the obstacle as policies 0 and 3 do. */
// @retail 0x10a0f0
void __stdcall scenery_apply_scenario_placement(long scenery_index, s_scenery_placement *placement)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);
	scenery->pathfinding_owner_index = NONE;
	flags_set_bit(&scenery->object_flags, k_object_has_pathfinding_bit, false);
	flags_set_bit(&scenery->object_flags, k_object_skip_pathfinding_obstacle_bit, false);
	scenery->pathfinding_policy = scenery_get_pathfinding_policy(scenery->definition_index, placement);
	switch (scenery->pathfinding_policy)
	{
	case _scenery_pathfinding_bsp_owner:
		if (g_scenario_loaded_structure >= 0 && g_scenario_loaded_structure < placement->entry_count)
		{
			s_scenery_bsp_entry *entry = &placement->entries[g_scenario_loaded_structure];
			scenery->pathfinding_owner_index = entry->value;
			if (entry->value != NONE)
				flags_set_bit(&scenery->object_flags, k_object_has_pathfinding_bit, true);
		}
	case 0:
	case _scenery_pathfinding_default:
		flags_set_bit(&scenery->object_flags, k_object_skip_pathfinding_obstacle_bit, true);
		break;
	default:
		break;
	}
	object_refresh_cluster_record(scenery_index);
}

// Apply the reference object's first node transform to the scenery's root matrix.
// @retail 0x10a390
void __stdcall scenery_adjust_root_matrix(long scenery_index, transform4x3f *matrix)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);

	if (scenery->attached_object_index != NONE && object_try_get(scenery->attached_object_index, NONE))
	{
		s_scenery *attached_object = SCENERY_GET(scenery->attached_object_index);
		transform4x3f *nodes = (transform4x3f *)((byte *)attached_object + attached_object->node_matrices_offset);

		matrix4x3_concatenate(nodes, matrix, matrix);
	}
}

/* Subtract two frames from the remaining animation time at 30 frames per second and clamp the result to
   zero. */
// @retail 0x10a460
long scenery_get_animation_frames_left(long object_index)
{
	long result = 0;

	if (object_index != NONE)
	{
		if (((s_scenery_header *)g_object_headers->data)[object_index & 0xffff].type == _object_kind_scenery)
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
						time = channel->frame_position * (1.0f / k_animation_frames_per_second);
					remaining = ((real)animation->frame_count * (1.0f / k_animation_frames_per_second) - time) * k_animation_frames_per_second;
					frames = real_to_long(remaining);
					result = ((short)frames - k_scenery_animation_frame_margin > 0) ? (short)frames - k_scenery_animation_frame_margin : 0;
				}
			}
		}
	}
	return result;
}

/* The scenery type inherits the base object callbacks. */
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

s_scenery_type_definition g_object_type_scenery =
{
	"scenery",
	_tag_code_scenery,
	sizeof(s_scenery),
	k_scenery_scenario_placements_offset,
	k_scenery_scenario_palette_offset,
	k_scenery_scenario_placement_size,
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

/* Bit 0 records whether the default loop started successfully. */
// @retail 0x10a3f0
void scenery_play_default_animation(long scenery_index)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);

	scenery->flags &= ~k_scenery_default_animation_playing_flag;
	if (SCENERY_GET(scenery_index)->animation_state_offset != NONE)
	{
		long graph_tag_index = ((s_scenery_animation_state *)((byte *)scenery + scenery->animation_state_offset))->graph_tag_index;

		if (graph_tag_index != NONE &&
			scenery_animation_begin(scenery_index, _animation_idle, 0, NONE, false, true, graph_tag_index))
		{
			scenery->flags |= k_scenery_default_animation_playing_flag;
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

/* Register the scenery for surface lookups using the placement's one-based name index. Creation clears
   the flags even after starting the default loop. */
// @retail 0x10a1b0
bool __stdcall scenery_create(long scenery_index, void *placement, bool *result)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);
	long name_index = NONE;
	if (scenery->placement_index != NONE)
		name_index = ((s_scenery_scenario_view *)g_scenario)->entries[scenery->placement_index].name_index - 1;
	scenery_find_lightmap_entry(scenery_index);
	scenery->attached_object_index = NONE;
	scenery->pathfinding_policy = _scenery_pathfinding_default;
	object_set_physics_at_rest(scenery_index, true);
	scenery_play_default_animation(scenery_index);
	scenery->flags = 0;
	if (name_index != NONE)
		g_havok_scenery_map[name_index] = scenery_index;
	return true;
}

/* Bit 1 prevents repeated removal from the surface lookup table and repeated wakeups of nearby bodies. */
// @retail 0x10a250
void __stdcall scenery_unregister(long scenery_index)
{
	s_scenery *scenery = SCENERY_GET(scenery_index);
	havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
	if (!(scenery->flags & k_scenery_unregistered_flag))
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
		scenery->flags |= k_scenery_unregistered_flag;
	}
}

/* Advance one tick. Return true when a clip has multiple frames and needs a late update. */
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
	long collision_model_index;
	byte unknown10[0x70 - 0x10];
	long count;
	s_scenery_model_region *regions;
};

struct s_scenery_collision_part
{
	byte unknown00[0xc];
	long bsp_count;
	byte unknown10[4];
};

struct s_scenery_collision_region
{
	long name;
	long count;
	s_scenery_collision_part *parts;
};

struct s_scenery_collision_model_view
{
	byte unknown00[0x20];
	s_scenery_collision_region *regions;
};

/* Scenery in a cluster qualifies immediately if it has a physics model. Otherwise at least one
   indexed model region must have parts, and every part in each such region must map to exactly one
   collision BSP. */
// @retail 0x10a520
bool scenery_has_collision_surfaces(long object_index)
{
	s_scenery_header *header = &((s_scenery_header *)g_object_headers->data)[object_index & 0xffff];
	s_scenery_definition *definition = TAG_DATA(s_scenery_definition, header->scenery->definition_index);
	bool result = false;
	byte physics_matrices[k_physics_node_matrices_size];
	if (header->cluster_index != NONE)
	{
		if (object_model_bind_transforms((s_physics_node_matrices *)physics_matrices, object_index))
			result = true;
		else if (definition->model_index != NONE)
		{
			s_scenery_model_view *model = TAG_DATA(s_scenery_model_view, definition->model_index);
			if (model->collision_model_index != NONE && model->count > 0)
			{
				s_scenery_collision_model_view *collision_model = TAG_DATA(s_scenery_collision_model_view, model->collision_model_index);
				for (long i = 0; i < model->count; i++)
				{
					s_scenery_model_region *region = &model->regions[i];
					if (region->index != NONE)
					{
						s_scenery_collision_region *collision_region = &collision_model->regions[region->index];
						if (region->count > 0)
						{
							long count = 0;
							for (long j = 0; j < region->count; j++)
							{
								char index = region->parts[j].index;
								if (index != NONE && collision_region->parts[index].bsp_count == 1)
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

// @retail 0x10a240
void __stdcall scenery_on_removal(long scenery_index)
{
	scenery_unregister(scenery_index);
}
