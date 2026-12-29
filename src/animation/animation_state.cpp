// @flags /O2 /arch:SSE /Gr
/* Controls animation playback for an object or a first-person weapon. The graph groups clips
   by mode, weapon class and weapon type. A set names an action within that group.
   Channel 0 plays the base clip, channel 1 a slower stride blended with it by speed,
   and channel 2 the transition into the base clip. animation_set starts a clip or accepts
   names alone. update advances one tick. sample applies the pose. The state also reads motion,
   finds overlays (clips played over a pose), selects hit reactions and builds skeleton matrices. */

#include "string_handles.h"
#include "animation_sampling.h"
#include "base_definitions.h"
#include "globals.h"
#include "animation_playback_sampling.h"
#include "animation_state.h"
#include "quaternion_and_segment_math.h"
#include <math.h>
#include <string.h>
#include "animation_node_sampling.h"
#include "matrix4x3.h"
#include "animation_graph_lookups.h"
#include "animation_blend_counter.h"
#include "animation_channel_state.h"
#include "animation_channel_status.h"
#include "scenery_animation.h"
#include "animation_frame_motion.h"
#include "vector_magnitudes.h"
#include "object_datum.h"
#include "value_limits.h"

// The default weapon class the graph gives one weapon type. The graph's weapons are sorted by weapon type.
// names_resolve uses weapon_class in place of the requested class, unless weapon_class is NONE or any
// or the requested class is dual.
struct s_graph_weapon_class_entry
{
	long weapon_type;
	long weapon_class;
};

enum
{
	k_animation_root_node_mask = 1,
	k_animation_lookup_no_flags = 0,
	k_channel_no_flags = 0
};

// the axes of acceleration_overlay_get
enum
{
	_acceleration_axis_forward = 0,
	_acceleration_axis_sideways = 1,
	_acceleration_axis_vertical = 2
};

bool g_animation_movement_blend_enabled = true;
bool g_animation_transitions_enabled = true;

// Returns true if the channel has both a graph and an animation.
// Keep the inline test here. Some playback paths need the separate call to animation_channel_has_animation.
inline bool channel_valid(c_animation_channel const *channel)
{
	return channel->graph_tag_index != NONE && channel->animation_id.index != NONE;
}

// Empties the channels and forgets the graph, the names and the blends.
// @retail 0x1cafc0
void s_animation_state::reset()
{
	long i;

	for (i = 0; i < k_animation_state_channel_count; i++)
	{
		channels[i].reset();
	}
	flags = 0;
	transition_flags = 0;
	graph_tag_index = NONE;
	pose_blend.duration_ticks = 0;
	pose_blend.progress_ticks = 0;
	pose_blend.blend_flags = 0;
	second_blend.duration_ticks = 0;
	second_blend.progress_ticks = 0;
	second_blend.blend_flags = 0;
	current_mode = NONE;
	current_set = NONE;
	current_weapon_class = NONE;
	current_weapon_type = NONE;
	movement_blend = 0.0f;
}

// Starts with empty channels and no graph.
// @retail 0x1caed0
s_animation_state::s_animation_state()
{
	reset();
}

/* Forgets the animations of the channels and leaves their positions and flags. Callers use it to finish
   with a temporary state. */
// @retail 0x1cb0a0
void s_animation_state::channels_clear_partial()
{
	c_animation_channel *channel = &channels[k_animation_state_channel_count];
	long i = k_animation_state_channel_count;

	do
	{
		channel--;
		i--;
		channel->graph_tag_index = NONE;
		channel->animation_id.graph_index = NONE;
		channel->animation_id.index = NONE;
		channel->set_id = NONE;
		channel->delay_ticks = 0;
	}
	while (i);
}

// Returns the number of nodes in the skeleton. Requires a graph. The separate node_count method checks for a
// null graph.
// @retail 0x1cbd30
short s_animation_state::node_count_get()
{
	return (short)graph_get()->node_count;
}

// Finds a node of the skeleton by its name and returns its index or NONE.
// @retail 0x1cbde0
long s_animation_state::node_find(long name)
{
	s_graph_tag *graph = graph_get();
	long i;

	for (i = 0; i < graph->node_count; i++)
	{
		if (graph->nodes[i].name == name)
		{
			return i;
		}
	}
	return NONE;
}

// Returns the graph's entry for a sound, or null for NONE.
// @retail 0x1cbe20
s_graph_entry *s_animation_state::sound_entry_get(long index)
{
	if (index == NONE)
	{
		return NULL;
	}
	return &graph_get()->sounds[index];
}

// Returns the skeleton node count, or zero for a null graph pointer.
// @retail 0x1cbe90
long s_animation_state::node_count()
{
	long count = 0;
	s_graph_tag *graph = graph_get();

	if (graph)
	{
		count = (short)graph->node_count;
	}
	return count;
}

// Looks up the graph for the state. Requires a valid graph tag index.
// @retail 0x1cc2d0
s_graph_tag *s_animation_state::graph_get()
{
	return graph_tag_get(graph_tag_index);
}

// Keep the previous event source between these weights so small speed changes cannot switch it back and forth.
#define k_base_leads_below 0.45f
#define k_slow_movement_leads_above 0.55f

// At or above this blend weight, sample only the slow stride.
// At or below k_animation_epsilon, sample only the base stride.
#define k_movement_blend_full 0.9999f
// Scale applied in blend_fraction after biasing the weight by k_animation_epsilon.
#define k_movement_blend_bias_scale 1.0002f

// Chooses which stride sends frame events, sounds and effects. Without a blend the base stride sends them.
// Between weights 0.45 and 0.55 inclusive, a blend keeps its previous choice.
// @retail 0x1cb680
void s_animation_state::update_blend_flags()
{
	dword base_flags = channels[_animation_channel_base].flags;
	dword slow_flags = channels[_animation_channel_slow_movement].flags;
	if (!g_animation_movement_blend_enabled || !channel_valid(&channels[_animation_channel_slow_movement]) ||
		k_base_leads_below > movement_blend)
	{
		flags &= ~k_animation_state_second_leads_flag;
		long leading_graph_index = channels[_animation_channel_base].graph_tag_index;
		base_flags &= ~k_channel_without_events_mask;
		slow_flags |= k_channel_without_events_mask;
		if (leading_graph_index == NONE)
			goto store_slow_flags;
	}
	else if (movement_blend > k_slow_movement_leads_above)
	{
		long trailing_graph_index = channels[_animation_channel_base].graph_tag_index;
		flags |= k_animation_state_second_leads_flag;
		base_flags |= k_channel_without_events_mask;
		slow_flags &= ~k_channel_without_events_mask;
		if (trailing_graph_index == NONE)
			goto store_slow_flags;
	}
	else
		return;
	if (channels[_animation_channel_base].animation_id.index != NONE)
		channels[_animation_channel_base].flags = (word)base_flags;
store_slow_flags:
	if (channel_valid(&channels[_animation_channel_slow_movement]))
		channels[_animation_channel_slow_movement].flags = (word)slow_flags;
}

// Clears all three channels without changing the saved lookup names.
// @retail 0x1ccba0
void s_animation_state::channels_clear()
{
	long i;

	for (i = 0; i < k_animation_state_channel_count; i++)
	{
		channels[i].clear();
	}
}

// Clears the slow stride and transition, leaving the base clip alone.
// @retail 0x1ccc50
void s_animation_state::secondary_channels_clear()
{
	long i;

	for (i = _animation_channel_slow_movement; i < k_animation_state_channel_count; i++)
	{
		channels[i].clear();
	}
}

// Returns the current animation ID, or index NONE. An enabled transition takes precedence.
// During a movement blend the base clip remains current until the slow stride has nearly all the weight.
// @retail 0x1cd510
c_animation_in_graph s_animation_state::current_animation_get()
{
	c_animation_in_graph result;

	if (g_animation_transitions_enabled && channel_valid(&channels[_animation_channel_transition]))
	{
		result = channels[_animation_channel_transition].animation_id;
	}
	else if (g_animation_movement_blend_enabled && channel_valid(&channels[_animation_channel_slow_movement]) &&
		movement_blend >= k_movement_blend_full)
	{
		result = channels[_animation_channel_slow_movement].animation_id;
	}
	else if (channel_valid(&channels[_animation_channel_base]))
	{
		result = channels[_animation_channel_base].animation_id;
	}
	return result;
}

// Biases the weight slightly toward slow movement and clamps it to [0, 1]. Even zero gets a small bias.
PRIVATE __forceinline real blend_fraction(real blend)
{
	real fraction = PIN(blend + k_animation_epsilon, 0.0f, k_movement_blend_full) * k_movement_blend_bias_scale;

	return PIN(fraction, 0.0f, 1.0f);
}

// Returns the slow stride weight after the bias used for sampling.
// @retail 0x1cdf00
real s_animation_state::blend_fraction_get()
{
	return blend_fraction(movement_blend);
}

