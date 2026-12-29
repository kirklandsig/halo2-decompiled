// @flags /O2 /Ob1 /arch:SSE /Gr
// Animation playback looks up clips (single animations) by name or by mode, weapon and action.
// Modes include stances such as crouching. The parameter set names the action, such as moving forward.
// A graph tag is the record that ties clips to a skeleton.
// It can inherit clips from other graphs and map their nodes (bones) to its own. A clip ID gives
// the inheritance index (NONE for this graph) and the clip's index in that graph.
// Start at s_graph_tag::animation_get near the end for a base animation.
// Other lookups find transitions, aiming poses, vehicle suspension settings, frame events
// and pairs of markers (named points on models). These routines also choose variants, request data
// for playback, sum consecutive movement values and build node matrices for normal and mirrored poses.

#include "string_handles.h"
#include "render_model_tag.h"
#include "scratch_pose.h"
#include "base_definitions.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "animation_graph_lookups.h"
#include "animation_cache.h"
#include "real_math_types.h"
#include "quaternion_and_segment_math.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "layout_checks.h"
#include "estimate_instructions.h"
#include "first_person_limits.h"

enum
{
	k_animation_root_node = 0,
	_weapon_lookup_exact = 0
};

// Both marker searches start with the exact names (_marker_pair_exact). The weapon fallbacks replace
// the class, then the mode, then both with "any".
enum
{
	_mode_pair_any_mode = 1,
	k_mode_pair_step_count = 2
};

enum
{
	_weapon_pair_any_class = 1,
	_weapon_pair_any_mode = 2,
	_weapon_pair_any_mode_and_class = 3,
	k_weapon_pair_step_count = 4
};

// Returns the graph at the given inheritance index, or null if the entry is unavailable.
// The lookup checks the upper bound only. Callers must supply a nonnegative index.
// @retail 0x1dafc0
s_graph_tag *animation_graph_lookup_parent(s_graph_tag *graph, long graph_index)
{
	return graph_inherited_get(graph, graph_index);
}

/* Requests an urgent read of a clip's streamed resource, a block of data loaded on demand.
   The index must name a local clip. A queued request keeps its priority. */
inline void graph_animation_request(s_graph_tag *graph, long animation_index)
{
	s_animation *animation = graph_animation_get(graph, animation_index);

	if (animation->internal_flags & k_animation_is_in_resource_flag)
	{
		s_cache_resource *resource = &graph->resources[animation->resource_index];

		if (resource->streamed)
		{
			animation_cache_request_resource(resource, true);
		}
	}
}

// Requests an urgent read for a local clip if its data is streamed. The clip index must be valid.
// @retail 0x1dd840
void animation_graph_request_clip_resource(s_graph_tag *graph, long animation_index)
{
	graph_animation_request(graph, animation_index);
}

// Requests urgent reads for the streamed resources of a clip and its variants. Variants are clips in
// a linked list, and animation_graph_choose_variant picks one of them by weight.
// Other comments in this file call this function the variant walk.
// The walk needs an initialized, active cache and a nonempty ID (index other than NONE).
// It visits the selected clip, then every clip after the root (the first variant).
// Selecting a later variant visits it twice and skips the root. A duplicate queues no extra read.
// @retail 0x1dd9d0
void animation_graph_request_variants(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	if (g_animation_cache_initialized && g_animation_cache_active && animation_id.index != NONE)
	{
		s_graph_tag *clip_graph = graph;
		s_animation *animation;

		if (animation_id.graph_index != NONE)
		{
			clip_graph = animation_graph_lookup_parent(graph, animation_id.graph_index);
		}
		animation = graph_animation_get(clip_graph, animation_id.index);
		if (animation->first_variant_index != NONE)
		{
			animation = graph_animation_get(clip_graph, animation->first_variant_index);
		}
		animation_graph_request_clip_resource(clip_graph, animation_id.index);
		while (animation->next_variant_index != NONE)
		{
			graph_animation_request(clip_graph, animation->next_variant_index);
			animation = graph_animation_get(clip_graph, animation->next_variant_index);
		}
	}
}

// Returns the clip or null for an empty ID. A nonempty ID must name a clip in an available graph.
// With the cache active, it requests streamed data for the selected clip and every variant after the root.
// @retail 0x1daea0
s_animation *animation_graph_resolve_and_request(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	s_animation *animation = NULL;

	if (animation_id.index != NONE)
	{
		if (animation_id.graph_index == NONE)
		{
			animation = graph_animation_get(graph, animation_id.index);
		}
		else
		{
			animation = graph_animation_get(graph_inherited_get(graph, animation_id.graph_index), animation_id.index);
		}
		if (animation)
		{
			animation_graph_request_variants(graph, animation_id);
		}
	}
	return animation;
}

// Returns the inheritance entry that maps the clip's nodes, or null for an empty ID,
// a local clip or an out-of-range inheritance index. The node map and its flags must
// both be present with positive counts. A missing tag gives null only with the cache inactive.
// @retail 0x1daff0
s_graph_inheritance *animation_graph_resolve_node_mapping(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	s_graph_inheritance *result = NULL;

	if (animation_id.index != NONE && animation_id.graph_index >= 0 && animation_id.graph_index < graph->inheritance_count)
	{
		s_graph_inheritance *inheritance;

		// With the cache active, the variant walk needs the inherited graph.
		// It dereferences the lookup result, even if null, before the tag test below.
		animation_graph_request_variants(graph, animation_id);
		inheritance = &graph->inheritance[animation_id.graph_index];
		if (inheritance->graph_tag_index != NONE && inheritance->node_map_flag_count > 0 && inheritance->node_map_count > 0 &&
			inheritance->node_map_flags && inheritance->node_map)
		{
			result = inheritance;
		}
		else if (inheritance->graph_tag_index != NONE)
		{
			// With a tag but no usable map, the discarded lookup repeats the walk if the cache is active.
			animation_graph_resolve_and_request(graph, animation_id);
		}
	}
	return result;
}

// Returns the frame of the first event of the given type, or NONE.
// @retail 0x1dadb0
short animation_find_event_frame(s_animation const *animation, long type)
{
	for (long i = 0; i < animation->event_count; i++)
	{
		s_animation_event const *event = &animation->events[i];

		if (event->type == type)
			return event->frame;
	}
	return NONE;
}

