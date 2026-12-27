// @flags /O2 /arch:SSE /Gr
/* Scenery objects use scenario placements to choose pathfinding and baked lighting for the current level section (BSP).
   Their callbacks also control animation and register scenery objects for collision surface lookups.
   Start at g_object_type_scenery for the list of callbacks. */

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
#include "layout_checks.h"
#include "model_tag.h"
#include "render_model_tag.h"

#include "scenery.h"
#include "scenario_object_placement.h"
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

	/* How characters' pathfinding treats scenery, as a placement numbers it: as an obstacle, not as an
	   obstacle, or by the sectors that the BSP keeps for the object (its owner). */
	_scenery_placement_pathfinding_inherit = 0,
	_scenery_placement_keep_obstacle = 1,
	_scenery_placement_skip_obstacle = 2,
	_scenery_placement_bsp_owner = 3,

	/* The same policies as the definition and the live object number them. */
	_scenery_pathfinding_skip_obstacle = 0,
	_scenery_pathfinding_bsp_owner = 1,
	_scenery_pathfinding_keep_obstacle = 2,
	_scenery_pathfinding_default = 3,

	/* Bits of s_scenery_object_datum::object_flags. */
	k_object_has_pathfinding_bit = 22,
	k_object_skip_pathfinding_obstacle_bit = 23
};

#define k_scenery_animation_frame_margin 2

/* One BSP's pathfinding owner for a piece of scenery, or NONE. */
struct s_scenery_bsp_entry
{
	short unknown00;
	short owner_index;
};
CHECK_SIZE(s_scenery_bsp_entry, 4);

// A piece of scenery placed in the scenario. It gives the type_specific bytes of s_scenario_object_placement
// their own fields.
struct s_scenery_placement
{
	byte unknown00[0x4c];
	short pathfinding_policy;
	byte unknown4e[2];
	long bsp_entry_count;
	s_scenery_bsp_entry *bsp_entries;
	short mapping_index; // One-based index in the Havok scenery map. Zero leaves the object out.
	word multiplayer_flags;
};
CHECK_OFFSET(s_scenery_placement, pathfinding_policy, 0x4c);
CHECK_OFFSET(s_scenery_placement, bsp_entries, 0x54);
CHECK_OFFSET(s_scenery_placement, mapping_index, 0x58);
CHECK_SIZE(s_scenery_placement, 0x5c);

/* The scenario's scenery placements and their palette. */
struct s_scenery_scenario_view
{
	byte unknown00[0x50];
	long placement_count;
	s_scenery_placement *placements;
	long palette_count;
	s_scenario_palette_entry *palette;
};
CHECK_OFFSET(s_scenery_scenario_view, placement_count, 0x50);
CHECK_OFFSET(s_scenery_scenario_view, palette_count, 0x58);
CHECK_SIZE(s_scenery_scenario_view, 0x60);

/* The baked lighting of the loaded BSP. */
s_lightmap_tag_view *g_level_baked_lighting;

// Each object carries its node matrices and animation state at offsets from its own base.
#define SCENERY_GET(index) ((s_scenery_object_datum *)OBJECT_DATUM_AT(index))
#define TAG_DATA(type, index) ((type *)g_tag_instances[(index) & k_tag_index_mask].bytes)

/* Finds the scenery's entry in the baked lighting (lightmap) by its placement and its render model's checksum,
   and stores the index, or NONE. */
// @retail 0x10a820
void scenery_find_lightmap_entry(long scenery_index)
{
	s_scenery_object_datum *scenery = SCENERY_GET(scenery_index);
	s_scenery_definition *definition = TAG_DATA(s_scenery_definition, scenery->definition_index);
	long result = NONE;

	if (definition->model_index != NONE &&
		scenery_get_lightmap_policy(scenery_index) != _scenery_lightmap_policy_without_entry)
	{
		long render_model_index = TAG_DATA(s_model_tag_view, definition->model_index)->render_model_index;
		if (render_model_index != NONE)
		{
			// The placement identifier begins with the unique ID and includes the origin BSP, type and source.
			// The lightmap compares the last two as unsigned bytes.
			result = lightmap_find_object_entry((s_scenery_location *)&scenery->placement_identifier,
				TAG_DATA(s_render_model_tag_view, render_model_index)->checksum);
		}
	}
	scenery->lightmap_entry_index = result;
}

/* Looks up the scenery's lightmap entry again after a BSP load, because each BSP has its own baked lighting. */
// @retail 0x10a030
void __stdcall scenery_on_structure_loaded(long scenery_index)
{
	scenery_find_lightmap_entry(scenery_index);
}