/* Resolves the mode, weapon class, weapon type and set for an animation lookup.
   _string_id_current uses the stored name or falls back to _string_id_default.
   NONE selects the default class or "any" type but stays NONE for mode or set.
   The graph can override the class for the resolved type unless the class is dual. */
// @retail 0x1cc2f0
void s_animation_state::names_resolve(s_animation_names *names, long mode, long weapon_class, long weapon_type, long set)
{
	s_graph_weapon_class_entry *entry;
	long resolved_weapon_class;

	// Resolve the mode and weapon names before consulting the graph.
	names->mode = mode;
	names->weapon_class = weapon_class;
	names->weapon_type = weapon_type;
	names->set = set;
	if (mode == _string_id_current)
	{
		names->mode = current_mode;
		if (names->mode == NONE)
		{
			names->mode = _animation_mode_default;
		}
	}
	if (names->mode == _string_id_default)
	{
		names->mode = _animation_mode_default;
	}
	if (weapon_class == _string_id_current)
	{
		names->weapon_class = current_weapon_class;
	}
	if (names->weapon_class == _string_id_default || names->weapon_class == NONE)
	{
		names->weapon_class = _animation_default_weapon_class;
	}
	if (weapon_type == _string_id_current)
	{
		names->weapon_type = current_weapon_type;
	}
	if (names->weapon_type == _string_id_default || names->weapon_type == NONE)
	{
		names->weapon_type = _string_id_any;
	}

	// Keep the direct tag lookup here so the compiler can read the weapons block in place.
	resolved_weapon_class = names->weapon_class;
	entry = (s_graph_weapon_class_entry *)sorted_array_find_by_key(
		&((s_graph_tag *)g_tag_instances[graph_tag_index & k_animation_graph_index_mask].bytes)->weapons,
		names->weapon_type, sizeof(s_graph_weapon_class_entry));
	if (entry && entry->weapon_class != NONE && entry->weapon_class != _string_id_any &&
		resolved_weapon_class != _animation_dual_weapon_class)
	{
		resolved_weapon_class = entry->weapon_class;
	}
	names->weapon_class = resolved_weapon_class;

	// A request for the current set falls back to idle if the state has no saved set.
	if (set == _string_id_current)
	{
		names->set = current_set;
		if (names->set == NONE)
		{
			names->set = _animation_idle;
		}
	}
	if (names->set == _string_id_default)
	{
		names->set = _animation_idle;
	}
}

// Requests the streamed data of a clip and its linked variants. Does nothing without a graph or an active cache.
// The walk takes the given clip, then every variant after the first one in the list.
// If the given clip is a later variant, it is requested twice and the first one is skipped.
// @retail 0x1ce1e0
void s_animation_state::animation_touch(c_animation_in_graph animation_id)
{
	if (graph_tag_index != NONE)
	{
		animation_graph_request_variants(graph_tag_get(graph_tag_index), animation_id);
	}
}

// Seeks to a time in seconds at 30 frames per second without reporting events.
// @retail 0x1ccb80
void animation_channel_set_time(c_animation_channel *channel, real seconds)
{
	if (channel_valid(channel))
	{
		channel->set_frame_position(seconds * k_animation_frames_per_second);
	}
}

// Maps each model node to a graph node of the same name and returns true if all match.
// Writes the model node count and puts NONE in the map for each missing node.
// @retail 0x1cbdb0
bool s_animation_state::node_map_build(long render_model_tag_index, long *node_count, long *node_map)
{
	return animation_graph_map_model_nodes(render_model_tag_index, graph_tag_get(graph_tag_index), node_count, node_map);
}

// Returns true if the state has a graph and the channel has a graph and a clip.
// Runs one channel tick unless the state is frozen.
// @retail 0x1cb5b0
bool s_animation_state::channel_update(c_animation_channel *channel, animation_event_callback callback, long user)
{
	bool result = false;

	if (graph_tag_index != NONE && channel_valid(channel))
	{
		if (!(flags & k_animation_state_is_frozen_flag))
		{
			channel->update(this, callback, user);
		}
		result = true;
	}
	return result;
}

// Returns the node mapping of an animation that comes from an inherited graph, or null.
// @retail 0x1cbe50
s_graph_inheritance *s_animation_state::inheritance_get(c_animation_in_graph animation_id)
{
	s_graph_inheritance *result = NULL;

	if (animation_id.index != NONE && animation_id.graph_index != NONE)
	{
		// The graph tag index is read after both animation ID checks to match the original's code.
		result = animation_graph_resolve_node_mapping(graph_tag_get(*(volatile long const *)&graph_tag_index), animation_id);
	}
	return result;
}

// Returns the length of the channel's animation in seconds, or zero if it has none.
// @retail 0x1ccb40
real animation_channel_get_duration(c_animation_channel const *channel)
{
	real result = 0.0f;

	if (channel_valid(channel))
	{
		result = (real)channel->animation_channel_get_clip()->frame_count * (1.0f / k_animation_frames_per_second);
	}
	return result;
}

/* Picks one of the clip's linked variants at random, or returns the original ID if none are linked.
   The variants form a list. The first one wins without a draw if its weight is 1 or more. Otherwise
   the first variant whose weight is at least a random number from 0 to 1 wins, or the last one. */
// @retail 0x1cb3b0
c_animation_in_graph s_animation_state::variant_get(c_animation_in_graph animation_id)
{
	c_animation_in_graph result = animation_id;

	if (result.index != NONE)
	{
		s_graph_tag *graph = graph_tag_get(graph_tag_index);

		if (graph)
		{
			result = *animation_graph_choose_variant(graph, &animation_id, result,
				(bool)(((dword)(short)flags >> (long)_animation_state_has_fixed_seed_bit) & 1));
		}
	}
	return result;
}

// Returns true if the channel starts the clip or a requested random variant at frame zero and rate 1.
// The channel keeps the set, indices and source kind for later lookups.
// A missing graph or clip leaves the channel alone.
// @retail 0x1cb410
inline bool s_animation_state::channel_start(c_animation_channel *channel, c_animation_in_graph animation_id, long set_id,
	char item_index, char animation_index, char source_kind, dword channel_flags)
{
	bool result = false;

	if (has_graph())
	{
		if (channel_flags & k_channel_picks_variant_flag)
		{
			animation_id = variant_get(animation_id);
		}
		long state_graph_index = graph_tag_index;
		if (channel->set(state_graph_index, channel_flags, animation_id, set_id, item_index, animation_index, source_kind))
		{
			if (channel_flags & k_channel_refresh_frame_on_start_flag)
			{
				channel->set_frame_position(0.0f);
			}
			if (channel_flags & k_channel_resets_rate_flag)
			{
				channel->rate = 1.0f;
			}
			result = true;
		}
	}
	return result;
}

/* Offsets the root to close the gap between the transition's end and the base clip's start
   in proportion to transition progress and pose weight. */
// @retail 0x1ce110
void s_animation_state::translation_apply(real_quaternion_transform *root_transform, real scale)
{
	if (transition_flags & k_transition_has_offset_flag)
	{
		c_animation_channel *channel = &channels[_animation_channel_transition];

		if (channel_valid(channel))
		{
			real fraction = channel->get_frame_ratio() * scale;

			point3f *translation = &root_transform->position;
			// The separate volatile loads keep all three offsets in order before the sums.
			real offset_x = *(volatile real const *)&transition_offset.i;
			real offset_y = *(volatile real const *)&transition_offset.j;
			real offset_z = *(volatile real const *)&transition_offset.k;
			real x = translation->x + offset_x * fraction;
			real y = translation->y + offset_y * fraction;
			real z = translation->z + offset_z * fraction;

			translation->x = x;
			translation->y = y;
			translation->z = z;
		}
	}
}

// Requests animation resources for a mode, weapon class and weapon type at the selected priorities.
// Includes fallback weapon names and inherited graphs.
// @retail 0x1ce180
void s_animation_state::resources_request(long mode, long weapon_class, long weapon_type, bool urgent, bool nonurgent)
{
	if (graph_tag_index != NONE)
	{
		s_animation_names names;

		names_resolve(&names, mode, weapon_class, weapon_type, _string_id_current);
		animation_graph_request_weapon_resources(graph_tag_get(graph_tag_index), names.mode, names.weapon_class,
			names.weapon_type, urgent, nonurgent);
	}
}

/* Drops the transition and the pose blend and puts the other channels on their last frame.
   The next update can realign the slow clip with the base clip. */