// Returns the frame of the first event in the list that has the given type and lies after the given frame, or
// NONE. Pass NONE to start before frame zero.
// @retail 0x1dade0
short animation_find_next_event_frame(s_animation const *animation, long type, long frame)
{
	long i;

	for (i = 0; i < animation->event_count; i++)
	{
		s_animation_event const *event = &animation->events[i];

		if (event->type == type && event->frame > frame)
		{
			return event->frame;
		}
	}
	return NONE;
}

// Returns the frame of the first primary event, or NONE. In melee this times the attempt to strike.
// @retail 0x1dae20
short animation_primary_event_frame(s_animation const *animation)
{
	return animation_event_frame_get(animation, _animation_event_primary);
}

// Returns the frame of the first secondary event, at which another melee attack may start, or NONE.
// @retail 0x1dae50
short animation_secondary_event_frame(s_animation const *animation)
{
	return animation_event_frame_get(animation, _animation_event_secondary);
}

// Returns the first sound event's index in the graph's sound list, or NONE if there is no event
// or its index is NONE. It does not check whether the sound tag is present.
// @retail 0x1dae80
long animation_first_sound_index(s_animation const *animation)
{
	long result = NONE;

	if (animation->sound_event_count > 0)
	{
		result = animation->sound_events[0].sound;
	}
	return result;
}

// Returns the clip's aiming grid (blend screen), or null for an empty ID or a clip without one.
// The result points past the name in s_blend_screen to the first yaw setting of an s_aiming_screen.
// @retail 0x1daf30
real *animation_graph_get_aiming_screen(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	real *result = NULL;

	if (animation_id.index != NONE)
	{
		s_animation *animation;

		animation_graph_request_variants(graph, animation_id);
		if (animation_id.graph_index != NONE)
		{
			graph = graph_inherited_get(graph, animation_id.graph_index);
		}
		animation = graph_animation_get(graph, animation_id.index);
		if (animation->blend_screen != NONE)
		{
			result = &graph->blend_screens[animation->blend_screen].grid.right_yaw_per_frame;
		}
	}
	return result;
}

// Returns a pointer to the s_graph_weapon_type entry matching all three names exactly, or null.
// @retail 0x1db120
void *animation_graph_find_weapon_type(s_graph_tag *graph, long mode, long weapon_class, long weapon_type)
{
	return graph_weapon_type_get(graph, mode, weapon_class, weapon_type);
}

// Returns the index of the first skeleton node with all the requested flags, or NONE.
// First-person weapons use this to find their attachment nodes.
// @retail 0x1dd490
long animation_graph_find_flagged_node(s_graph_tag *graph, long flags)
{
	long i;

	for (i = 0; i < graph->node_count; i++)
	{
		if ((graph->nodes[i].flags & flags) == flags)
		{
			return i;
		}
	}
	return NONE;
}

// Maps each render model node to a graph node of the same name and returns true if every node has a match.
// Writes the model's node count and one graph index per node. In the native port, a graph with 64 nodes
// lets a missing node use its parent's index if the parent comes first in the model.
// Nodes still unmatched get NONE and make the result false.
// @retail 0x1dd4c0
bool animation_graph_map_model_nodes(long render_model_tag_index, s_graph_tag *graph, long *node_count, long *node_map)
{
	s_render_model_tag_view *render_model =
		(s_render_model_tag_view *)g_tag_instances[render_model_tag_index & k_tag_index_mask].bytes;
	bool result = true;
	long model_node_index;

	*node_count = render_model->node_count;
	for (model_node_index = 0; model_node_index < render_model->node_count; model_node_index++)
	{
		s_render_model_node *node = &render_model->nodes[model_node_index];
		long node_index = NONE;
		long graph_node_index;

		for (graph_node_index = 0; graph_node_index < graph->node_count; graph_node_index++)
		{
			if (node->name == graph->nodes[graph_node_index].name)
			{
				node_index = graph_node_index;
				break;
			}
		}
		PORT_SET_IF(node_index == NONE, node_index,
			first_person_animated_parent(render_model, graph, node_map, model_node_index));
		node_map[model_node_index] = node_index;
		if (node_index == NONE)
		{
			result = false;
		}
	}
	return result;
}

// Writes the ID of the first variant in the list to output and returns output.
// An animation that starts the list or has no variants gives its own ID. An empty ID stays empty.
// @retail 0x1dd5d0
c_animation_in_graph *animation_graph_get_variant_root(s_graph_tag *graph, c_animation_in_graph animation_id,
	c_animation_in_graph *output)
{
	c_animation_in_graph result = animation_id;

	if (animation_id.index != NONE)
	{
		s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);

		if (animation->first_variant_index != NONE || animation->next_variant_index != NONE)
		{
			// The original resolves the same ID again for its first variant, even at the root.
			short first_variant_index = animation_graph_resolve_and_request(graph, animation_id)->first_variant_index;

			if (first_variant_index != NONE)
			{
				result.index = first_variant_index;
			}
		}
	}
	*output = result;
	return output;
}

// Writes the chosen variant ID to result and returns result. Empty IDs and clips without
// variants pass through without a draw. With the cache active, a nonempty result repeats the variant walk.
// The first variant wins if its weight is at least 1. Otherwise the first weight at or above
// a single random value from 0 to 1 wins, with the last variant as fallback.
// @retail 0x1dd630
c_animation_in_graph *animation_graph_choose_variant(s_graph_tag *graph, c_animation_in_graph *result,
	c_animation_in_graph animation_id, bool use_deterministic_seed)
{
	if (animation_id.index != NONE)
	{
		s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);

		if (animation->first_variant_index != NONE || animation->next_variant_index != NONE)
		{
			s_graph_tag *clip_graph = graph;

			if (animation_id.graph_index != NONE)
			{
				clip_graph = animation_graph_lookup_parent(graph, animation_id.graph_index);
			}
			// Keep the two short indices in one long for the original compiler.
			long root_id_storage;
			animation_id = *animation_graph_get_variant_root(graph, animation_id,
				(c_animation_in_graph *)&root_id_storage);
			animation = graph_animation_get(clip_graph, animation_id.index);
			if (1.0f > animation->weight)
			{
				// Compare all but the last variant against the same draw.
				real threshold = use_deterministic_seed ?
					random_next_real(&g_random_seeds->deterministic_seed, NULL, 0) :
					random_next_real(&g_random_seeds->local_seed, NULL, 0);

				while (animation->next_variant_index != NONE)
				{
					real weight = animation->weight;
					short next_index;

					if (weight >= threshold)
					{
						break;
					}
					next_index = animation->next_variant_index;

					animation_id.index = next_index;
					animation = graph_animation_get(clip_graph, next_index);
				}
			}
		}
		if (animation_id.index != NONE)
		{
			animation_graph_request_variants(graph, animation_id);
		}
	}
	*result = animation_id;
	return result;
}