// Resolves the scenery's pathfinding policy from its definition and any placement override.
// The placement and the definition use different numbering for the same policies.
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
		case _scenery_placement_keep_obstacle:
			result = _scenery_pathfinding_keep_obstacle;
			break;
		case _scenery_placement_skip_obstacle:
			result = _scenery_pathfinding_skip_obstacle;
			break;
		case _scenery_placement_bsp_owner:
			result = _scenery_pathfinding_bsp_owner;
			break;
		default:
			result = _scenery_pathfinding_default;
			break;
		}
	}
	return result;
}

// Returns the lightmap policy from the scenery's tag.
// @retail 0x10a0b0
short scenery_get_lightmap_policy(long scenery_index)
{
	return TAG_DATA(s_scenery_definition, SCENERY_GET(scenery_index)->definition_index)->lightmap_policy;
}

// Sets or clears one bit of an object's flags.
static inline void flags_set_bit(dword *flags, long bit, bool enabled)
{
	if (enabled)
		*flags |= 1 << bit;
	else
		*flags &= ~(1 << bit);
}

// Applies the placement's pathfinding policy and refreshes the scenery's cluster record.
// The BSP owner policy skips the obstacle even when the loaded BSP has no owner.
// @retail 0x10a0f0
void __stdcall scenery_apply_scenario_placement(long scenery_index, s_scenery_placement *placement)
{
	s_scenery_object_datum *scenery = SCENERY_GET(scenery_index);
	scenery->pathfinding_owner_index = NONE;
	flags_set_bit(&scenery->object_flags, k_object_has_pathfinding_bit, false);
	flags_set_bit(&scenery->object_flags, k_object_skip_pathfinding_obstacle_bit, false);
	scenery->pathfinding_policy = scenery_get_pathfinding_policy(scenery->definition_index, placement);
	switch (scenery->pathfinding_policy)
	{
	case _scenery_pathfinding_bsp_owner:
		if (g_scenario_loaded_structure >= 0 && g_scenario_loaded_structure < placement->bsp_entry_count)
		{
			s_scenery_bsp_entry *entry = &placement->bsp_entries[g_scenario_loaded_structure];
			scenery->pathfinding_owner_index = entry->owner_index;
			if (entry->owner_index != NONE)
				flags_set_bit(&scenery->object_flags, k_object_has_pathfinding_bit, true);
		}
		// Fall through even when this BSP has no owner.
	case _scenery_pathfinding_skip_obstacle:
	case _scenery_pathfinding_default:
		flags_set_bit(&scenery->object_flags, k_object_skip_pathfinding_obstacle_bit, true);
		break;
	default:
		break;
	}
	object_refresh_cluster_record(scenery_index);
}

// Moves the scenery's root matrix along with the object it follows during an animation, by the transform of that
// object's first node.
// @retail 0x10a390
void __stdcall scenery_adjust_root_matrix(long scenery_index, transform4x3f *matrix)
{
	s_scenery_object_datum *scenery = SCENERY_GET(scenery_index);

	if (scenery->attached_object_index != NONE && object_try_get(scenery->attached_object_index, NONE))
	{
		s_object_common_datum *attached_object = OBJECT_DATUM_AT(scenery->attached_object_index);
		transform4x3f *nodes = (transform4x3f *)((byte *)attached_object + attached_object->node_matrices_offset);

		matrix4x3_concatenate(nodes, matrix, matrix);
	}
}