// @retail 0x1cdf50
void s_animation_state::channels_finish()
{
	channels[_animation_channel_transition].clear();
	if (channel_valid(&channels[_animation_channel_base]))
	{
		channels[_animation_channel_base].set_frame_last();
	}
	if (channel_valid(&channels[_animation_channel_slow_movement]))
	{
		channels[_animation_channel_slow_movement].set_frame_last();
	}
	pose_blend.duration_ticks = 0;
	pose_blend.progress_ticks = 0;
	pose_blend.blend_flags = 0;
	// The transition was cleared above. Keep its pause check alongside the others for the compiler.
	if (channel_valid(&channels[_animation_channel_transition]) && (channels[_animation_channel_transition].flags &
		k_channel_plays_flag))
	{
		channels[_animation_channel_transition].status_flags |= k_channel_is_paused_flag;
	}
	if (channel_valid(&channels[_animation_channel_base]) && (channels[_animation_channel_base].flags & k_channel_plays_flag))
	{
		channels[_animation_channel_base].status_flags |= k_channel_is_paused_flag;
	}
	c_animation_channel *blend_channel = &channels[_animation_channel_slow_movement];
	if (channel_valid(blend_channel) && (blend_channel->flags & k_channel_plays_flag))
	{
		blend_channel->status_flags |= k_channel_is_paused_flag;
	}
}

// Returns true if the graph lists the mode explicitly and requests urgent resources if so.
// @retail 0x1cb920
bool animation_can_request_mode(void *animation_state, long mode)
{
	s_animation_state *state = (s_animation_state *)animation_state;
	bool result = false;

	if (state->graph_tag_index != NONE)
	{
		// Each sorted list in the graph starts with a count followed by a pointer.
		bool found = sorted_array_find_by_key((s_sorted_array *)&state->graph_get()->mode_count, mode,
			sizeof(s_graph_mode_entry)) != NULL;

		if (found)
		{
			state->resources_request(mode, _string_id_current, _string_id_current, true, false);
		}
		result = found;
	}
	return result;
}

// Requests animation resources for a mode, weapon class and weapon type at the selected priorities.
// Keep this declaration for the separate inline path used by lookups in animation_graph_lookups.cpp.
void graph_resources_request(s_graph_tag *graph, long mode, long weapon_class, long weapon_type, bool urgent,
	bool nonurgent);

/* Returns true for a clip or, if names alone count, a matching weapon type with result->index NONE.
   Success requests urgent resources. names receives the resolved request.
   found gets the last mode, weapon class and type tried, or NONE for each untried field.
   Its set changes only if the idle fallback finds a clip. A match on names alone replaces
   only fields matched as "any", so found need not describe the matching entry. */
// @retail 0x1cc3f0
bool s_animation_state::animation_lookup(s_animation_names *names, s_animation_names *found, long mode, long weapon_class,
	long weapon_type, long set, long lookup_flags, c_animation_in_graph *result)
{
	s_graph_tag *graph = graph_get();
	bool success = false;

	names_resolve(names, mode, weapon_class, weapon_type, set);
	*found = *names;

	// The names are copied to locals first to match the original's code.
	long resolved_weapon_type = names->weapon_type;
	long resolved_weapon_class = names->weapon_class;
	long resolved_mode = names->mode;
	long resolved_set = names->set;

	// Try the requested set before falling back to idle.
	*result = graph->animation_get(resolved_mode, resolved_weapon_class, resolved_weapon_type, resolved_set,
		&found->mode, &found->weapon_class, &found->weapon_type);
	if (result->index != NONE)
	{
		success = true;
	}
	else
	{
		if (lookup_flags & k_animation_set_tries_default_set_flag)
		{
			*result = graph->animation_get(names->mode, names->weapon_class, names->weapon_type, _animation_idle,
				&found->mode, &found->weapon_class, &found->weapon_type);
			if (result->index != NONE)
			{
				found->set = _animation_idle;
				success = true;
			}
		}

		// A names-only match can succeed without a playable clip.
		if (result->index == NONE && (lookup_flags & k_animation_set_accepts_names_flag))
		{
			long names_weapon_type = names->weapon_type;
			long names_weapon_class = names->weapon_class;
			long names_mode = names->mode;

			if (animation_graph_find_weapon_type(graph, names_mode, names_weapon_class, names_weapon_type))
			{
				success = true;
			}
			else if (animation_graph_find_weapon_type(graph, names_mode, names_weapon_class, _string_id_any))
			{
				success = true;
				found->weapon_type = _string_id_any;
			}
			else if (animation_graph_find_weapon_type(graph, names_mode, _string_id_any, names_weapon_type))
			{
				success = true;
				found->weapon_class = _string_id_any;
			}
			else if (animation_graph_find_weapon_type(graph, names_mode, _string_id_any, _string_id_any))
			{
				success = true;
				found->weapon_class = _string_id_any;
				found->weapon_type = _string_id_any;
			}
			else if (animation_graph_find_weapon_type(graph, _string_id_any, _string_id_any, _string_id_any))
			{
				success = true;
				found->mode = _string_id_any;
				found->weapon_class = _string_id_any;
				found->weapon_type = _string_id_any;
			}
		}
	}

	// found names the resources to request. An exact match on names alone leaves it as the failed clip
	// search wrote it. It then holds the last names tried, which need not be the matching entry.
	if (success)
	{
		graph_resources_request(graph, found->mode, found->weapon_class, found->weapon_type, true, false);
	}
	return success;
}

/* a set and the set that holds the slower animations its movement is blended with */
struct s_movement_blend_set
{
	long set;
	long partner_set;
};

enum
{
	k_movement_blend_set_count = 4
};

s_movement_blend_set g_animation_blend_set_table[k_movement_blend_set_count] =
{
	{ _animation_move_forward, _animation_move_forward_slow },
	{ _animation_move_back, _animation_move_back_slow },
	{ _animation_move_left, _animation_move_left_slow },
	{ _animation_move_right, _animation_move_right_slow },
};

// Returns the slower set for the same direction, or NONE for an unpaired set.
PRIVATE __forceinline long movement_blend_set_get(long set)
{
	long i;

	for (i = 0; i < k_movement_blend_set_count; i++)
	{
		if (set == g_animation_blend_set_table[i].set)
		{
			return g_animation_blend_set_table[i].partner_set;
		}
	}
	return NONE;
}

/* Returns the slow stride for this direction and writes its set to partner_set.
   Both the clip index and partner_set are NONE if no blend is available. */
// @retail 0x1cccd0
c_animation_in_graph s_animation_state::movement_blend_lookup(long set, long mode, long weapon_class, long weapon_type,
	long *partner_set)
{
	c_animation_in_graph animation_id;
	long found_set = movement_blend_set_get(set);

	*partner_set = NONE;
	if (g_animation_movement_blend_enabled && found_set != NONE)
	{
		s_animation_names found;
		s_animation_names names;

		if (animation_lookup(&names, &found, mode, weapon_class, weapon_type, found_set, k_animation_lookup_no_flags, &animation_id))
		{
			*partner_set = found_set;
		}
		else
		{
			animation_id.graph_index = NONE;
			animation_id.index = NONE;
		}
	}
	return animation_id;
}

enum
{
	_transition_without_event = 0,
	_transition_on_first_event = 1,
	_transition_on_second_event = 2,
	_transition_on_third_event = 3,
	_transition_on_fourth_event = 4,
	k_transition_event_frame_window = 3,  /* the current frame and the two after it */
};

// Converts a transition kind to its frame event type. Kinds 1 through 4 correspond to events 5 through 8.
PRIVATE inline long transition_event_type(long kind)
{
	long type = _animation_event_first_transition;

	if (kind == _transition_on_first_event)
	{
		type = _animation_event_first_transition;
	}
	else if (kind == _transition_on_second_event)
	{
		type = _animation_event_second_transition;
	}
	else if (kind == _transition_on_third_event)
	{
		type = _animation_event_third_transition;
	}
	else if (kind == _transition_on_fourth_event)
	{
		type = _animation_event_fourth_transition;
	}
	return type;
}

// Returns the frame of the first event in the list that has the given type and lies after the given frame,
// or NONE. The first search calls animation_find_next_event_frame, which does the same. Keep the repeat
// search inline for the compiler.
PRIVATE inline short animation_event_next(s_animation const *animation, long type, long frame)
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