CHECK_SIZE(s_graph_pair_iterator, 0x14);
CHECK_OFFSET(s_graph_pair_iterator, index, 0x8);
CHECK_OFFSET(s_graph_pair_iterator, step, 0xa);

// Resets the marker pair iterator to just before its first pair. A marker is a named point and
// orientation on a model, such as a weapon grip. The animation state then supplies the mode
// and weapon class. The target marker belongs to the target object or weapon.
// The caller passes the whole iterator through a pointer to its first long.
// @retail 0x1dd7a0
void animation_marker_pair_iterator_reset(long *iterator)
{
	((s_graph_pair_iterator *)iterator)->marker_name = NONE;
	((s_graph_pair_iterator *)iterator)->target_marker_name = NONE;
	((s_graph_pair_iterator *)iterator)->index = NONE;
	((s_graph_pair_iterator *)iterator)->step = _marker_pair_exact;
	((s_graph_pair_iterator *)iterator)->mode = NONE;
	((s_graph_pair_iterator *)iterator)->weapon_class = NONE;
}

// Returns a valid clip's bytes from the graph tag or the cache. The cache starts an immediate
// read if the block is missing and waits for any unfinished read. Even a short read returns the block.
// @retail 0x1dd7c0
byte *animation_graph_get_clip_bytes(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	s_animation *animation;

	if (animation_id.graph_index != NONE)
	{
		graph = graph_inherited_get(graph, animation_id.graph_index);
	}
	animation = graph_animation_get(graph, animation_id.index);
	if (animation->internal_flags & k_animation_is_in_resource_flag)
	{
		s_cache_resource *resource = &graph->resources[animation->resource_index];

		// The offset counts bytes from the start of the cache block.
		return (byte *)animation_cache_get_resource(resource, animation->name) + animation->resource_offset;
	}
	return animation->data;
}

// Writes the graph that owns the clip to clip_graph and its entry to animation.
// An animation index of NONE gives a null entry. Any other index requires the owning graph to be present.
// @retail 0x1dd880
void animation_graph_resolve_clip(s_graph_tag *graph, c_animation_in_graph animation_id,
	s_graph_tag **clip_graph, s_animation **animation)
{
	*clip_graph = NULL;
	*animation = NULL;
	if (animation_id.graph_index == NONE)
	{
		*clip_graph = graph;
	}
	else
	{
		*clip_graph = graph_inherited_get(graph, animation_id.graph_index);
	}
	*animation = graph_animation_get(*clip_graph, animation_id.index);
}

// Requests advance reads at predicted priority for this graph's streamed resources only.
// The cache tries queued urgent reads first. A second pass includes both predicted reads
// and urgent reads still waiting for space. Duplicate requests keep their original priority.
// @retail 0x1ddab0
void animation_graph_request_local_resources(s_graph_tag *graph)
{
	long i;

	for (i = 0; i < graph->resource_count; i++)
	{
		s_cache_resource *resource = &graph->resources[i];

		if (resource->streamed)
		{
			animation_cache_request_resource(resource, false);
		}
	}
}

// Requests streamed resources here and in every listed graph. All must be present.
// @retail 0x1ddaf0
void animation_graph_request_all_resources(s_graph_tag *graph)
{
	long i;

	animation_graph_request_local_resources(graph);
	for (i = 0; i < graph->inheritance_count; i++)
	{
		animation_graph_request_local_resources(graph_inherited_get(graph, i));
	}
}

// Sets up the decoder input for a clip whose bytes are available.
PRIVATE __forceinline void animation_data_fields_set(s_animation_data *output, byte *bytes,
	s_animation_data_sizes *sizes, long node_count, long frame_info_type, long frame_count)
{
	output->data = bytes;
	output->sizes = sizes;
	output->node_count = (byte)node_count;
	output->frame_info_type = (char)frame_info_type;
	output->frame_count = (short)frame_count;
}

// Fills in the animation data, sizes, node and frame counts and movement format for the codecs.
// Waits for the clip bytes if needed. Without an animation the codec input stays as it is.
// @retail 0x1ddb40
void animation_graph_get_codec_input(s_animation_data *codec_input, s_graph_tag *graph, c_animation_in_graph animation_id)
{
	if (animation_id.index != NONE)
	{
		s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);

		byte *bytes = animation_graph_get_clip_bytes(graph, animation_id);

		animation_data_fields_set(codec_input, bytes, &animation->sizes, animation->node_count,
			animation->frame_info_type, animation->frame_count);
	}
}

/* Request either or both lists of streamed resources for an exact weapon type.
   urgent_resources uses urgent priority and resources uses predicted priority.
   This helper is separate to match the original's code, which repeats it inside the lookups
   through graph_resources_request. */
PRIVATE __forceinline void graph_type_resources_request(s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool predicted)
{
	if (urgent || predicted)
	{
		// The exact lookup returns the matching entry through void *.
		s_graph_weapon_type *weapon_type_entry =
			(s_graph_weapon_type *)graph_weapon_type_get(graph, mode, weapon_class, weapon_type);

		if (weapon_type_entry)
		{
			long i;

			if (urgent)
			{
				for (i = 0; i < weapon_type_entry->urgent_resource_count; i++)
				{
					s_cache_resource *resource = &graph->resources[weapon_type_entry->urgent_resources[i]];

					if (resource->streamed)
					{
						animation_cache_request_resource(resource, true);
					}
				}
			}
			if (predicted)
			{
				for (i = 0; i < weapon_type_entry->resource_count; i++)
				{
					s_cache_resource *resource = &graph->resources[weapon_type_entry->resources[i]];

					if (resource->streamed)
					{
						animation_cache_request_resource(resource, false);
					}
				}
			}
		}
	}
}

// Requests the urgent or predicted resources, or both, for an exact match of mode, weapon class and weapon type.
// @retail 0x1ddb90
void animation_graph_request_weapon_type(s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool predicted)
{
	graph_type_resources_request(graph, mode, weapon_class, weapon_type, urgent, predicted);
}