// Returns how many frames of the scenery's clip are left. The end is reported two frames early. Other objects
// and scenery without a clip give zero.
// @retail 0x10a460
long scenery_get_animation_frames_left(long object_index)
{
	long result = 0;

	if (object_index != NONE)
	{
		if (((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].type ==
			_object_kind_scenery)
		{
			s_scenery_object_datum *scenery = SCENERY_GET(object_index);

			if (SCENERY_GET(object_index)->animation_state_offset != NONE)
			{
				s_animation_state *state = (s_animation_state *)((byte *)scenery + scenery->animation_state_offset);
				c_animation_channel *channel = &state->channels[_animation_channel_base];

				if (state->graph_tag_index != NONE && channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
				{
					s_animation *animation = channel->animation_channel_get_clip();
					real elapsed_seconds = 0.0f;
					real remaining_frames;
					long frames;

					// Recheck the channel after requesting the clip.
					if (channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
						elapsed_seconds = channel->frame_position * (1.0f / k_animation_frames_per_second);
					remaining_frames = ((real)animation->frame_count * (1.0f / k_animation_frames_per_second) -
						elapsed_seconds) * k_animation_frames_per_second;
					frames = real_to_long(remaining_frames);
					result = ((short)frames - k_scenery_animation_frame_margin > 0) ?
						(short)frames - k_scenery_animation_frame_margin : 0;
				}
			}
		}
	}
	return result;
}

bool __stdcall scenery_create(long scenery_index, void *placement, bool *out_of_memory);
bool __stdcall scenery_advance_animation(long scenery_index);
void __stdcall scenery_on_removal(long scenery_index);

/* The scenery callback table has the layout of s_object_type_definition. Dispatch visits the base object
   table first and the scenery table second. A zero entry supplies no callback for that type. */
struct s_scenery_type_definition
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *callbacks_before_structure_loaded[4];  /* initialize through map_end */
	void (__stdcall *on_structure_loaded)(long);
	void *callbacks_after_structure_loaded[2];  /* on_structure_unloading and adjust_placement */
	bool (__stdcall *create)(long, void *, bool *);
	void (__stdcall *place)(long, s_scenery_placement *);
	void *callbacks_before_removal[2];  /* release_groups and finish_creation */
	void (__stdcall *remove_object)(long);
	bool (__stdcall *update)(long);
	void *callbacks_before_root_matrix[11];  /* late_update through adjust_node_orientations */
	void (__stdcall *adjust_root_matrix)(long, transform4x3f *);
	void *callbacks_after_root_matrix[4];  /* adjust_node_matrices through callback_80 */
	void *type_hierarchy[k_object_type_hierarchy_size];
	s_object_type_definition *next;
};

CHECK_OFFSET(s_scenery_type_definition, adjust_root_matrix, 0x70);
CHECK_OFFSET(s_scenery_type_definition, type_hierarchy, 0x84);
CHECK_SIZE(s_scenery_type_definition, 0xc8);

s_scenery_type_definition g_object_type_scenery =
{
	"scenery",
	_tag_code_scenery,
	sizeof(s_scenery_object_datum),
	offsetof(s_scenery_scenario_view, placement_count),
	offsetof(s_scenery_scenario_view, palette_count),
	sizeof(s_scenery_placement),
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

// Starts the scenery's idle loop and records whether it started successfully.
// @retail 0x10a3f0
void scenery_play_default_animation(long scenery_index)
{
	s_scenery_object_datum *scenery = SCENERY_GET(scenery_index);

	scenery->flags &= ~k_scenery_default_animation_playing_flag;
	if (SCENERY_GET(scenery_index)->animation_state_offset != NONE)
	{
		long graph_tag_index = ((s_animation_state *)((byte *)scenery + scenery->animation_state_offset))->graph_tag_index;

		if (graph_tag_index != NONE &&
			scenery_animation_begin(scenery_index, _animation_idle, 0, NONE, false, true, graph_tag_index))
		{
			scenery->flags |= k_scenery_default_animation_playing_flag;
		}
	}
}

// Initializes the scenery's baked lighting, physics and animation and always returns true.
// Registers the scenery for surface lookups if the placement has a mapping.
// Creation clears the flags even after starting the idle loop. It leaves out_of_memory untouched.
// @retail 0x10a1b0
bool __stdcall scenery_create(long scenery_index, void *placement, bool *out_of_memory)
{
	s_scenery_object_datum *scenery = SCENERY_GET(scenery_index);
	long mapping_index = NONE;
	if (scenery->scenario_placement_index != NONE)
		mapping_index =
			((s_scenery_scenario_view *)g_scenario)->placements[scenery->scenario_placement_index].mapping_index - 1;
	scenery_find_lightmap_entry(scenery_index);
	scenery->attached_object_index = NONE;
	scenery->pathfinding_policy = _scenery_pathfinding_default;
	object_set_physics_at_rest(scenery_index, true);
	scenery_play_default_animation(scenery_index);
	scenery->flags = 0;
	if (mapping_index != NONE)
		g_havok_scenery_map[mapping_index] = scenery_index;
	return true;
}

// Removes the scenery from the surface lookup table, waking neighboring bodies first when
// the BSP shape collection is present. A Havok tree agent finds the child shapes in a collision tree
// that overlap another shape's search box. Every call, even a repeated one, disables reuse of the
// last search results for all tree agents. They search again on their next collision check.
// @retail 0x10a250
void __stdcall scenery_unregister(long scenery_index)
{
	s_scenery_object_datum *scenery = SCENERY_GET(scenery_index);
	havok_set_tree_agent_reuse(s_havok_tree_reuse_flag(false));
	if (!(scenery->flags & k_scenery_unregistered_flag))
	{
		// The scenery is looked up again after disabling tree agent reuse to match the original's code.
		s_scenery_object_datum *current = SCENERY_GET(scenery_index);
		if (current->scenario_placement_index != NONE)
		{
			long mapping_index =
				((s_scenery_scenario_view *)g_scenario)->placements[current->scenario_placement_index].mapping_index - 1;
			if (mapping_index != NONE)
			{
				if (g_havok_bsp_shape_collection != NULL)
					havok_object_wake_neighbors(scenery_index);
				g_havok_scenery_map[mapping_index] = NONE;
			}
		}
		scenery->flags |= k_scenery_unregistered_flag;
	}
}

// Advances the scenery's animation and returns true to keep the object awake for a clip with more than one frame.
// Such a clip also needs another update after physics, which this function requests.
// @retail 0x10a2f0
bool __stdcall scenery_advance_animation(long scenery_index)
{
	bool result = false;
	s_scenery_object_datum *scenery = SCENERY_GET(scenery_index);
	switch (SCENERY_GET(scenery_index)->animation_state_offset)
	{
	case NONE:
		break;
	default:
		{
			s_animation_state *state = (s_animation_state *)((byte *)scenery + scenery->animation_state_offset);
			state->update(object_play_animation_event, scenery_index, 0, NULL, NULL);
			c_animation_channel *channel = &state->channels[_animation_channel_base];
			if (state->graph_tag_index != NONE && channel->graph_tag_index != NONE && channel->animation_id.index != NONE)
			{
				s_animation *animation = animation_graph_resolve_and_request(
					graph_tag_get(channel->graph_tag_index), channel->animation_id);
				if (animation->frame_count > 1)
				{
					object_request_late_update(scenery_index);
					result = true;
				}
			}
		}
	}
	return result;
}

// The parts of the scenery's collision model tag that the next function reads.
struct s_scenery_collision_permutation
{
	byte unknown00[0xc];
	long bsp_tree_count; // The BSP entries have a separate count at 0x4.
	byte unknown10[4];
};

struct s_scenery_collision_region
{
	long name;
	long permutation_count;
	s_scenery_collision_permutation *permutations;
};

struct s_scenery_collision_model_view
{
	byte unknown00[0x20];
	s_scenery_collision_region *regions;
};

CHECK_SIZE(s_scenery_collision_permutation, 0x14);
CHECK_SIZE(s_scenery_collision_region, 0xc);
CHECK_OFFSET(s_scenery_collision_model_view, regions, 0x20);

// Returns true if the scenery qualifies to supply surfaces to the level's collision shape.
// The scenery must be in a cluster. A physics model passes this test, but the caller
// still checks which of its bodies qualify. Without a physics model, this function
// checks the collision trees (BSPs) of the collision model.
// @retail 0x10a520
bool scenery_has_collision_surfaces(long object_index)
{
	s_object_header_datum *header =
		&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_scenery_definition *definition = TAG_DATA(s_scenery_definition, header->object->definition_index);
	bool result = false;
	// Keep the byte buffer so the compiler uses the original stack alignment.
	byte physics_matrices[sizeof(s_physics_node_matrices)];
	if (header->cluster_index != NONE)
	{
		if (object_model_bind_transforms((s_physics_node_matrices *)physics_matrices, object_index))
			result = true;
		else if (definition->model_index != NONE)
		{
			s_model_tag_view *model = TAG_DATA(s_model_tag_view, definition->model_index);
			if (model->collision_model_index != NONE && model->region_count > 0)
			{
				s_scenery_collision_model_view *collision_model =
					TAG_DATA(s_scenery_collision_model_view, model->collision_model_index);

				// A region is a model part. A permutation is one version of that part.
				// At least one region mapped to the collision model must have permutations.
				// Every permutation in each such region must map to a collision permutation
				// with exactly one BSP tree.
				for (long i = 0; i < model->region_count; i++)
				{
					s_model_region_mapping *region = &model->region_mappings[i];
					if (region->collision_index != NONE)
					{
						s_scenery_collision_region *collision_region = &collision_model->regions[region->collision_index];
						if (region->permutation_count > 0)
						{
							long mapped_count = 0;
							for (long j = 0; j < region->permutation_count; j++)
							{
								char collision_index = region->permutations[j].collision_index;
								if (collision_index != NONE &&
									collision_region->permutations[collision_index].bsp_tree_count == 1)
									mapped_count++;
							}
							if (region->permutation_count != mapped_count)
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

// Takes scenery out of the surface lookup table when its object is removed.
// @retail 0x10a240
void __stdcall scenery_on_removal(long scenery_index)
{
	scenery_unregister(scenery_index);
}