// Returns a transition to the requested mode and set, or index NONE. An event on the current
// base frame or either of the next two takes precedence over an ordinary transition.
// If neither can start, even a past matching event sets wait_for_transition_event.
// @retail 0x1ccda0
c_animation_in_graph s_animation_state::transition_find(long mode, long set, bool *wait_for_transition_event)
{
	c_animation_in_graph result;

	*wait_for_transition_event = false;
	if (g_animation_transitions_enabled)
	{
		// Use the slow set for the ordinary transition only above the upper weight threshold.
		long source_set = current_set;
		real fraction = blend_fraction(movement_blend);

		if (g_animation_movement_blend_enabled && channel_valid(&channels[_animation_channel_slow_movement]) &&
			fraction > k_slow_movement_leads_above)
		{
			long partner_set = movement_blend_set_get(source_set);

			if (partner_set != NONE)
			{
				source_set = partner_set;
			}
		}

		c_animation_in_graph transition = graph_get()->transition_find(current_mode, current_weapon_class,
			current_weapon_type, source_set, NONE, NONE, mode, set, NONE, NONE, _transition_without_event);

		// Event transitions use the state's current set and the base clip's current frame.
		c_animation_in_graph event_transition;
		s_animation const *animation = channels[_animation_channel_base].animation_channel_get_clip();
		bool matched_event = false;

		if (animation)
		{
			long frame = real_truncate(channels[_animation_channel_base].frame_position);
			long kind;

			for (kind = _transition_on_first_event; kind <= _transition_on_fourth_event; kind++)
			{
				c_animation_in_graph candidate = graph_get()->transition_find(current_mode, current_weapon_class,
					current_weapon_type, current_set, NONE, NONE, mode, set, NONE, NONE, (char)kind);

				if (candidate.index != NONE)
				{
					long type = transition_event_type(kind);
					long event_frame = animation_find_next_event_frame(animation, type, NONE);

					while (event_frame != NONE && event_transition.index == NONE)
					{
						long frames_since_event = frame - event_frame;

						matched_event = true;
						if (frames_since_event < 1 && frames_since_event > -k_transition_event_frame_window)
						{
							event_transition = candidate;
						}
						else
						{
							event_frame = animation_event_next(animation, type, event_frame);
						}
					}
				}
			}
		}

		// Wait only if there was a matching event but neither transition can start now.
		if (transition.index != NONE && event_transition.index == NONE)
			result = transition;
		else if (event_transition.index != NONE)
			result = event_transition;
		else
			*wait_for_transition_event = matched_event;
	}
	return result;
}

// Unpauses a valid channel with playback enabled. An ended animation stays ended.
PRIVATE inline void channel_unpause(c_animation_channel *channel)
{
	if (channel_valid(channel) && (channel->flags & k_channel_plays_flag))
	{
		channel->status_flags &= ~k_channel_is_paused_flag;
	}
}

/* Switches the base channel to the clip for a mode, weapon class, weapon type and set, and starts the
   slow stride and the transition that go with it. Returns true if the base clip starts or if
   k_animation_set_accepts_names_flag lets the resolved names alone count, even on a failed lookup.
   The other k_animation_set_* flags also select movement blending and transitions.
   A transition holds the base clip at the start. Playback stays on the old clip while waiting
   for a transition event. update does not look for that event, so it takes another call to start the new clip. */
// @retail 0x1cd070
bool s_animation_state::animation_set(long mode, long weapon_class, long weapon_type, long set, long state_flags,
	long channel_flags)
{
	bool result = false;
	s_animation_names names;
	s_animation_names found;
	c_animation_in_graph animation_id;

	// Check the outgoing clip before a request can clear it.
	names.mode = mode;
	names.weapon_class = weapon_class;
	names.weapon_type = weapon_type;
	names.set = set;
	bool allows_blend_out = true;
	if (channel_valid(&channels[_animation_channel_base]))
	{
		// Keep this lookup inline for the compiler. The transition uses channel_allows_blend_out.
		allows_blend_out = !TEST_FIELD_BIT(animation_graph_resolve_and_request(
			graph_tag_get(channels[_animation_channel_base].graph_tag_index),
			channels[_animation_channel_base].animation_id)->disables_blend_out);
	}
	if (state_flags & k_animation_set_clears_first_flag)
	{
		channels_clear();
	}

	// Resolve the request even when only the new names are wanted.
	transition_flags &= ~k_transition_waits_for_event_flag;
	if (animation_lookup(&names, &found, mode, weapon_class, weapon_type, set, state_flags, &animation_id) &&
		animation_id.index != NONE && !(state_flags & k_animation_set_only_looks_up_flag))
	{
		c_animation_in_graph transition_id;
		bool wait_for_transition_event = false;
		real fraction;
		long partner_set;

		// Wait only if the caller allows it, the state is not frozen and the base clip is not stopped.
		// A start delay or a rate of zero does not count as stopped.
		if (!(state_flags & k_animation_set_without_transition_flag))
		{
			transition_id = transition_find(names.mode, names.set, &wait_for_transition_event);
			wait_for_transition_event &= !(flags & k_animation_state_is_frozen_flag);
			wait_for_transition_event &= (((dword)state_flags >> (long)_animation_set_may_wait_bit) &
				(channel_valid(&channels[_animation_channel_base]) && !animation_channel_is_stopped(&channels[_animation_channel_base]))) & 1;
		}
		if (wait_for_transition_event)
		{
			transition_flags |= k_transition_waits_for_event_flag;
		}
		else
		{
			transition_flags &= ~k_transition_waits_for_event_flag;
		}

		bool can_start = transition_id.index != NONE || !wait_for_transition_event;
		if (can_start)
		{
			// Carry the old progress forward or count it back from the end.
			fraction = 0.0f;
			if (((state_flags & k_animation_set_keeps_fraction_flag) || (state_flags & k_animation_set_reverses_fraction_flag)) &&
				channel_valid(&channels[_animation_channel_base]))
			{
				real frame_count = (real)channels[_animation_channel_base].animation_channel_get_clip()->frame_count - k_animation_epsilon;
				real frame_position = channels[_animation_channel_base].frame_position;

				if (frame_count > 0.0f)
				{
					frame_position = PIN(frame_position, 0.0f, frame_count);
					fraction = frame_position / frame_count;
					if (state_flags & k_animation_set_reverses_fraction_flag)
					{
						fraction = 1.0f - fraction;
					}
					fraction = PIN(fraction, 0.0f, 1.0f);
				}
			}

			// Find the matching slow movement before replacing the channels.
			c_animation_in_graph blend_id;
			partner_set = NONE;
			if (!(state_flags & k_animation_set_without_movement_blend_flag))
			{
				blend_id = movement_blend_lookup(names.set, names.mode, names.weapon_class, names.weapon_type, &partner_set);
			}

			// Start the base clip. A transition holds it at frame zero until the handoff.
			channels_clear();
			if (channel_start(&channels[_animation_channel_base], animation_id, found.set, NONE, NONE,
				_channel_source_animation, channel_flags))
			{
				bool blend_allowed;

				result = true;
				blend_allowed = channels[_animation_channel_base].allows_blend_in() & allows_blend_out;
				if (transition_id.index != NONE)
				{
					if (channel_start(&channels[_animation_channel_transition], transition_id, names.set, NONE, NONE, _channel_source_transition,
						k_channel_plays_flag | k_channel_refresh_frame_on_start_flag | k_channel_picks_variant_flag))
					{
						if (channels[_animation_channel_base].flags & k_channel_plays_flag)
						{
							channels[_animation_channel_base].status_flags |= k_channel_is_paused_flag;
						}
						blend_allowed &= channels[_animation_channel_transition].allows_blend_in();
						if (blend_allowed)
						{
							transition_offset_compute();
						}
					}
				}

				// Without a transition, resume at the saved fraction of the new clip.
				if (!animation_channel_has_animation(&channels[_animation_channel_transition]))
				{
					if (((state_flags & k_animation_set_keeps_fraction_flag) || (state_flags & k_animation_set_reverses_fraction_flag)) &&
						fraction > 0.0f)
					{
						channels[_animation_channel_base].set_frame_position(
							((real)channels[_animation_channel_base].animation_channel_get_clip()->frame_count - k_animation_epsilon) * fraction);
					}
				}

				// The old clip must allow blending out and the base and transition must allow blending in.
				if (!blend_allowed)
				{
					flags |= k_animation_state_blend_forbidden_flag;
				}
				else
				{
					flags &= ~k_animation_state_blend_forbidden_flag;
				}

				// The slow clip starts with zero weight and sends no events.
				if (blend_id.index != NONE)
				{
					if (channel_start(&channels[_animation_channel_slow_movement], blend_id, partner_set, NONE, NONE, _channel_source_animation,
						k_channel_interpolates_flag | k_channel_without_events_mask))
					{
						movement_blend = 0.0f;
					}
				}
			}
		}
	}

	// With this flag even a failed lookup accepts the resolved names. Only starting a clip unfreezes the state.
	if (!result)
	{
		if (state_flags & k_animation_set_accepts_names_flag)
		{
			result = true;
		}
	}
	else
	{
		flags &= ~k_animation_state_is_frozen_flag;
	}

	// Store the resolved request even on a wildcard or idle match.
	if (result)
	{
		bool mode_changed = stored_names.mode != names.mode;
		bool class_changed = stored_names.weapon_class != names.weapon_class;
		bool type_changed = stored_names.weapon_type != names.weapon_type;

		stored_names = names;
		if (mode_changed || class_changed || type_changed)
		{
			if (graph_tag_index != NONE && !(flags & k_animation_state_is_frozen_flag))
			{
				resources_request(stored_names.mode, stored_names.weapon_class, stored_names.weapon_type, true, true);
			}
			// Resume the movement channels only if there is no transition. The repeated channel test matches the
			// original's code.
			if (!channel_valid(&channels[_animation_channel_transition]))
			{
				channel_unpause(&channels[_animation_channel_transition]);
				if (!channel_valid(&channels[_animation_channel_transition]))
				{
					channel_unpause(&channels[_animation_channel_base]);
					channel_unpause(&channels[_animation_channel_slow_movement]);
				}
			}
		}
	}
	return result;
}