// Requests the exact weapon type plus four fallbacks in this graph. The name "any" (_string_id_any)
// replaces the type, the class, both, or all three names. Lookups can try more combinations.
// @retail 0x1ddc70
void animation_graph_request_weapon_fallbacks(s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool predicted)
{
	if (urgent || predicted)
	{
		animation_graph_request_weapon_type(graph, mode, weapon_class, weapon_type, urgent, predicted);
		animation_graph_request_weapon_type(graph, mode, weapon_class, _string_id_any, urgent, predicted);
		animation_graph_request_weapon_type(graph, mode, _string_id_any, weapon_type, urgent, predicted);
		animation_graph_request_weapon_type(graph, mode, _string_id_any, _string_id_any, urgent, predicted);
		animation_graph_request_weapon_type(graph, _string_id_any, _string_id_any, _string_id_any, urgent, predicted);
	}
}

// Requests weapon resources and fallbacks here and in each listed graph.
// Either priority requires all listed graphs to be present.
// @retail 0x1ddd00
void animation_graph_request_weapon_resources(s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool predicted)
{
	if (urgent || predicted)
	{
		long i;

		animation_graph_request_weapon_fallbacks(graph, mode, weapon_class, weapon_type, urgent, predicted);
		for (i = 0; i < graph->inheritance_count; i++)
		{
			animation_graph_request_weapon_fallbacks(graph_inherited_get(graph, i), mode, weapon_class,
				weapon_type, urgent, predicted);
		}
	}
}

/* Requests resources for the named weapon type and its four fallbacks in this graph.
   The lookups repeat animation_graph_request_weapon_fallbacks here to match the original's code. */
PRIVATE __forceinline void graph_weapon_fallbacks_resources_request(s_graph_tag *graph, long mode,
	long weapon_class, long weapon_type, bool urgent, bool predicted)
{
	if (urgent || predicted)
	{
		graph_type_resources_request(graph, mode, weapon_class, weapon_type, urgent, predicted);
		graph_type_resources_request(graph, mode, weapon_class, _string_id_any, urgent, predicted);
		graph_type_resources_request(graph, mode, _string_id_any, weapon_type, urgent, predicted);
		graph_type_resources_request(graph, mode, _string_id_any, _string_id_any, urgent, predicted);
		graph_type_resources_request(graph, _string_id_any, _string_id_any, _string_id_any, urgent, predicted);
	}
}

/* Requests weapon resources and fallbacks here and in each graph on the inheritance list.
   All listed graphs must be present when either priority is requested. The lookups repeat
   animation_graph_request_weapon_resources here to match the original's code. */
PRIVATE __forceinline void graph_resources_request(s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool predicted)
{
	if (urgent || predicted)
	{
		long i;

		graph_weapon_fallbacks_resources_request(graph, mode, weapon_class, weapon_type, urgent, predicted);
		for (i = 0; i < graph->inheritance_count; i++)
		{
			graph_weapon_fallbacks_resources_request(graph_inherited_get(graph, i), mode, weapon_class,
				weapon_type, urgent, predicted);
		}
	}
}

// Estimates how far a clip carries the body, up to its first primary event (in melee, the strike)
// and up to its end. Each distance is a sum of one movement value per frame.
// The clip must be valid. Both sums are zero without movement data. Either output may be null.
// The original advances one real per frame even for records of 2, 3 or 4 reals, so the sums
// can mix axes and turns. The event sum stays zero without a primary event.
// @retail 0x1dacb0
void animation_measure_travel_distances(s_graph_tag *graph, c_animation_in_graph animation_id,
	real *event_distance, real *distance)
{
	real total = 0.0f;
	real total_at_event = 0.0f;
	s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);
	s_animation_data clip;
	s_animation_data_sizes *sizes;

	animation_graph_get_codec_input(&clip, graph, animation_id);
	sizes = clip.sizes;
	if (sizes->movement_data_size != 0)
	{
		// Movement follows both sets of node flags and both blocks of pose data.
		real *movement = (real *)(clip.data + sizes->static_node_flags_size + sizes->animated_node_flags_size +
			sizes->static_data_size + sizes->animated_data_size);
		short event_frame = animation_event_frame_get(animation, _animation_event_primary);
		short frame;

		for (frame = 0; frame < animation->frame_count; frame++)
		{
			switch (animation->frame_info_type)
			{
			case _animation_movement_xy:
				total += *movement++;
				break;
			case _animation_movement_xy_turn:
				total += *movement++;
				break;
			case _animation_movement_xyz_turn:
				total += *movement++;
				break;
			}
			if (frame == event_frame)
			{
				total_at_event = total;
			}
		}
	}
	if (distance)
	{
		*distance = total;
	}
	if (event_distance)
	{
		*event_distance = total_at_event;
	}
}

// Returns the first exact transition match, or an ID with index NONE.
// All four keys must match even when NONE. Event kind 0 needs no frame event.
// Kinds 1 through 4 select frame event types 5 through 8.
// @retail 0x1db070
c_animation_in_graph s_graph_weapon_type::find_transition(long source_set, char source_key_0, char source_key_1,
	long destination_mode, long destination_set, char destination_key_0, char destination_key_1, char event_kind)
{
	c_animation_in_graph animation_id;
	long group_index;

	for (group_index = 0; group_index < transition_group_count; group_index++)
	{
		s_graph_transition_group *group = &transition_groups[group_index];

		if (group->name == source_set && group->source_key_0 == source_key_0 && group->source_key_1 == source_key_1)
		{
			long transition_index;

			for (transition_index = 0; transition_index < group->transition_count; transition_index++)
			{
				s_graph_transition *transition = &group->transitions[transition_index];

				if (transition->destination_mode == destination_mode && transition->destination_set == destination_set &&
					transition->destination_key_0 == destination_key_0 && transition->destination_key_1 == destination_key_1 &&
					transition->event_kind == event_kind)
				{
					return transition->animation_id;
				}
			}
		}
	}
	return animation_id;
}

// Copies the next suspension entry's clip ID, marker, damage region and travel settings
// into the iterator and returns true. Returns false after the last entry.
// With the cache active, a nonempty ID also requests the streamed data of the clip and its variants,
// except a first variant that is not the clip itself (see animation_graph_request_variants).
// @retail 0x1dceb0
bool animation_graph_next_suspension(s_graph_suspension_iterator *iterator, s_graph_tag *graph)
{
	short index = iterator->last_index + 1;

	if (index < graph->suspension_animation_count)
	{
		s_graph_suspension_animation *suspension;

		iterator->last_index = index;
		suspension = &graph->suspension_animations[index];
		iterator->animation_id = suspension->animation_id;
		iterator->compression_depth = suspension->compression_depth;
		iterator->extension_depth = suspension->extension_depth;
		iterator->marker_name = suspension->marker_name;
		iterator->ray_offset = suspension->ray_offset;
		iterator->index = index;
		iterator->damage_region_name = suspension->damage_region_name;
		iterator->damaged_compression_depth = suspension->damaged_compression_depth;
		iterator->damaged_extension_depth = suspension->damaged_extension_depth;
		iterator->damaged_ray_offset = suspension->damaged_ray_offset;
		if (iterator->animation_id.index != NONE)
		{
			animation_graph_request_variants(graph, iterator->animation_id);
		}
		return true;
	}
	return false;
}

/* Returns the first clip ID with this name, or an ID with index NONE on failure.
   Searches this graph, then inherited graphs in order, stopping at the first match or null graph.
   With the cache active, a match also requests the streamed data of the clip and its variants,
   except a first variant that is not the clip itself (see animation_graph_request_variants).
   The null check on this matches the original's code. */
// @retail 0x1dd0b0
c_animation_in_graph s_graph_tag::animation_by_name(long name)
{
	c_animation_in_graph animation_id;
	s_graph_tag *current = this;
	long graph_index = NONE;

	if (this)
	{
		do
		{
			long index;

			if (animation_id.index != NONE)
			{
				break;
			}

			// The lookup is written out to match the original's code. The index never reaches NONE.
			for (index = 0; index < current->animation_count; index++)
			{
				s_animation *animation = NULL;

				if (index != NONE)
				{
					animation = &current->animations[index];
				}
				if (animation->name == name)
				{
					animation_id.graph_index = (short)graph_index;
					animation_id.index = (short)index;
					break;
				}
			}

			// Only the original graph's inheritance list supplies further candidates.
			if (animation_id.index == NONE)
			{
				graph_index++;
				if (graph_index >= inheritance_count)
				{
					break;
				}
				current = graph_inherited_get(this, graph_index);
			}
		}
		while (current);
		if (animation_id.index != NONE)
		{
			animation_graph_request_variants(this, animation_id);
		}
	}
	return animation_id;
}

// Builds the skeleton's node matrices from orientations relative to each node's parent.
// The root's orientation is relative to the supplied matrix.
// @retail 0x1dd1c0
void animation_graph_build_node_matrices(s_graph_tag *graph, transform4x3f *matrices,
	rigid_transform_scaled const *orientations, transform4x3f const *root)
{
	long node_indices[k_animation_node_limit];
	transform4x3f local_matrix;
	long queued_count;
	long next_node = 0;

	if (graph->node_count > 0)
	{
		queued_count = 1;
		node_indices[0] = k_animation_root_node;
		do
		{
			long node_index = node_indices[next_node++];
			s_graph_node *node = &graph->nodes[node_index];
			transform4x3f const *parent;

			if (node_index == k_animation_root_node)
			{
				parent = root;
			}
			else
			{
				parent = &matrices[node->parent_index];
			}
			matrix4x3_from_rigid_transform(&local_matrix, &orientations[node_index]);
			matrix4x3_concatenate(parent, &local_matrix, &matrices[node_index]);
			if (node->next_sibling_index != NONE)
			{
				node_indices[queued_count++] = node->next_sibling_index;
			}
			if (node->first_child_index != NONE)
			{
				node_indices[queued_count++] = node->first_child_index;
			}
		}
		while (next_node != queued_count);
	}
}

real_quaternion_transform const g_real_math_identity_orientation =
{
	{ { 0.0f, 0.0f, 0.0f, 1.0f } },
	{ { 0.0f, 0.0f, 0.0f } },
	1.0f
};
// The shared pointer has a non-const type, but callers only copy the identity.
real_quaternion_transform *g_real_math_identity_transform = (real_quaternion_transform *)&g_real_math_identity_orientation;

/* Converts four signed words to reals and normalizes the rotation with an approximate reciprocal
   square root. The load packs four words together. The two unpack instructions put each word
   in the upper half of a 32-bit lane so the arithmetic shift by 16 extends its sign.
   After squaring, 0x4e pairs i with k and j with w. The 0x11 shuffle swaps the sums for the final addition. */
PRIVATE __forceinline void first_frame_rotation_unpack(s_animation_first_frame const *first_frame,
	real_quaternion_transform *transform)
{
	__asm
	{
		mov ecx, first_frame
		mov eax, transform
		movq mm3, [ecx]
		punpcklwd mm1, mm3
		punpckhwd mm2, mm3
		psrad mm1, 0x10
		psrad mm2, 0x10
		cvtpi2ps xmm1, mm1
		cvtpi2ps xmm2, mm2
		emms
		movlhps xmm1, xmm2
		movaps xmm0, xmm1
		mulps xmm0, xmm1
		movaps xmm3, xmm0
		shufps xmm3, xmm3, 0x4e
		addps xmm0, xmm3
		movaps xmm4, xmm0
		shufps xmm4, xmm4, 0x11
		addps xmm0, xmm4
		ESTIMATE_INVERSE_ROOTS_XMM0
		mulps xmm1, xmm0
		movaps [eax], xmm1
	}
}

// Writes the root node's first-frame transform and returns true if the graph stores it
// separately from the clip data. Otherwise it writes the identity and returns false.
// The clip must be valid and the output needs 16-byte alignment.
// @retail 0x1dd8f0
bool animation_graph_get_initial_transform(s_graph_tag *graph, c_animation_in_graph animation_id,
	real_quaternion_transform *transform)
{
	bool result = false;
	s_graph_tag *clip_graph;
	s_animation *animation;

	animation_graph_resolve_clip(graph, animation_id, &clip_graph, &animation);
	if (animation->first_frame_index != NONE)
	{
		s_animation_first_frame *first_frame = &clip_graph->first_frames[animation->first_frame_index];

		first_frame_rotation_unpack(first_frame, transform);
		transform->position = first_frame->position;
		transform->scale = first_frame->scale;
		animation_graph_request_variants(graph, animation_id);
		result = true;
	}
	else
	{
		*transform = *g_real_math_identity_transform;
	}
	return result;
}