// Initializes the state and returns true if node counts match or model_tag_index is NONE.
// Supply a valid graph. The default animation need not start for initialization to succeed.
// @retail 0x1cb0d0
bool s_animation_state::initialize(long graph_tag_index, long model_tag_index, bool use_fixed_seed)
{
	bool result = false;
	if (model_tag_index == NONE || animation_graph_fits_model(graph_tag_index, model_tag_index))
	{
		if (use_fixed_seed)
		{
			flags |= k_animation_state_has_fixed_seed_flag;
		}
		else
		{
			flags &= ~k_animation_state_has_fixed_seed_flag;
		}
		current_mode = NONE;
		current_set = NONE;
		current_weapon_class = NONE;
		current_weapon_type = NONE;
		this->graph_tag_index = graph_tag_index;
		for (long i = 0; i < k_animation_state_channel_count; i++)
		{
			channels[i].clear();
		}
		animation_set(_string_id_default, _string_id_default, _string_id_default, _string_id_default,
			k_animation_set_is_unused_flag | k_animation_set_tries_default_set_flag | k_animation_set_accepts_names_flag |
			k_animation_set_clears_first_flag | k_animation_set_without_movement_blend_flag | k_animation_set_without_transition_flag,
			k_channel_usual_flags);
		s_animation_blend_counter *counter = &pose_blend;
		counter->duration_ticks = 0;
		counter->progress_ticks = 0;
		counter->blend_flags = 0;
		counter->curve_type = _animation_blend_smoothstep;
		second_blend.duration_ticks = 0;
		second_blend.progress_ticks = 0;
		second_blend.blend_flags = 0;
		transition_flags = 0;
		movement_blend = 0.0f;
		result = true;
	}
	return result;
}

/* Samples the root at the given time in seconds, using the stored first frame near zero if available.
   Align transform to 16 bytes and set it to identity before sampling an overlay. */
// @retail 0x1cbec0
void s_animation_state::animation_transform_get(c_animation_in_graph animation_id, real seconds,
	real_quaternion_transform *transform)
{
	real frame = seconds * k_animation_frames_per_second;

	if (fabs(frame) < k_animation_epsilon && animation_graph_get_initial_transform(graph_get(), animation_id, transform))
	{
		return;
	}
	s_graph_tag *graph = graph_get();
	// Keep frame sampling out of line to match the original's code.
#pragma inline_depth(0)
	animation_graph_sample_frame(graph, animation_id, k_animation_root_only_count, frame, 1.0f,
		inheritance_get(animation_id), NULL, transform, true);
#pragma inline_depth()
}

// Gets the same root transform as a matrix, with a scale of 1.
// @retail 0x1cbf50
void s_animation_state::animation_matrix_get(c_animation_in_graph animation_id, real seconds, long unused,
	transform4x3f *matrix)
{
	// Taking the address keeps this argument on the stack for the original compiler.
	long const *unused_reference = &unused;
	__declspec(align(16)) real_quaternion_transform transform = *g_real_math_identity_transform;

	animation_transform_get(animation_id, seconds, &transform);
	matrix3x3_from_quaternion(&matrix->rotation, &transform.rotation);
	// Keep the zero stores for the original compiler even though the sampled position replaces them.
	matrix->position.x = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.z = 0.0f;
	matrix->scale = 1.0f;
	matrix->position = transform.position;
}

/* Writes the root node's velocity in units per second at the given playback rate.
   The measurement spans the frame ending at seconds, or the first frame for earlier times. */
// @retail 0x1cbfd0
void s_animation_state::animation_velocity_get(c_animation_in_graph animation_id, real seconds, real rate, long unused,
	vector3f *velocity)
{
	// Taking the address keeps this argument on the stack for the original compiler.
	long const *unused_reference = &unused;
	__declspec(align(16)) real_quaternion_transform previous;
	__declspec(align(16)) real_quaternion_transform current;
	real scale;

	if (!(seconds > 1.0f / k_animation_frames_per_second))
	{
		seconds = 1.0f / k_animation_frames_per_second;
	}
	previous = *g_real_math_identity_transform;
	current = *g_real_math_identity_transform;
	animation_transform_get(animation_id, seconds - 1.0f / k_animation_frames_per_second, &previous);
	animation_transform_get(animation_id, seconds, &current);
	scale = rate * k_animation_frames_per_second;
	velocity->i = (current.position.x - previous.position.x) * scale;
	velocity->j = (current.position.y - previous.position.y) * scale;
	velocity->k = (current.position.z - previous.position.z) * scale;
}

/* Stores the root offset from the end of the transition to the start of the base clip.
   Clears the offset and its flag if either clip is missing or the transition forbids it. */
// @retail 0x1ce010
void s_animation_state::transition_offset_compute()
{
	transition_offset = *g_real_math_zero_vector3d;
	transition_flags &= ~k_transition_has_offset_flag;
	if (channel_valid(&channels[_animation_channel_transition]) && channel_valid(&channels[_animation_channel_base]) &&
		channels[_animation_channel_transition].allows_transition_offset())
	{
		__declspec(align(16)) real_quaternion_transform transition = *g_real_math_identity_transform;
		__declspec(align(16)) real_quaternion_transform current = *g_real_math_identity_transform;

		c_animation_in_graph animation_id = channels[_animation_channel_transition].animation_id;
		animation_transform_get(animation_id, channels[_animation_channel_transition].get_duration(), &transition);
		animation_id = channels[_animation_channel_base].animation_id;
		animation_transform_get(animation_id, 0.0f, &current);
		vector3d_from_points3d(&transition.position, &current.position, &transition_offset);
		transition_flags |= k_transition_has_offset_flag;
	}
}

// Returns the ID of the clip with this name. Its index is NONE if the name is absent.
// @retail 0x1cbd10
c_animation_in_graph s_animation_state::animation_find(long name)
{
	return graph_get()->animation_by_name(name);
}

// Builds the node matrices of the skeleton from the node orientations, below the root matrix.
// @retail 0x1cbd50
void s_animation_state::nodes_compute(transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root)
{
	animation_graph_build_node_matrices(graph_get(), matrices, orientations, root);
}

// Blends orientations in place from the previous pose. A null mask selects all nodes.
// @retail 0x1cc2b0
void s_animation_state::orientations_blend(s_blend_orientation const *previous_orientations, short count, dword const *mask,
	s_blend_orientation *orientations)
{
	// The blend routines read the state's tick counts as signed bytes.
	animation_blend_node_orientations((s_blend_counter const *)&pose_blend, count, mask, previous_orientations, orientations);
}

/* Starts a blend away from the current pose. Copies current_orientations to previous_orientations, the pose
   to blend from, sets the counter and returns true. Without nodes, for zero seconds or less, or if
   a longer blend remains, it returns false and leaves the blend alone. A duration that rounds to
   one tick or less disables blending even on success. */
// @retail 0x1cb5f0
bool animation_state_begin_pose_blend(s_animation_state *state, real seconds, long node_count,
	s_blend_orientation *previous_orientations, s_blend_orientation const *current_orientations)
{
	bool result = false;

	if (node_count > 0 && seconds > 0.0f)
	{
		s_animation_blend_counter *counter = &state->pose_blend;

		if (counter->duration_ticks == 0 || (counter->blend_flags & k_animation_blend_has_finished_flag) ||
			seconds >= animation_blend_seconds_remaining((s_blend_counter const *)counter))
		{
			counter->duration_ticks = 0;
			counter->progress_ticks = 0;
			counter->blend_flags = 0;
			memcpy(previous_orientations, current_orientations, node_count * sizeof(s_animation_node_orientation));
			animation_blend_counter_set((s_blend_counter *)counter, true, seconds);
			result = true;
		}
	}
	return result;
}

// Returns true if the clip allows blending out or the channel is empty.
inline bool channel_allows_blend_out(c_animation_channel const *channel)
{
	bool result = true;

	if (channel_valid(channel))
	{
		result = !TEST_FIELD_BIT(channel->animation_channel_get_clip()->disables_blend_out);
	}
	return result;
}

#define k_transition_end_blend_seconds 0.267f