// Returns true if the iterator finds another marker pair for its mode or "any".
// A missing mode starts the fallback at zero. An exhausted list carries the next index
// into the fallback, skipping earlier pairs. Only success updates the saved pair index and names.
// Each count and the following pointer form an s_sorted_array for the binary searches below.
// @retail 0x1dcf20
bool animation_graph_next_mode_pair(s_graph_tag *graph, s_graph_pair_iterator *iterator)
{
	bool is_found = false;
	long index = iterator->index + 1;

	for (;;)
	{
		s_graph_mode_entry *entry = NULL;

		while (iterator->step < k_mode_pair_step_count && !entry)
		{
			short search_step = iterator->step;
			switch (search_step)
			{
			case _marker_pair_exact:
				entry = (s_graph_mode_entry *)sorted_array_find_by_key(
					(s_sorted_array *)&graph->mode_count, iterator->mode, sizeof(s_graph_mode_entry));
				break;
			case _mode_pair_any_mode:
				entry = (s_graph_mode_entry *)sorted_array_find_by_key(
					(s_sorted_array *)&graph->mode_count, _string_id_any, sizeof(s_graph_mode_entry));
				break;
			}
			if (!entry)
			{
				iterator->step = search_step + 1;
				index = 0;
			}
		}
		if (!entry)
		{
			break;
		}
		if (index >= entry->pair_count)
		{
			iterator->step++;
			continue;
		}
		{
			s_graph_pair *pair = &entry->pairs[index];

			iterator->marker_name = pair->marker_name;
			iterator->target_marker_name = pair->target_marker_name;
			iterator->index = (short)index;
			is_found = true;
			break;
		}
	}
	return is_found;
}

// Returns true if the iterator finds another marker pair for its mode and weapon class.
// The search tries "any" for the class, then the mode, then both. A missing entry restarts the
// search at zero. An exhausted list carries the next index into the fallback, skipping earlier pairs.
// As in the mode search, only success updates the saved pair index and names.
// The step can advance even on failure.
// @retail 0x1dcfa0
bool animation_graph_next_weapon_pair(s_graph_tag *graph, s_graph_pair_iterator *iterator)
{
	long index = iterator->index + 1;

	for (;;)
	{
		s_graph_mode_entry *entry = NULL;

		// Find the list for this mode and weapon class, skipping absent combinations.
		while (iterator->step < k_weapon_pair_step_count && !entry)
		{
			// The lookup is repeated in each case to match the original's code. The class search uses that mode's
			// children.
			short search_step = iterator->step;
			s_graph_mode_entry *mode_entry;
			switch (search_step)
			{
			case _marker_pair_exact:
			{
				s_graph_mode_entry *class_entry = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
					(s_sorted_array *)&graph->mode_count, iterator->mode, sizeof(s_graph_mode_entry));
				if (mode_entry)
				{
					class_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
						(s_sorted_array *)&mode_entry->child_count, iterator->weapon_class, sizeof(s_graph_mode_entry));
				}
				entry = class_entry;
				break;
			}
			case _weapon_pair_any_class:
			{
				s_graph_mode_entry *class_entry = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
					(s_sorted_array *)&graph->mode_count, iterator->mode, sizeof(s_graph_mode_entry));
				if (mode_entry)
				{
					class_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
						(s_sorted_array *)&mode_entry->child_count, _string_id_any, sizeof(s_graph_mode_entry));
				}
				entry = class_entry;
				break;
			}
			case _weapon_pair_any_mode:
			{
				s_graph_mode_entry *class_entry = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
					(s_sorted_array *)&graph->mode_count, _string_id_any, sizeof(s_graph_mode_entry));
				if (mode_entry)
				{
					class_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
						(s_sorted_array *)&mode_entry->child_count, iterator->weapon_class, sizeof(s_graph_mode_entry));
				}
				entry = class_entry;
				break;
			}
			case _weapon_pair_any_mode_and_class:
			{
				s_graph_mode_entry *class_entry = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
					(s_sorted_array *)&graph->mode_count, _string_id_any, sizeof(s_graph_mode_entry));
				if (mode_entry)
				{
					class_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
						(s_sorted_array *)&mode_entry->child_count, _string_id_any, sizeof(s_graph_mode_entry));
				}
				entry = class_entry;
				break;
			}
			}
			// A missing list restarts the search at the first pair.
			if (!entry)
			{
				iterator->step = search_step + 1;
				index = 0;
			}
		}

		// Return one pair, or continue at the same index in the next list.
		if (entry)
		{
			if (index < entry->pair_count)
			{
				s_graph_pair *pair = &entry->pairs[index];

				iterator->marker_name = pair->marker_name;
				iterator->target_marker_name = pair->target_marker_name;
				iterator->index = (short)index;
				return true;
			}
			// Past the last pair, keep this index in the next list.
			iterator->step++;
		}
		else
		{
			break;
		}
	}
	return false;
}

// Computes the mirrored node's left axis as the cross product of up and forward.
// Each product puts the up component first to match the original's code.
// The shared cross3f reverses the second pair of factors.
static inline void animation_mirror_cross_product(vector3f const *up, vector3f const *forward, vector3f *result)
{
	result->i = up->j * forward->k - up->k * forward->j;
	result->j = up->k * forward->i - up->i * forward->k;
	result->k = up->i * forward->j - up->j * forward->i;
}

// Builds the skeleton's node matrices for a second first-person weapon and attaches one mirrored
// node to a new parent. Mirrors its position, forward and up across the new parent's XZ plane,
// rebuilds the left axis and sets the local scale to 1. The new parent must precede the mirrored
// node in the queue so its matrix is ready.
// @retail 0x1dd290
void animation_graph_build_mirrored_pose(s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root, short mirrored_node_index, short mirror_parent_index)
{
	long node_indices[k_animation_node_limit];
	transform4x3f local_matrix;
	long queued_count;
	long next_node = 0;

	if (graph->node_count > 0)
	{
		queued_count = 1;
		node_indices[0] = k_animation_root_node;
		do
		{
			long node_index = node_indices[next_node++];
			s_graph_node *node = &graph->nodes[node_index];
			transform4x3f const *parent;

			if (node_index == k_animation_root_node)
			{
				parent = root;
			}
			else
			{
				parent = &matrices[node->parent_index];
			}
			matrix4x3_from_rigid_transform(&local_matrix, &orientations[node_index]);

			// Reparent and mirror just the mirrored node. Its children inherit the new pose.
			if (mirrored_node_index == node_index)
			{
				parent = &matrices[mirror_parent_index];
				vector3f forward = local_matrix.forward;
				vector3f up = local_matrix.up;
				point3f position = local_matrix.position;

				position.y = 0.0f - position.y;
				forward.j = 0.0f - forward.j;
				local_matrix.scale = 1.0f;
				up.j = 0.0f - up.j;
				// Keep the pointer to the reflected axis for the original compiler.
				vector3f const *mirrored_forward = &forward;
				local_matrix.forward = forward;
				animation_mirror_cross_product(&up, mirrored_forward, &local_matrix.left);
				local_matrix.up = up;
				local_matrix.position = position;
			}
			matrix4x3_concatenate(parent, &local_matrix, &matrices[node_index]);
			if (node->next_sibling_index != NONE)
			{
				node_indices[queued_count++] = node->next_sibling_index;
			}
			if (node->first_child_index != NONE)
			{
				node_indices[queued_count++] = node->first_child_index;
			}
		}
		while (next_node != queued_count);
	}
}

/* Returns the clip ID at two indices in a named set, or an ID with index NONE if the set is absent.
   Both indices must be in range. For a hit reaction they select the side hit and the reaction on that side. */
static inline c_animation_in_graph animation_weapon_set_find_clip(s_graph_weapon_type *weapon_type_entry, long set,
	long item_index, long animation_index)
{
	c_animation_in_graph animation_id;
	s_graph_set_entry *set_entry = (s_graph_set_entry *)sorted_array_find_by_key(
		(s_sorted_array *)&weapon_type_entry->set_count, set, sizeof(s_graph_set_entry));

	if (set_entry)
	{
		animation_id = set_entry->items[item_index].animation_ids[animation_index];
	}
	return animation_id;
}

// Returns a clip ID by item and animation index in a named set, or an ID with index NONE.
// Both indices must be in range. The search tries "any" fallbacks for mode, weapon class and type.
// A weapon class of NONE leaves the optional outputs untouched. Otherwise each receives the last
// name tried at its level, or NONE if never reached. On failure the names can come from different attempts.
// @retail 0x1dc790
c_animation_in_graph s_graph_tag::animation_find(long mode, long weapon_class, long weapon_type, long set, long item_index,
	long animation_index, long *found_mode, long *found_weapon_class, long *found_weapon_type)
{
	c_animation_in_graph result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;

		// Keep the last names between calls because the iterator reuses matching modes and classes.
		iterator.graph = this;
		iterator.step = _weapon_lookup_exact;
		iterator.mode_entry = NULL;
		iterator.class_entry = NULL;
		iterator.mode = mode;
		iterator.weapon_class = weapon_class;
		iterator.weapon_type = weapon_type;
		weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
			&iterator_weapon_type);
		bool found = false;

		// A missing set or an empty clip ID sends the search to the next weapon entry.
		while (!found && weapon_type_entry)
		{
			result = animation_weapon_set_find_clip(weapon_type_entry, set, item_index, animation_index);
			if (result.index != NONE)
			{
				found = true;
			}
			else
			{
				weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
					&iterator_weapon_type);
			}
		}

		// Return the last names tried even if no clip matched.
		if (found_mode)
		{
			*found_mode = iterator_mode;
		}
		if (found_weapon_class)
		{
			*found_weapon_class = iterator_weapon_class;
		}
		if (found_weapon_type)
		{
			*found_weapon_type = iterator_weapon_type;
		}
		if (result.index != NONE)
		{
			animation_graph_request_variants(this, result);
		}
	}
	return result;
}

// Returns the base clip ID for the named set, or an ID with index NONE. The search tries
// "any" fallbacks and fills the optional outputs as in animation_find. A match starts the variant
// walk if the cache is active. It also requests urgent weapon resources for the requested and
// matched names, each with four fallbacks here and in every graph in the inheritance list.
// @retail 0x1db170
c_animation_in_graph s_graph_tag::animation_get(long mode, long weapon_class, long weapon_type, long set, long *found_mode,
	long *found_weapon_class, long *found_weapon_type)
{
	c_animation_in_graph result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;

		iterator.graph = this;
		iterator.step = _weapon_lookup_exact;
		iterator.mode_entry = NULL;
		iterator.class_entry = NULL;
		iterator.mode = mode;
		iterator.weapon_class = weapon_class;
		iterator.weapon_type = weapon_type;
		weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
			&iterator_weapon_type);
		bool found = false;

		// Each weapon type has its own sorted list of base clips.
		while (!found && weapon_type_entry)
		{
			c_animation_in_graph animation_id;
			s_graph_named_animation *named = (s_graph_named_animation *)sorted_array_find_by_key(
				(s_sorted_array *)&weapon_type_entry->named_animation_count, set, sizeof(s_graph_named_animation));

			if (named)
			{
				animation_id = named->animation_id;
			}
			result = animation_id;
			if (result.index != NONE)
			{
				found = true;
			}
			else
			{
				weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
					&iterator_weapon_type);
			}
		}

		// Return the last names tried even if no clip matched.
		if (found_mode)
		{
			*found_mode = iterator_mode;
		}
		if (found_weapon_class)
		{
			*found_weapon_class = iterator_weapon_class;
		}
		if (found_weapon_type)
		{
			*found_weapon_type = iterator_weapon_type;
		}

		// The variant walk uses one clip ID. The weapon requests use both sets of names.
		if (result.index != NONE)
		{
			animation_graph_request_variants(this, result);
			graph_resources_request(this, mode, weapon_class, weapon_type, true, false);
			graph_resources_request(this, iterator_mode, iterator_weapon_class, iterator_weapon_type, true, false);
		}
	}
	return result;
}