// Updates active channels and returns true if the state has a graph or no channels are active.
// A missing state graph stops the channel loop. Freezing skips playback but still checks the graph.
// Even when frozen or missing the state graph, check for a transition ending and align the strides.
// @retail 0x1cb710
bool s_animation_state::update(animation_event_callback callback, long user, long node_count,
	s_blend_orientation *previous_orientations, s_blend_orientation const *current_orientations)
{
	bool result = true;
	c_animation_channel *channel = channels;
	long i;

	for (i = 0; result; i++, channel++)
	{
		if (i >= k_animation_state_channel_count)
			break;
		if (channel_valid(channel))
		{
			result &= channel_update(channel, callback, user);
		}
	}

	// Release the base clip when the transition ends or one more tick would reach its end.
	if (channel_valid(&channels[_animation_channel_transition]) &&
		(channels[_animation_channel_transition].status_flags & k_channel_is_at_end_mask))
	{
		if (channel_allows_blend_out(&channels[_animation_channel_transition]))
		{
			animation_state_begin_pose_blend(this, k_transition_end_blend_seconds, node_count, previous_orientations,
				current_orientations);
		}
		channels[_animation_channel_transition].clear();
		if (channel_valid(&channels[_animation_channel_base]) && (channels[_animation_channel_base].flags & k_channel_plays_flag))
		{
			channels[_animation_channel_base].status_flags &= ~k_channel_is_paused_flag;
		}
	}

	// Match the slow stride to the base clip's playback fraction, even while frozen.
	// The base stride advances before we choose which stride sends events. The slow stride advances
	// afterward, so a switch can let both strides or neither send events this tick.
	update_blend_flags();
	if (g_animation_movement_blend_enabled && channel_valid(&channels[_animation_channel_slow_movement]))
	{
		s_animation *animation = channels[_animation_channel_base].animation_channel_get_clip();
		real ratio = 0.0f;

		if (animation->frame_count > 0)
		{
			ratio = channels[_animation_channel_base].frame_position / (real)animation->frame_count;
			ratio = PIN(ratio, 0.0f, 1.0f);
		}
		c_animation_channel_advance(&channels[_animation_channel_slow_movement],
			(real)channels[_animation_channel_slow_movement].animation_channel_get_clip()->frame_count * ratio, this,
			callback, user);
	}
	return result;
}

// Returns true if the channel starts the clip or a requested random variant.
// No source kind is saved, so channel_refresh clears the channel.
// @retail 0x1cb490
inline bool s_animation_state::channel_play(c_animation_channel *channel, c_animation_in_graph animation_id, dword channel_flags)
{
	bool result = false;

	if (has_graph())
	{
		result = channel_start(channel, animation_id, NONE, NONE, NONE, NONE, channel_flags);
	}
	return result;
}

// Looks up a clip by name and returns true if the channel starts it or a random variant requested by channel_flags.
// @retail 0x1cb4c0
bool s_animation_state::channel_play_named(c_animation_channel *channel, long name, dword channel_flags)
{
	bool result = false;

	if (graph_tag_index != NONE)
	{
		c_animation_in_graph animation_id = graph_get()->animation_by_name(name);

		if (animation_id.index != NONE)
		{
			result = channel_start(channel, animation_id, name, NONE, NONE, _channel_source_animation, channel_flags);
		}
	}
	return result;
}

// Advances both blend counters and returns true if either advances, including its last tick.
// Resets the pose blend when it ends.
// @retail 0x1cd4e0
bool s_animation_state::blend_counters_update()
{
	bool result = animation_blend_counter_advance((s_blend_counter *)&pose_blend);

	if (pose_blend.blend_flags & k_animation_blend_has_finished_flag)
	{
		s_animation_blend_counter *counter = &pose_blend;

		counter->duration_ticks = 0;
		counter->progress_ticks = 0;
		counter->blend_flags = 0;
	}
	// Advance the second counter independently. This file never starts it.
	// Without a duration it stays idle and gives false. Unlike pose_blend, it keeps its finished flag.
	result |= animation_blend_counter_advance((s_blend_counter *)&second_blend);
	return result;
}

// Applies the transition or the blended movement pose to the selected nodes in transforms.
// A null mask allows every node within each channel's arm restriction.
// Only the root receives the transition offset.
// @retail 0x1cd590
void s_animation_state::sample(long render_model, real weight, dword const *node_mask, real_quaternion_transform *transforms,
	long unused, long object_index, long node_count)
{
	if (g_animation_transitions_enabled && channel_valid(&channels[_animation_channel_transition]))
	{
		channels[_animation_channel_transition].sample((void const *)render_model, weight, node_mask,
			node_count, transforms, unused, object_index);
		if (node_count > 0 && (!node_mask || (node_mask[0] & k_animation_root_node_mask)))
		{
			// The first transform holds the root orientation and translation.
			translation_apply(transforms, weight);
		}
	}
	else if (g_animation_movement_blend_enabled && channel_valid(&channels[_animation_channel_slow_movement]) &&
		movement_blend >= k_movement_blend_full)
	{
		channels[_animation_channel_slow_movement].sample((void const *)render_model, weight, node_mask,
			node_count, transforms, unused, object_index);
	}
	else if (g_animation_movement_blend_enabled && channel_valid(&channels[_animation_channel_slow_movement]) &&
		!(k_animation_epsilon >= movement_blend || movement_blend >= k_movement_blend_full))
	{
		real fraction = blend_fraction_get();

		channels[_animation_channel_base].sample((void const *)render_model, weight, node_mask,
			node_count, transforms, unused, object_index);
		channels[_animation_channel_slow_movement].sample((void const *)render_model, fraction * weight, node_mask,
			node_count, transforms, unused, object_index);
	}
	else
	{
		channels[_animation_channel_base].sample((void const *)render_model, weight, node_mask,
			node_count, transforms, unused, object_index);
	}
}

/* Writes movement and turn per second to velocity and turn_rate for the transition or the current
   movement blend. Both are zero if no channel is active or while the object's awake_ticks
   is positive, the short countdown that keeps a new animated object awake. */
// @retail 0x1cd6c0
void s_animation_state::movement_rate_get(long object_index, vector3f *velocity, real *turn_rate)
{
	bool has_awake_ticks = object_index != NONE && OBJECT_DATUM_AT(object_index)->awake_ticks > 0;

	if (!has_awake_ticks)
	{
		if (g_animation_transitions_enabled && channel_valid(&channels[_animation_channel_transition]))
		{
			channels[_animation_channel_transition].movement_rate_get(velocity, turn_rate);
		}
		else if (g_animation_movement_blend_enabled && channel_valid(&channels[_animation_channel_slow_movement]) &&
			movement_blend >= k_movement_blend_full)
		{
			channels[_animation_channel_slow_movement].movement_rate_get(velocity, turn_rate);
		}
		else if (g_animation_movement_blend_enabled && channel_valid(&channels[_animation_channel_slow_movement]) &&
			!(k_animation_epsilon >= movement_blend) && !(movement_blend >= k_movement_blend_full))
		{
			real fraction = blend_fraction_get();
			real slow_turn_rate;
			real base_turn_rate;
			vector3f slow_velocity;
			vector3f base_velocity;

			channels[_animation_channel_slow_movement].movement_rate_get(&slow_velocity, &slow_turn_rate);
			channels[_animation_channel_base].movement_rate_get(&base_velocity, &base_turn_rate);
			velocity->i = (slow_velocity.i - base_velocity.i) * fraction + base_velocity.i;
			velocity->j = (slow_velocity.j - base_velocity.j) * fraction + base_velocity.j;
			velocity->k = (slow_velocity.k - base_velocity.k) * fraction + base_velocity.k;
			*turn_rate = (slow_turn_rate - base_turn_rate) * fraction + base_turn_rate;
		}
		else if (channel_valid(&channels[_animation_channel_base]))
		{
			channels[_animation_channel_base].movement_rate_get(velocity, turn_rate);
		}
		else
		{
			*velocity = *g_real_math_zero_vector3d;
			*turn_rate = 0.0f;
		}
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
		*turn_rate = 0.0f;
	}
}

/* Reads the current position key and velocity per second. Returns true if all required clips exist.
   A clip without keys contributes zero. The last key gives zero velocity.
   Use the outputs only on success. A blend can write both even when it fails. */
// @retail 0x1cdcd0
bool s_animation_state::velocity_get(vector3f *position_out, vector3f *velocity)
{
	if (g_animation_transitions_enabled && channel_valid(&channels[_animation_channel_transition]))
	{
		return channels[_animation_channel_transition].velocity_get(position_out, velocity);
	}
	else if (g_animation_movement_blend_enabled && channel_valid(&channels[_animation_channel_slow_movement]) &&
		movement_blend >= k_movement_blend_full)
	{
		return channels[_animation_channel_slow_movement].velocity_get(position_out, velocity);
	}
	else if (g_animation_movement_blend_enabled && channel_valid(&channels[_animation_channel_slow_movement]) &&
		!(k_animation_epsilon >= movement_blend) && !(movement_blend >= k_movement_blend_full))
	{
		real fraction = blend_fraction_get();
		vector3f blend_velocity;
		vector3f blend_position;
		vector3f base_velocity;
		vector3f base_position;
		bool result = channels[_animation_channel_slow_movement].velocity_get(&blend_position, &blend_velocity);

		result &= channels[_animation_channel_base].velocity_get(&base_position, &base_velocity);
		position_out->i = (blend_position.i - base_position.i) * fraction + base_position.i;
		position_out->j = (blend_position.j - base_position.j) * fraction + base_position.j;
		position_out->k = (blend_position.k - base_position.k) * fraction + base_position.k;
		velocity->i = (blend_velocity.i - base_velocity.i) * fraction + base_velocity.i;
		velocity->j = (blend_velocity.j - base_velocity.j) * fraction + base_velocity.j;
		velocity->k = (blend_velocity.k - base_velocity.k) * fraction + base_velocity.k;
		return result;
	}
	return channels[_animation_channel_base].velocity_get(position_out, velocity);
}

// Returns the base animation ID for a set in the current mode, with index NONE on a miss.
// @retail 0x1cb970
c_animation_in_graph s_animation_state::animation_get(long set, long weapon_class, long weapon_type)
{
	c_animation_in_graph result;
	c_animation_in_graph animation_id;
	s_animation_names found;
	s_animation_names names;

	if (animation_lookup(&names, &found, current_mode, weapon_class, weapon_type, set, k_animation_lookup_no_flags, &animation_id))
	{
		result = animation_id;
	}
	return result;
}

// Advances the iterator and returns true for another marker pair for the current mode and weapon class,
// including wildcard matches. A marker gives a position and orientation on a model. The pair names
// a limb marker and the marker it should reach. Call animation_marker_pair_iterator_reset first.
// @retail 0x1cbce0
bool s_animation_state::pairs_iterate(s_graph_pair_iterator *iterator)
{
	s_graph_tag *graph = graph_get();
	iterator->mode = current_mode;
	iterator->weapon_class = current_weapon_class;
	return animation_graph_next_weapon_pair(graph, iterator);
}

/* Builds the node matrices and attaches one node to a new parent, mirroring it across the
   parent's XZ plane. The new parent must come first so its matrix is ready. */
// @retail 0x1cbd80
void s_animation_state::nodes_compute_mirrored(transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root, short mirrored_node_index, short mirror_parent_index)
{
	animation_graph_build_mirrored_pose(graph_get(), matrices, orientations, root, mirrored_node_index, mirror_parent_index);
}

// Returns the default overlay for the current mode and weapon, or none.
// @retail 0x1cc150
c_animation_in_graph s_animation_state::overlay_default_get()
{
	c_animation_in_graph animation_id = graph_get()->overlay_get(current_mode, current_weapon_class, current_weapon_type,
		_animation_overlay_default, NULL, NULL, NULL);

	return animation_id;
}

// Returns the overlay of a set for the current mode and weapon, or none.
// @retail 0x1cc260
c_animation_in_graph s_animation_state::overlay_get(long set)
{
	c_animation_in_graph animation_id = graph_get()->overlay_get(current_mode, current_weapon_class,
		current_weapon_type, set, NULL, NULL, NULL);

	return animation_id;
}

// Tells whether the current mode and weapon have any of the three overlays of acceleration_overlay_get.
// @retail 0x1cc0a0
bool s_animation_state::acceleration_overlay_exists()
{
	s_graph_tag *graph = graph_get();
	c_animation_in_graph animation_id = graph->overlay_get(current_mode, current_weapon_class, current_weapon_type,
		_animation_overlay_forward_acceleration, NULL, NULL, NULL);

	if (animation_id.index == NONE)
	{
		animation_id = graph->overlay_get(current_mode, current_weapon_class, current_weapon_type,
			_animation_overlay_sideways_acceleration, NULL, NULL, NULL);
		if (animation_id.index == NONE)
		{
			animation_id = graph->overlay_get(current_mode, current_weapon_class, current_weapon_type,
				_animation_overlay_vertical_acceleration, NULL, NULL, NULL);
		}
	}
	byte exists = animation_id.index != NONE;
	return exists;
}

// Returns the overlay for this axis of local acceleration in the current mode and weapon, or none.
// Signed, smoothed acceleration maps zero to 0.5. The rider skips poses near that midpoint.
// The vehicle uses the value as a frame ratio or, for an aiming screen, as yaw in radians.
// @retail 0x1cc1a0
c_animation_in_graph s_animation_state::acceleration_overlay_get(long axis)
{
	s_graph_tag *graph = graph_get();
	c_animation_in_graph animation_id;

	if (axis == _acceleration_axis_sideways)
		animation_id = graph->overlay_get(current_mode, current_weapon_class, current_weapon_type,
			_animation_overlay_sideways_acceleration, NULL, NULL, NULL);
	else if (axis == _acceleration_axis_forward)
		animation_id = graph->overlay_get(current_mode, current_weapon_class, current_weapon_type,
			_animation_overlay_forward_acceleration, NULL, NULL, NULL);
	else if (axis == _acceleration_axis_vertical)
		animation_id = graph->overlay_get(current_mode, current_weapon_class, current_weapon_type,
			_animation_overlay_vertical_acceleration, NULL, NULL, NULL);
	return animation_id;
}

// Returns true if the channel starts the set's overlay or a random variant requested by channel_flags.
// NONE and _string_id_current stand for the current weapon class or type.
// @retail 0x1cb520
bool s_animation_state::overlay_play_for_class(c_animation_channel *channel, dword channel_flags, long weapon_class,
	long weapon_type, long set)
{
	bool result = false;

	if (weapon_class == _string_id_current || weapon_class == NONE)
	{
		weapon_class = current_weapon_class;
	}
	if (weapon_type == _string_id_current || weapon_type == NONE)
	{
		weapon_type = current_weapon_type;
	}
	if (graph_tag_index != NONE)
	{
		c_animation_in_graph animation_id = graph_get()->overlay_get(current_mode, weapon_class, weapon_type, set, NULL, NULL, NULL);

		if (animation_id.index != NONE)
		{
			result = channel_start(channel, animation_id, set, NONE, NONE, _channel_source_overlay, channel_flags);
		}
	}
	return result;
}

/* Looks up the channel's clip after a mode or weapon change. Returns true if the channel keeps
   the clip or starts a replacement. A named clip's name serves as its set. A failed lookup
   or start clears the channel. Indexed clips, transitions and clips without a source kind
   also clear because they have no lookup here. An empty channel stays unchanged and returns false. */
// @retail 0x1cb230
bool s_animation_state::channel_refresh(c_animation_channel *channel, long weapon_class, long weapon_type)
{
	bool result = false;

	if (channel_valid(channel))
	{
		s_graph_tag *graph = graph_get();
		c_animation_in_graph old_animation_id = channel->animation_id;
		long set_id = channel->set_id;
		c_animation_in_graph animation_id;
		char source_kind;

		if (weapon_class == _string_id_current)
		{
			weapon_class = current_weapon_class;
		}
		if (weapon_type == _string_id_current)
		{
			weapon_type = current_weapon_type;
		}

		// Look up named clips as animation sets. Indexed clips and transitions have no refresh path.
		source_kind = channel->source_kind;
		switch (source_kind)
		{
		case _channel_source_animation:
			animation_id = graph->animation_get(current_mode, weapon_class, weapon_type, set_id, NULL, NULL, NULL);
			break;
		case _channel_source_overlay:
			animation_id = graph->overlay_get(current_mode, weapon_class, weapon_type, set_id, NULL, NULL, NULL);
			break;
		case _channel_source_suspension:
		{
			s_graph_suspension_animation *element = (s_graph_suspension_animation *)sorted_array_find_by_key(
				(s_sorted_array *)&graph->suspension_animation_count, set_id, sizeof(s_graph_suspension_animation));

			if (element)
			{
				animation_id = element->animation_id;
			}
			break;
		}
		case _channel_source_function:
		{
			s_graph_function_animation *element = (s_graph_function_animation *)sorted_array_find_by_key(
				(s_sorted_array *)&graph->function_animation_count, set_id, sizeof(s_graph_function_animation));

			if (element)
			{
				animation_id = element->animation_id;
			}
			break;
		}
		}

		// Keep the playback position if the clip and inherited graph indices still match.
		if (animation_id.index != NONE)
		{
			if (animation_id.graph_index == old_animation_id.graph_index && animation_id.index == old_animation_id.index)
			{
				result = true;
			}
			else
			{
				result = channel_start(channel, animation_id, set_id, NONE, NONE, source_kind, channel->flags);
			}
		}
		if (!result)
		{
			channel->clear();
		}
	}
	return result;
}

// Returns the set's overlay or none. A temporary channel tests playback without changing
// the current channels or choosing a random variant.
// @retail 0x1cb9d0
c_animation_in_graph s_animation_state::overlay_find_for_class(long weapon_class, long weapon_type, long set)
{
	c_animation_in_graph result;

	if (graph_tag_index != NONE)
	{
		c_animation_channel channel;

		if (overlay_play_for_class(&channel, k_channel_no_flags, weapon_class, weapon_type, set))
		{
			result = channel.animation_id;
		}
	}
	return result;
}

// Returns the set's overlay, then its base clip as a fallback, or index NONE.
// NONE and _string_id_current select the current weapon class or type.
// Only the base lookup allows a class override, and never for dual weapons.
// @retail 0x1cbad0
c_animation_in_graph s_animation_state::overlay_or_animation_get(long weapon_class, long set, long weapon_type)
{
	c_animation_in_graph animation_id;

	if (weapon_class == _string_id_current || weapon_class == NONE)
	{
		weapon_class = current_weapon_class;
	}
	if (weapon_type == _string_id_current || weapon_type == NONE)
	{
		weapon_type = current_weapon_type;
	}
	animation_id = overlay_find_for_class(weapon_class, weapon_type, set);
	if (animation_id.index == NONE)
	{
		animation_id = animation_get(set, weapon_class, weapon_type);
	}
	return animation_id;
}