// Returns the overlay ID for the named set, or an ID with index NONE on failure.
// An overlay plays on top of a base animation. The "any" fallbacks, resource requests
// and optional outputs work as in animation_get.
// @retail 0x1dbc80
c_animation_in_graph s_graph_tag::overlay_get(long mode, long weapon_class, long weapon_type, long set, long *found_mode,
	long *found_weapon_class, long *found_weapon_type)
{
	c_animation_in_graph result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;

		iterator.graph = this;
		iterator.step = _weapon_lookup_exact;
		iterator.mode_entry = NULL;
		iterator.class_entry = NULL;
		iterator.mode = mode;
		iterator.weapon_class = weapon_class;
		iterator.weapon_type = weapon_type;
		weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
			&iterator_weapon_type);
		bool found = false;

		// Each weapon type lists overlays separately from its base clips.
		while (!found && weapon_type_entry)
		{
			c_animation_in_graph animation_id;
			s_graph_named_animation *named = (s_graph_named_animation *)sorted_array_find_by_key(
				(s_sorted_array *)&weapon_type_entry->overlay_count, set, sizeof(s_graph_named_animation));

			if (named)
			{
				animation_id = named->animation_id;
			}
			result = animation_id;
			if (result.index != NONE)
			{
				found = true;
			}
			else
			{
				weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
					&iterator_weapon_type);
			}
		}

		// Return the last names tried even if no clip matched.
		if (found_mode)
		{
			*found_mode = iterator_mode;
		}
		if (found_weapon_class)
		{
			*found_weapon_class = iterator_weapon_class;
		}
		if (found_weapon_type)
		{
			*found_weapon_type = iterator_weapon_type;
		}

		// The variant walk uses one overlay ID. The weapon requests use both sets of names.
		if (result.index != NONE)
		{
			animation_graph_request_variants(this, result);
			graph_resources_request(this, mode, weapon_class, weapon_type, true, false);
			graph_resources_request(this, iterator_mode, iterator_weapon_class, iterator_weapon_type, true, false);
		}
	}
	return result;
}

// Returns the first matching transition clip ID, or an ID with index NONE. The source mode
// and weapon allow fallbacks. Both sets, the destination mode, four keys and event kind must match exactly.
// A match starts the variant walk if the cache is active. It also requests urgent resources for the
// destination mode and matching weapon, with four fallbacks here and in every graph in the inheritance list.
// @retail 0x1dc8c0
c_animation_in_graph s_graph_tag::transition_find(long mode, long weapon_class, long weapon_type, long source_set,
	char source_key_0, char source_key_1, long destination_mode, long destination_set, char destination_key_0,
	char destination_key_1, char event_kind)
{
	c_animation_in_graph result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;

		// Written this way to match the original's code. The resource request below uses the destination mode.
		long const *mode_reference = &mode;

		iterator.graph = this;
		iterator.step = _weapon_lookup_exact;
		iterator.mode_entry = NULL;
		iterator.class_entry = NULL;
		iterator.mode = *mode_reference;
		iterator.weapon_class = weapon_class;
		iterator.weapon_type = weapon_type;
		weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
			&iterator_weapon_type);
		bool found = false;

		while (!found && weapon_type_entry)
		{
			result = weapon_type_entry->find_transition(source_set, source_key_0, source_key_1,
				destination_mode, destination_set, destination_key_0, destination_key_1, event_kind);
			if (result.index != NONE)
			{
				animation_graph_request_variants(this, result);
				graph_resources_request(this, destination_mode, iterator_weapon_class, iterator_weapon_type, true, false);
				found = true;
			}
			else
			{
				weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
					&iterator_weapon_type);
			}
		}
	}
	return result;
}

enum
{
	k_any_weapon_type_flag = 1,
	k_any_weapon_class_flag = 2,
	k_any_animation_mode_flag = 4,
	k_weapon_lookup_step_count = 8
};

// Returns the next matching weapon type in the animation graph, or NULL at the end.
// Tries the requested names first. Each fallback looks for an entry named "any" in place
// of the weapon type, weapon class, mode or a combination of them.
// The caller keeps the output names between calls because the iterator reuses cached
// matches for the mode and weapon class.
// @retail 0x2963f0
s_graph_weapon_type *graph_weapon_type_iterate(s_graph_weapon_type_iterator *iterator, long *found_mode,
	long *found_weapon_class, long *found_weapon_type)
{
	s_graph_weapon_type *result = NULL;

	while (!result)
	{
		if (iterator->step >= k_weapon_lookup_step_count)
		{
			break;
		}

		// A new mode invalidates the cached weapon class.
		if (!iterator->mode_entry)
		{
			if (iterator->step & k_any_animation_mode_flag)
			{
				if (iterator->mode == _string_id_any)
				{
					goto check_mode_entry;
				}
				*found_mode = _string_id_any;
			}
			else
			{
				*found_mode = iterator->mode;
			}
			iterator->mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&iterator->graph->mode_count,
				*found_mode, (long)sizeof(s_graph_mode_entry));
			iterator->class_entry = NULL;
		}

	check_mode_entry:
		// With the mode found, look up the class and then the type. Each level skips its fallback
		// if the requested name was already "any".
		if (iterator->mode_entry)
		{
			if (!iterator->class_entry)
			{
				if (iterator->step & k_any_weapon_class_flag)
				{
					if (iterator->weapon_class == _string_id_any)
					{
						goto check_class_entry;
					}
					*found_weapon_class = _string_id_any;
				}
				else
				{
					*found_weapon_class = iterator->weapon_class;
				}
				iterator->class_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
					(s_sorted_array *)&iterator->mode_entry->child_count, *found_weapon_class, (long)sizeof(s_graph_mode_entry));
			}
		check_class_entry:
			if (iterator->class_entry)
			{
				if (iterator->step & k_any_weapon_type_flag)
				{
					if (iterator->weapon_type == _string_id_any)
					{
						goto advance_past_type;
					}
					*found_weapon_type = _string_id_any;
				}
				else
				{
					*found_weapon_type = iterator->weapon_type;
				}
				result = (s_graph_weapon_type *)sorted_array_find_by_key((s_sorted_array *)&iterator->class_entry->child_count,
					*found_weapon_type, (long)sizeof(s_graph_weapon_type));

			advance_past_type:
				// When the type bit rolls over, the cached class expires. When both low bits
				// roll over, the mode expires too, even on a skipped "any" or the last step.
				iterator->step++;
				if (!(iterator->step & k_any_weapon_type_flag))
				{
					iterator->class_entry = NULL;
					if (!(iterator->step & k_any_weapon_class_flag))
					{
						iterator->mode_entry = NULL;
					}
				}
			}
			else
			{
				// Skip the exact and wildcard types for a missing class.
				iterator->step = (iterator->step + (long)k_any_weapon_class_flag) & ~k_any_weapon_type_flag;
				if (!(iterator->step & k_any_weapon_class_flag))
				{
					iterator->mode_entry = NULL;
				}
			}
		}
		else
		{
			// A missing mode rules out every class and type below it.
			iterator->step = (iterator->step + (long)k_any_animation_mode_flag) &
				~(k_any_weapon_type_flag | k_any_weapon_class_flag);
			iterator->class_entry = NULL;
		}
	}
	return result;
}