// Returns the definition of a set's overlay, or else of its base animation, or null.
// @retail 0x1cba80
s_animation const *animation_find_weapon_set_entry(s_animation_state *state, long weapon_class, long weapon_type, long set)
{
	s_animation const *animation = NULL;
	c_animation_in_graph animation_id = animation_state_overlay_or_animation_get(state, weapon_class, set, weapon_type);

	if (animation_id.index != NONE)
	{
		animation = animation_graph_resolve_and_request(state->graph_get(), animation_id);
	}
	return animation;
}

enum
{
	k_hit_variant_count = 11,
	k_hit_side_count = 4
};

// These tables give the next hit variant or side to try when the graph has no clip for the current one.
// g_animation_index_fallback_table is read by hit variant and g_animation_side_fallback_table by side.
// A hit variant is the number of a reaction on one side, not one of the linked random variants.
// The struck node supplies the variant. Use 0 for an unspecified variant. The caller must supply
// a variant from 0 to 10 and a side from 0 to 3. Variant 10, for example, falls back to 9 and then 0.
// The cycle 0, 2, 1 requires a limit on tries.
short g_animation_index_fallback_table[k_hit_variant_count] =
{
	2, 0, 1, 1, 3, 0, 5, 1, 7, 0, 9
};
short const g_animation_side_fallback_table[k_hit_side_count] =
{
	_unit_hit_positive_angle, _unit_hit_back, _unit_hit_front, _unit_hit_negative_angle
};

// Finds a hit reaction and returns true if it starts on the channel.
// Optional outputs get the matched side and variant even if playback fails.
// A random clip choice leaves those indices unchanged.
// @retail 0x1cbb50
bool s_animation_state::channel_play_indexed(c_animation_channel *channel, long set, short hit_side,
	short hit_variant, short *found_hit_side, short *found_hit_variant)
{
	c_animation_in_graph animation_id;
	s_graph_tag *graph = graph_get();
	short first_hit_side = hit_side;
	short first_hit_variant = hit_variant;
	bool searching = true;
	long sides_tried = 0;

	// Restart at the requested variant for each side. Bound both searches in case a fallback cycles.
	while (searching && sides_tried < k_hit_side_count)
	{
		long variants_tried;

		sides_tried++;
		hit_variant = first_hit_variant;
		variants_tried = 0;
		do
		{
			long found_mode;
			long found_weapon_class;
			long found_weapon_type;

			if (variants_tried >= k_hit_variant_count)
			{
				break;
			}
			variants_tried++;
			animation_id = graph->animation_find(current_mode, current_weapon_class, current_weapon_type, set,
				hit_side, hit_variant,
				&found_mode, &found_weapon_class, &found_weapon_type);
			if (animation_id.index != NONE)
			{
				searching = false;
				break;
			}
			hit_variant = g_animation_index_fallback_table[hit_variant];
		}
		while (hit_variant != first_hit_variant);

		// Exhaust the fallback chain before trying a hit from another direction.
		if (animation_id.index == NONE)
		{
			hit_side = g_animation_side_fallback_table[hit_side];
			if (hit_side == first_hit_side)
			{
				return false;
			}
		}
	}

	// Soft flinches start two ticks late.
	if (animation_id.index != NONE)
	{
		dword channel_flags = k_channel_usual_flags;
		bool result;

		if (set == _animation_soft_flinch)
		{
			channel_flags = k_channel_usual_flags | k_channel_starts_late_flag;
		}
		result = channel_start(channel, animation_id, set, (char)hit_side, (char)hit_variant,
			_channel_source_indexed, channel_flags);
		if (found_hit_side)
		{
			*found_hit_side = hit_side;
		}
		if (found_hit_variant)
		{
			*found_hit_variant = hit_variant;
		}
		return result;
	}
	return false;
}

// Starts the hit reaction on the base channel and returns true on success.
// Only a successful start clears the other channels.
// @retail 0x1cbcb0
bool s_animation_state::play_indexed(long set, short hit_side, short hit_variant, short *found_hit_side,
	short *found_hit_variant)
{
	bool result = channel_play_indexed(&channels[_animation_channel_base], set, hit_side, hit_variant, found_hit_side,
		found_hit_variant);

	if (result)
	{
		secondary_channels_clear();
	}
	return result;
}

// Returns true if the base channel starts the clip or a requested random variant.
// Selecting the scripted set first can clear the channels and start a clip even on failure.
// Success clears both other channels.
// @retail 0x1ccae0
bool s_animation_state::play(c_animation_in_graph animation_id, dword channel_flags)
{
	bool result;

	animation_set(_string_id_current, _string_id_current, _string_id_current, _animation_scripted,
		k_animation_set_accepts_names_flag, k_channel_usual_flags);
	result = channel_play(&channels[_animation_channel_base], animation_id, channel_flags);
	if (result)
	{
		secondary_channels_clear();
	}
	return result;
}

// Each successful speed update closes a tenth of the gap to the target weight.
#define k_movement_blend_kept 0.9f
#define k_movement_blend_taken 0.1f

/* A rate of the base animation above this counts as 1. */
#define k_nearly_full_rate 0.9f

// Matches the base playback rate and slow stride weight to the supplied speed. Returns true if it sets both.
// Waiting for a transition event or a positive awake_ticks leaves both unchanged and returns false.
// Other failures clear the weight and leave the rate alone.
// @retail 0x1cd8a0
bool __stdcall animation_blend_by_speed(s_animation_state *state, long object_index, vector3f const *velocity)
{
	bool result = false;
	if ((object_index == NONE || !(OBJECT_DATUM_AT(object_index)->awake_ticks > 0)) &&
		!(state->transition_flags & k_transition_waits_for_event_flag))
	{
		// Both clips must be available and the base clip must have movement data.
		c_animation_channel *base_channel = &state->channels[_animation_channel_base];
		c_animation_channel *slow_channel;
		s_animation *animation;
		if (g_animation_movement_blend_enabled && channel_valid(base_channel) &&
			(animation = base_channel->animation_channel_get_clip()) != NULL &&
			animation->frame_info_type &&
			animation_channel_has_animation((slow_channel = &state->channels[_animation_channel_slow_movement])) &&
			slow_channel->animation_channel_get_clip() && slow_channel->animation_channel_get_clip()->frame_count > 0)
		{
			// Convert average movement per frame to speed at normal playback.
			// The motion routines read frame_info_type as an unsigned byte.
			s_animation_data clip_data;
			vector3f movement;
			real average_turn;
			c_animation_channel_data_get(base_channel, &clip_data);
			real object_speed = magnitude3d(velocity);
			animation_compute_average_movement((s_animation_motion_data *)&clip_data, &movement, &average_turn);
			real base_speed = magnitude3d(&movement) * k_animation_frames_per_second;
			real rate = 1.0f;
			c_animation_channel_data_get(slow_channel, &clip_data);
			animation_compute_average_movement((s_animation_motion_data *)&clip_data, &movement, &average_turn);
			real slow_speed = magnitude3d(&movement) * k_animation_frames_per_second;
			real slow_weight = 0.0f;

			// Only a slower partner gets a positive target weight.
			real speed_range = base_speed - slow_speed;
			if (speed_range > 0.0f)
			{
				real base_fraction = (object_speed - slow_speed) / speed_range;
				if (base_fraction < 0.0f)
					base_fraction = 0.0f;
				else if (base_fraction > 1.0f)
					base_fraction = 1.0f;

				// The rate runs from 1 at the base stride's speed to frame_count_ratio at the slow stride's.
				// At frame_count_ratio the base clip lasts as long as the slow clip does at rate 1.
				// The limits below can raise or lower that rate.
				real base_frames = (real)base_channel->animation_channel_get_clip()->frame_count;
				real frame_count_ratio = base_frames / (real)slow_channel->animation_channel_get_clip()->frame_count;
				rate = (1.0f - frame_count_ratio) * base_fraction + frame_count_ratio;
				slow_weight = 1.0f - base_fraction;
				if (slow_weight < 0.0f)
					slow_weight = 0.0f;
				else if (slow_weight > 1.0f)
					slow_weight = 1.0f;
				rate = PIN(rate, 0.0f, 1.0f);
			}

			// Smooth the weight over several ticks and snap near-normal playback to full rate.
			real smoothed_weight = state->movement_blend * k_movement_blend_kept;
			smoothed_weight += slow_weight * k_movement_blend_taken;
			state->movement_blend = smoothed_weight;
			if (rate > k_nearly_full_rate)
				rate = 1.0f;
			base_channel->rate = rate;
			result = true;
		}
		else
			state->movement_blend = 0.0f;
	}
	return result;
}
