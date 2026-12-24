// @flags /O2 /arch:SSE /Gr
/* The animation state of an object: three channels that play animations of one graph. Channel 0 plays the
   base animation, channel 1 a second one that is blended with it by movement speed, and channel 2 the
   transition that leads into the base animation. The functions here find animations by mode, weapon class,
   weapon type and set, start and advance the channels, and sample the pose and the movement. */
#include "orientations_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "animation_playback_sampling.h"
#include "animation_cache.h"
#include "animation_state.h"
#include "quaternion_and_segment_math.h"
#include <math.h>
#include <string.h>

/* an entry of the graph's weapons block, sorted by name: the class that a weapon type belongs to */
struct s_graph_name_entry
{
	long name;
	long weapon_class;
};

#define PIN(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

void animation_graph_sample_frame(s_graph_tag *graph, c_animation_in_graph animation_id, long node_count, real frame, real weight,
	s_graph_inheritance *inheritance, dword const *node_mask, real_quaternion_transform *transforms, bool interpolate);
matrix3x3 *matrix3x3_from_quaternion(matrix3x3 *out, quaternionf const *q);
void animation_graph_build_node_matrices(s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root);

/* the blend counters (animation_blend_counter.cpp) */
struct s_blend_counter;
void animation_blend_counter_set(s_blend_counter *p, char flag, real x);
real animation_blend_seconds_remaining(s_blend_counter const *p);
void animation_blend_node_orientations(s_blend_counter const *p, long count, dword const *mask, s_blend_orientation const *targets,
	s_blend_orientation *orientations);

bool g_animation_movement_blend_enabled = true;
bool g_animation_transitions_enabled = true;

inline bool channel_valid(c_animation_channel const *channel)
{
	return channel->graph_tag_index != NONE && channel->animation_id.index != NONE;
}

// @retail 0x1cafc0
void s_animation_state::reset()
{
	long i;

	for (i = 0; i < 3; i++)
	{
		channels[i].reset();
	}
	flags = 0;
	transition_flags = 0;
	graph_tag_index = NONE;
	pose_blend.count = 0;
	pose_blend.current_tick = 0;
	pose_blend.state_bits = 0;
	unknown60.count = 0;
	unknown60.current_tick = 0;
	unknown60.state_bits = 0;
	active_stance = NONE;
	current_set = NONE;
	current_weapon_class = NONE;
	current_weapon_type = NONE;
	movement_blend = 0.0f;
}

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
	c_animation_channel *channel = &channels[3];
	long i = 3;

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
s_graph_entry *s_animation_state::entry_get(long index)
{
	if (index == NONE)
	{
		return NULL;
	}
	return &graph_get()->entries[index];
}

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

// @retail 0x1cc2d0
s_graph_tag *s_animation_state::graph_get()
{
	return graph_tag_get(graph_tag_index);
}

/* Lets only the channel with the greater share of the blend send events: bits 7, 8 and 9 of a channel's flags
   hold back its frame events, sounds and effects. Between 0.45 and 0.55 nothing changes, so the two do not
   take turns. Bit 5 of the state's flags is set while channel 1 leads. */
// @retail 0x1cb680
void s_animation_state::update_blend_flags()
{
 dword flags0 = channels[0].flags;
 dword flags1 = channels[1].flags;
 if (!g_animation_movement_blend_enabled || !channel_valid(&channels[1]) || 0.45f > movement_blend)
 {
  flags &= ~0x20;
  long leading_graph_index = channels[0].graph_tag_index;
  flags0 &= ~0x380;
  flags1 |= 0x380;
  if (leading_graph_index == NONE)
   goto store_second_flags;
 }
 else if (movement_blend > 0.55f)
 {
  long trailing_graph_index = channels[0].graph_tag_index;
  flags |= 0x20;
  flags0 |= 0x380;
  flags1 &= ~0x380;
  if (trailing_graph_index == NONE)
   goto store_second_flags;
 }
 else
  return;
 if (channels[0].animation_id.index != NONE)
  channels[0].flags = (word)flags0;
store_second_flags:
 if (channel_valid(&channels[1]))
  channels[1].flags = (word)flags1;
}

// @retail 0x1ccba0
void s_animation_state::channels_clear()
{
	long i;

	for (i = 0; i < 3; i++)
	{
		channels[i].clear();
	}
}

// @retail 0x1ccc50
void s_animation_state::secondary_channels_clear()
{
	long i;

	for (i = 1; i < 3; i++)
	{
		channels[i].clear();
	}
}

/* Returns the animation that shows: the transition, else the movement blend's second animation once it has
   all the weight, else the base animation. */
// @retail 0x1cd510
c_animation_in_graph s_animation_state::current_animation_get()
{
	c_animation_in_graph none;

	if (g_animation_transitions_enabled && channel_valid(&channels[2]))
	{
		none = channels[2].animation_id;
	}
	else if (g_animation_movement_blend_enabled && channel_valid(&channels[1]) && movement_blend >= 0.9999f)
	{
		none = channels[1].animation_id;
	}
	else if (channel_valid(&channels[0]))
	{
		none = channels[0].animation_id;
	}
	return none;
}

// Turns the blend weight into a fraction from 0 to 1 that reaches both ends exactly.
PRIVATE __forceinline real blend_fraction(real blend)
{
	real fraction = PIN(blend + 0.0001f, 0.0f, 0.9999f) * 1.0002f;

	return PIN(fraction, 0.0f, 1.0f);
}

// @retail 0x1cdf00
real s_animation_state::blend_fraction_get()
{
	return blend_fraction(movement_blend);
}

/* Fills in the names to look an animation up by. The name 0x7000101 stands for the state's current one and
   0x7000001 for the default: mode 0x6000086, weapon class 0x7000083, weapon type 0x30000d9 (which also stands
   for any name in the graph) and set 0x400000c. A weapon type that the graph lists with a class of its own
   replaces the class, unless that is 0x400054b. */
// @retail 0x1cc2f0
void s_animation_state::names_resolve(s_animation_names *names, long mode, long weapon_class, long weapon_type, long set)
{
	s_graph_name_entry *entry;
	long resolved_weapon_class;

	names->mode = mode;
	names->weapon_class = weapon_class;
	names->weapon_type = weapon_type;
	names->set = set;
	if (mode == 0x7000101)
	{
		names->mode = active_stance;
		if (names->mode == NONE)
		{
			names->mode = 0x6000086;
		}
	}
	if (names->mode == 0x7000001)
	{
		names->mode = 0x6000086;
	}
	if (weapon_class == 0x7000101)
	{
		names->weapon_class = current_weapon_class;
	}
	if (names->weapon_class == 0x7000001 || names->weapon_class == NONE)
	{
		names->weapon_class = 0x7000083;
	}
	if (weapon_type == 0x7000101)
	{
		names->weapon_type = current_weapon_type;
	}
	if (names->weapon_type == 0x7000001 || names->weapon_type == NONE)
	{
		names->weapon_type = 0x30000d9;
	}
	resolved_weapon_class = names->weapon_class;
	entry = (s_graph_name_entry *)sorted_array_find_by_key((s_sorted_array *)&((s_graph_tag *)g_tag_instances[graph_tag_index & 0xffff].bytes)->weapons, names->weapon_type, sizeof(s_graph_name_entry));
	if (entry && entry->weapon_class != NONE && entry->weapon_class != 0x30000d9 && resolved_weapon_class != 0x400054b)
	{
		resolved_weapon_class = entry->weapon_class;
	}
	names->weapon_class = resolved_weapon_class;
	if (set == 0x7000101)
	{
		names->set = current_set;
		if (names->set == NONE)
		{
			names->set = 0x400000c;
		}
	}
	if (names->set == 0x7000001)
	{
		names->set = 0x400000c;
	}
}

// Requests the resources of an animation of the state's graph.
// @retail 0x1ce1e0
void s_animation_state::animation_touch(c_animation_in_graph animation_id)
{
	if (graph_tag_index != NONE)
	{
		animation_graph_request_variants(graph_tag_get(graph_tag_index), animation_id);
	}
}

// Moves a channel to a time in seconds; an animation has 30 frames a second.
// @retail 0x1ccb80
void animation_channel_set_time(c_animation_channel *channel, real seconds)
{
	if (channel_valid(channel))
	{
		channel->set_frame_position(seconds * 30.0f);
	}
}

// Maps the nodes of a render model to those of the graph.
// @retail 0x1cbdb0
bool s_animation_state::node_map_build(long render_model_tag_index, long *node_count, long *node_map)
{
	return animation_graph_map_model_nodes(render_model_tag_index, graph_tag_get(graph_tag_index), node_count, node_map);
}

// Advances a channel unless bit 0 of the state's flags holds it. False if the channel has no animation.
// @retail 0x1cb5b0
bool s_animation_state::channel_update(c_animation_channel *channel, animation_event_callback callback, long user)
{
	bool result = false;

	if (graph_tag_index != NONE && channel_valid(channel))
	{
		if (!(flags & 1))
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
		result = (real)channel->animation_channel_get_clip()->frame_count * (1.0f / 30.0f);
	}
	return result;
}

/* Picks one of the linked variants of an animation at random. Bit 1 of the state's flags selects the
   deterministic random seed. */
// @retail 0x1cb3b0
c_animation_in_graph s_animation_state::variant_get(c_animation_in_graph animation_id)
{
	c_animation_in_graph result = animation_id;

	if (result.index != NONE)
	{
		s_graph_tag *graph = graph_tag_get(graph_tag_index);

		if (graph)
		{
			result = *animation_graph_choose_variant(graph, &animation_id, result, (bool)(((dword)(short)flags >> 1) & 1));
		}
	}
	return result;
}

/* Starts an animation on a channel. The unknown parameters are the set, the item index, the animation
   index and the kind of source (0 a base animation, 1 an overlay, 2 one found by index, 3 a transition),
   which channel_refresh uses to look the animation up again. Bits of channel_flags: 0 play, 1 loop, 2
   start at the first frame, 3 play at the normal rate, 4 pick a variant, 5 pick another at each loop, 7 to
   9 hold back events, 15 wait two ticks first. */
// @retail 0x1cb410
inline bool s_animation_state::channel_start(c_animation_channel *channel, c_animation_in_graph animation_id, long unknown08,
	char unknown0c, char unknown0d, char unknown0e, dword channel_flags)
{
	bool result = false;

	if (has_graph())
	{
		if (channel_flags & 0x10)
		{
			animation_id = variant_get(animation_id);
		}
		long state_graph_index = graph_tag_index;
		if (channel->set(state_graph_index, channel_flags, animation_id, unknown08, unknown0c, unknown0d, unknown0e))
		{
			if (channel_flags & 4)
			{
				channel->set_frame_position(0.0f);
			}
			if (channel_flags & 8)
			{
				channel->rate = 1.0f;
			}
			result = true;
		}
	}
	return result;
}

/* Moves the root node by the transition's offset in proportion to how far the transition has played, so
   that it ends where the base animation starts. */
// @retail 0x1ce110
void s_animation_state::translation_apply(s_animation_node_orientation *orientation, real scale)
{
	if (transition_flags & 2)
	{
		c_animation_channel *channel = &channels[2];

		if (channel_valid(channel))
		{
			real fraction = channel->get_frame_ratio() * scale;

			point3f *translation = &orientation->translation;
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

// Requests the resources of the animations of a mode, weapon class and weapon type.
// @retail 0x1ce180
void s_animation_state::resources_request(long mode, long weapon_class, long weapon_type, bool urgent, bool other)
{
	if (graph_tag_index != NONE)
	{
		s_animation_names names;

		names_resolve(&names, mode, weapon_class, weapon_type, 0x7000101);
		animation_graph_request_weapon_resources(graph_tag_get(graph_tag_index), names.mode, names.weapon_class, names.weapon_type, urgent, other);
	}
}

/* Drops the transition and the pose blend and puts the other channels on their last frame, where they stay
   (bit 0 of status_flags stops a channel). */
// @retail 0x1cdf50
void s_animation_state::channels_finish()
{
	channels[2].clear();
	if (channel_valid(&channels[0]))
	{
		channels[0].set_frame_last();
	}
	if (channel_valid(&channels[1]))
	{
		channels[1].set_frame_last();
	}
	pose_blend.count = 0;
	pose_blend.current_tick = 0;
	pose_blend.state_bits = 0;
	if (channel_valid(&channels[2]) && (channels[2].flags & 1))
	{
		channels[2].status_flags |= 1;
	}
	if (channel_valid(&channels[0]) && (channels[0].flags & 1))
	{
		channels[0].status_flags |= 1;
	}
	c_animation_channel *blend_channel = &channels[1];
	if (channel_valid(blend_channel) && (blend_channel->flags & 1))
	{
		blend_channel->status_flags |= 1;
	}
}

/* Tells whether the state's graph has a mode and requests the mode's resources if so. data is the
   s_animation_state. */
// @retail 0x1cb920
bool animation_can_request_mode(void *data, long mode)
{
	s_animation_state *state = (s_animation_state *)data;
	bool result = false;

	if (state->graph_tag_index != NONE)
	{
		bool found = sorted_array_find_by_key((s_sorted_array *)&state->graph_get()->mode_count, mode, 0x14) != NULL;

		if (found)
		{
			state->resources_request(mode, 0x7000101, 0x7000101, true, false);
		}
		result = found;
	}
	return result;
}

#define DEFAULT_WEAPON_NAME 0x30000d9

/* Requests the resources of a mode, weapon class and weapon type and of the names that stand in for them,
   in the graph and the graphs it inherits from (animation_graph_lookups.cpp). */
void graph_resources_request(s_graph_tag *graph, long mode, long weapon_class, long weapon_type, bool urgent,
	bool other);

/* Looks an animation up by its resolved names and requests its resources. found gets the names it was
   found under. With bit 1 of lookup_flags it tries the default set next. With bit 2 it then settles for a
   mode that has the weapon type, or a stand-in for it, and succeeds without an animation. The names are
   copied to locals first to match the original's code. */
// @retail 0x1cc3f0
bool s_animation_state::animation_lookup(s_animation_names *names, s_animation_names *found, long mode, long weapon_class,
	long weapon_type, long set, long lookup_flags, c_animation_in_graph *result)
{
	s_graph_tag *graph = graph_get();
	bool success = false;

	names_resolve(names, mode, weapon_class, weapon_type, set);
	*found = *names;

	long resolved_weapon_type = names->weapon_type;
	long resolved_weapon_class = names->weapon_class;
	long resolved_mode = names->mode;
	long resolved_set = names->set;

	*result = graph->animation_get(resolved_mode, resolved_weapon_class, resolved_weapon_type, resolved_set,
		&found->mode, &found->weapon_class, &found->weapon_type);
	if (result->index != NONE)
	{
		success = true;
	}
	else
	{
		if (lookup_flags & 2)
		{
			*result = graph->animation_get(names->mode, names->weapon_class, names->weapon_type, 0x400000c,
				&found->mode, &found->weapon_class, &found->weapon_type);
			if (result->index != NONE)
			{
				found->set = 0x400000c;
				success = true;
			}
		}
		if (result->index == NONE && (lookup_flags & 4))
		{
			long names_weapon_type = names->weapon_type;
			long names_weapon_class = names->weapon_class;
			long names_mode = names->mode;

			if (animation_graph_find_weapon_type(graph, names_mode, names_weapon_class, names_weapon_type))
			{
				success = true;
			}
			else if (animation_graph_find_weapon_type(graph, names_mode, names_weapon_class, DEFAULT_WEAPON_NAME))
			{
				success = true;
				found->weapon_type = DEFAULT_WEAPON_NAME;
			}
			else if (animation_graph_find_weapon_type(graph, names_mode, DEFAULT_WEAPON_NAME, names_weapon_type))
			{
				success = true;
				found->weapon_class = DEFAULT_WEAPON_NAME;
			}
			else if (animation_graph_find_weapon_type(graph, names_mode, DEFAULT_WEAPON_NAME, DEFAULT_WEAPON_NAME))
			{
				success = true;
				found->weapon_class = DEFAULT_WEAPON_NAME;
				found->weapon_type = DEFAULT_WEAPON_NAME;
			}
			else if (animation_graph_find_weapon_type(graph, DEFAULT_WEAPON_NAME, DEFAULT_WEAPON_NAME, DEFAULT_WEAPON_NAME))
			{
				success = true;
				found->mode = DEFAULT_WEAPON_NAME;
				found->weapon_class = DEFAULT_WEAPON_NAME;
				found->weapon_type = DEFAULT_WEAPON_NAME;
			}
		}
	}
	if (success)
	{
		graph_resources_request(graph, found->mode, found->weapon_class, found->weapon_type, true, false);
	}
	return success;
}

/* a set and the set that holds the animations its movement is blended with */
struct s_transition_set
{
	long set;
	long transition_set;
};

/* the four sets of moving in a direction */
s_transition_set g_animation_blend_set_table[4] =
{
	{ 0xa000014, 0xa000521 },
	{ 0x9000015, 0x9000522 },
	{ 0x9000016, 0x9000523 },
	{ 0xa000017, 0xa000524 },
};

PRIVATE __forceinline long transition_set_get(long set)
{
	long i;

	for (i = 0; i < 4; i++)
	{
		if (set == g_animation_blend_set_table[i].set)
		{
			return g_animation_blend_set_table[i].transition_set;
		}
	}
	return NONE;
}

/* Finds the animation that a moving set is blended with by speed. transition_set gets its set, or NONE if
   there is none. */
// @retail 0x1cccd0
c_animation_in_graph s_animation_state::transition_lookup(long set, long mode, long weapon_class, long weapon_type,
	long *transition_set)
{
	c_animation_in_graph animation_id;
	long found_set = transition_set_get(set);

	*transition_set = NONE;
	if (g_animation_movement_blend_enabled && found_set != NONE)
	{
		s_animation_names found;
		s_animation_names names;

		if (animation_lookup(&names, &found, mode, weapon_class, weapon_type, found_set, 0, &animation_id))
		{
			*transition_set = found_set;
		}
		else
		{
			animation_id.graph_index = NONE;
			animation_id.index = NONE;
		}
	}
	return animation_id;
}

// Returns the type of frame event that marks where a transition of a kind (1 to 4) may start.
PRIVATE inline long transition_event_type(long kind)
{
	long type = 5;

	if (kind == 1)
	{
		type = 5;
	}
	else if (kind == 2)
	{
		type = 6;
	}
	else if (kind == 3)
	{
		type = 7;
	}
	else if (kind == 4)
	{
		type = 8;
	}
	return type;
}

// Returns the frame of the next event of a type after a frame, or NONE.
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

/* Finds the transition from the current names to a mode and set. One that is tied to a frame event is
   taken when the base animation is at the event's frame or up to two frames before it, ahead of the
   ordinary one. If there are only tied ones and none is due, returns none and sets blend: the caller can
   wait. */
// @retail 0x1ccda0
c_animation_in_graph s_animation_state::transition_find(long mode, long set, bool *blend)
{
	c_animation_in_graph result;

	*blend = false;
	if (g_animation_transitions_enabled)
	{
		long name = current_set;
		real fraction = blend_fraction(movement_blend);

		if (g_animation_movement_blend_enabled && channel_valid(&channels[1]) && fraction > 0.55f)
		{
			long transition_set = transition_set_get(name);

			if (transition_set != NONE)
			{
				name = transition_set;
			}
		}
		c_animation_in_graph transition = graph_get()->transition_find(active_stance, current_weapon_class, current_weapon_type, name, NONE, NONE, mode, set,
			NONE, NONE, 0);
		c_animation_in_graph event_transition;
		s_animation const *animation = channels[0].animation_channel_get_clip();
		bool found = false;

		if (animation)
		{
			long frame = real_truncate(channels[0].frame_position);
			long kind;

			for (kind = 1; kind <= 4; kind++)
			{
				c_animation_in_graph id = graph_get()->transition_find(active_stance, current_weapon_class, current_weapon_type, current_set, NONE, NONE,
					mode, set, NONE, NONE, (char)kind);

				if (id.index != NONE)
				{
					long type = transition_event_type(kind);
					long event_frame = animation_find_next_event_frame(animation, type, NONE);

					while (event_frame != NONE && event_transition.index == NONE)
					{
						long delta = frame - event_frame;

						found = true;
						if (delta < 1 && delta > -3)
						{
							event_transition = id;
						}
						else
						{
							event_frame = animation_event_next(animation, type, event_frame);
						}
					}
				}
			}
		}
		if (transition.index != NONE && event_transition.index == NONE)
			result = transition;
		else if (event_transition.index != NONE)
			result = event_transition;
		else
			*blend = found;
	}
	return result;
}

struct s_index_pair;
bool animation_channel_has_animation(s_index_pair const *pair);
bool animation_channel_is_stopped(c_animation_channel const *channel);

// Lets a stopped channel play on.
PRIVATE inline void channel_loop_clear(c_animation_channel *channel)
{
	if (channel_valid(channel) && (channel->flags & 1))
	{
		channel->status_flags &= ~1;
	}
}

/* Changes the base animation to the one for the names, with a transition and a movement blend where the
   graph has them. Bits of state_flags: 1 and 2 as in animation_lookup, where 2 also lets the change
   succeed without an animation; 3 look up only; 4 clear the channels first; 5 keep the relative position
   of the old animation, 6 the same counted from the end; 8 no movement blend; 9 no transition; 10 wait for
   the frame at which a transition may start. While it waits, bit 0 of transition_flags is set and nothing
   is started. */
// @retail 0x1cd070
bool s_animation_state::animation_set(long mode, long weapon_class, long weapon_type, long set, long state_flags, long channel_flags)
{
	bool result = false;
	s_animation_names names;
	s_animation_names found;
	c_animation_in_graph animation_id;

	names.mode = mode;
	names.weapon_class = weapon_class;
	names.weapon_type = weapon_type;
	names.set = set;
	bool loops = true;
	if (channel_valid(&channels[0]))
	{
		loops = !TEST_FIELD_BIT(animation_graph_resolve_and_request(graph_tag_get(channels[0].graph_tag_index), channels[0].animation_id)->disables_blend_out);
	}
	if (state_flags & 0x10)
	{
		channels_clear();
	}
	transition_flags &= ~1;
	if (animation_lookup(&names, &found, mode, weapon_class, weapon_type, set, state_flags, &animation_id) &&
		animation_id.index != NONE && !(state_flags & 8))
	{
		c_animation_in_graph transition_id;
		bool blend = false;
		real fraction;
		long transition_set;

		if (!(state_flags & 0x200))
		{
			transition_id = transition_find(names.mode, names.set, &blend);
			blend &= !(flags & 1);
			blend &= (((dword)state_flags >> 10) & (channel_valid(&channels[0]) && !animation_channel_is_stopped(&channels[0]))) & 1;
		}
		if (blend)
		{
			transition_flags |= 1;
		}
		else
		{
			transition_flags &= ~1;
		}
		bool admitted = transition_id.index != NONE || !blend;
		if (admitted)
		{
			fraction = 0.0f;
			if (((state_flags & 0x20) || (state_flags & 0x40)) && channel_valid(&channels[0]))
			{
				real frame_count = (real)channels[0].animation_channel_get_clip()->frame_count - 0.0001f;
				real frame_position = channels[0].frame_position;

				if (frame_count > 0.0f)
				{
					frame_position = PIN(frame_position, 0.0f, frame_count);
					fraction = frame_position / frame_count;
					if (state_flags & 0x40)
					{
						fraction = 1.0f - fraction;
					}
					fraction = PIN(fraction, 0.0f, 1.0f);
				}
			}
			c_animation_in_graph blend_id;
			transition_set = NONE;
			if (!(state_flags & 0x100))
			{
				blend_id = transition_lookup(names.set, names.mode, names.weapon_class, names.weapon_type, &transition_set);
			}
			channels_clear();
			if (channel_start(&channels[0], animation_id, found.set, NONE, NONE, 0, channel_flags))
			{
				bool unflagged;

				result = true;
				unflagged = channels[0].is_unflagged0() & loops;
				if (transition_id.index != NONE)
				{
					if (channel_start(&channels[2], transition_id, names.set, NONE, NONE, 3, 0x15))
					{
						if (channels[0].flags & 1)
						{
							channels[0].status_flags |= 1;
						}
						unflagged &= channels[2].is_unflagged0();
						if (unflagged)
						{
							transition_offset_compute();
						}
					}
				}
				if (!animation_channel_has_animation((s_index_pair const *)&channels[2]))
				{
					if (((state_flags & 0x20) || (state_flags & 0x40)) && fraction > 0.0f)
					{
						channels[0].set_frame_position(((real)channels[0].animation_channel_get_clip()->frame_count - 0.0001f) * fraction);
					}
				}
				if (!unflagged)
				{
					flags |= 0x10;
				}
				else
				{
					flags &= ~0x10;
				}
				if (blend_id.index != NONE)
				{
					if (channel_start(&channels[1], blend_id, transition_set, NONE, NONE, 0, 0x3c0))
					{
						movement_blend = 0.0f;
					}
				}
			}
		}
	}
	if (!result)
	{
		if (state_flags & 4)
		{
			result = true;
		}
	}
	else
	{
		flags &= ~1;
	}
	if (result)
	{
		bool mode_changed = stored_names.mode != names.mode;
		bool class_changed = stored_names.weapon_class != names.weapon_class;
		bool type_changed = stored_names.weapon_type != names.weapon_type;

		stored_names = names;
		if (mode_changed || class_changed || type_changed)
		{
			if (graph_tag_index != NONE && !(flags & 1))
			{
				resources_request(stored_names.mode, stored_names.weapon_class, stored_names.weapon_type, true, true);
			}
			if (!channel_valid(&channels[2]))
			{
				channel_loop_clear(&channels[2]);
				if (!channel_valid(&channels[2]))
				{
					channel_loop_clear(&channels[0]);
					channel_loop_clear(&channels[1]);
				}
			}
		}
	}
	return result;
}

bool animation_graph_fits_model(long graph_tag_index, long model_tag_index);

/* Sets the state up for a graph and starts its default animation. Fails if the graph does not fit the model
   (NONE skips that test). flag selects the deterministic random seed for variants. */
// @retail 0x1cb0d0
bool s_animation_state::initialize(long graph_tag_index, long model_tag_index, bool flag)
{
	bool result = false;
	if (model_tag_index == NONE || animation_graph_fits_model(graph_tag_index, model_tag_index))
	{
		if (flag)
		{
			flags |= 2;
		}
		else
		{
			flags &= ~2;
		}
		active_stance = NONE;
		current_set = NONE;
		current_weapon_class = NONE;
		current_weapon_type = NONE;
		this->graph_tag_index = graph_tag_index;
		for (long i = 0; i < 3; i++)
		{
			channels[i].clear();
		}
		animation_set(0x7000001, 0x7000001, 0x7000001, 0x7000001, 0x317, 0x3f);
		s_animation_bits *bits = &pose_blend;
		bits->count = 0;
		bits->current_tick = 0;
		bits->state_bits = 0;
		bits->curve_type = 1;
		unknown60.count = 0;
		unknown60.current_tick = 0;
		unknown60.state_bits = 0;
		transition_flags = 0;
		movement_blend = 0.0f;
		result = true;
	}
	return result;
}

extern real_quaternion_transform *g_real_math_identity_transform;

/* Gets the transform of the root node in an animation at a time in seconds. At time zero the graph's stored
   first frame serves if there is one. */
// @retail 0x1cbec0
void s_animation_state::animation_transform_get(c_animation_in_graph animation_id, real seconds,
	real_quaternion_transform *transform)
{
	real frame = seconds * 30.0f;

	if (fabs(frame) < 0.0001f && animation_graph_get_initial_transform(graph_get(), animation_id, transform))
	{
		return;
	}
	s_graph_tag *graph = graph_get();
#pragma inline_depth(0)
	animation_graph_sample_frame(graph, animation_id, 1, frame, 1.0f, inheritance_get(animation_id), NULL, transform, true);
#pragma inline_depth()
}

// Gets the same root transform as a matrix, with a scale of 1.
// @retail 0x1cbf50
void s_animation_state::animation_matrix_get(c_animation_in_graph animation_id, real seconds, long unused,
	transform4x3f *matrix)
{
	// Written this way to match the original's code.
	long const *unused_reference = &unused;
	__declspec(align(16)) real_quaternion_transform transform = *g_real_math_identity_transform;

	animation_transform_get(animation_id, seconds, &transform);
	matrix3x3_from_quaternion(&matrix->rotation, &transform.rotation);
	matrix->position.x = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.z = 0.0f;
	matrix->scale = 1.0f;
	matrix->position = transform.position;
}

/* Measures the root node's velocity in units a second, over the frame that ends at the time (at least one
   frame into the animation). */
// @retail 0x1cbfd0
void s_animation_state::animation_velocity_get(c_animation_in_graph animation_id, real seconds, real rate, long unused,
	vector3f *velocity)
{
	// Written this way to match the original's code.
	long const *unused_reference = &unused;
	__declspec(align(16)) real_quaternion_transform previous;
	__declspec(align(16)) real_quaternion_transform current;
	real scale;

	if (!(seconds > 1.0f / 30.0f))
	{
		seconds = 1.0f / 30.0f;
	}
	previous = *g_real_math_identity_transform;
	current = *g_real_math_identity_transform;
	animation_transform_get(animation_id, seconds - 1.0f / 30.0f, &previous);
	animation_transform_get(animation_id, seconds, &current);
	scale = rate * 30.0f;
	velocity->i = (current.position.x - previous.position.x) * scale;
	velocity->j = (current.position.y - previous.position.y) * scale;
	velocity->k = (current.position.z - previous.position.z) * scale;
}

/* Measures how far the root node at the end of the transition is from where the base animation starts, for
   translation_apply. Bit 1 of transition_flags tells that there is an offset. */
// @retail 0x1ce010
void s_animation_state::transition_offset_compute()
{
	transition_offset = *g_real_math_zero_vector3d;
	transition_flags &= ~2;
	if (channel_valid(&channels[2]) && channel_valid(&channels[0]) && channels[2].is_unflagged6())
	{
		__declspec(align(16)) real_quaternion_transform transition = *g_real_math_identity_transform;
		__declspec(align(16)) real_quaternion_transform current = *g_real_math_identity_transform;

		c_animation_in_graph animation_id = channels[2].animation_id;
		animation_transform_get(animation_id, channels[2].get_duration(), &transition);
		animation_id = channels[0].animation_id;
		animation_transform_get(animation_id, 0.0f, &current);
		vector3d_from_points3d(&transition.position, &current.position, &transition_offset);
		transition_flags |= 2;
	}
}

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

// Moves the node orientations toward their targets as far as the pose blend has come.
// @retail 0x1cc2b0
void s_animation_state::orientations_blend(s_blend_orientation const *targets, short count, dword const *mask,
	s_blend_orientation *orientations)
{
	animation_blend_node_orientations((s_blend_counter const *)&pose_blend, count, mask, targets, orientations);
}

/* Copies the target node orientations as the pose to blend from and starts a blend of the given seconds,
   unless a longer one is still running. */
// @retail 0x1cb5f0
bool animation_state_begin_pose_blend(s_animation_state *state, real seconds, long node_count, s_blend_orientation *orientations,
	s_blend_orientation const *targets)
{
	bool result = false;

	if (node_count > 0 && seconds > 0.0f)
	{
		s_animation_bits *counter = &state->pose_blend;

		if (counter->count == 0 || (counter->state_bits & 2) || seconds >= animation_blend_seconds_remaining((s_blend_counter const *)counter))
		{
			counter->count = 0;
			counter->current_tick = 0;
			counter->state_bits = 0;
			memcpy(orientations, targets, node_count * 0x20);
			animation_blend_counter_set((s_blend_counter *)counter, true, seconds);
			result = true;
		}
	}
	return result;
}

// Tells whether the channel's animation may blend out at its end; true without an animation.
inline bool channel_is_unflagged1(c_animation_channel const *channel)
{
	bool result = true;

	if (channel_valid(channel))
	{
		result = !TEST_FIELD_BIT(channel->animation_channel_get_clip()->disables_blend_out);
	}
	return result;
}

/* Advances the channels by a tick. A transition that ends is replaced by the base animation, which was held
   until then, with a pose blend of 0.267 seconds. Channel 1 is moved to the same relative position as channel
   0, so that their steps match. False if the state has no graph. */
// @retail 0x1cb710
bool s_animation_state::update(animation_event_callback callback, long user, long node_count,
	s_blend_orientation *orientations, s_blend_orientation const *targets)
{
	bool result = true;
	c_animation_channel *channel = channels;
	long i;

	for (i = 0; result; i++, channel++)
	{
		if (i >= 3)
			break;
		if (channel_valid(channel))
		{
			result &= channel_update(channel, callback, user);
		}
	}
	if (channel_valid(&channels[2]) && (channels[2].status_flags & 0xa))
	{
		if (channel_is_unflagged1(&channels[2]))
		{
			animation_state_begin_pose_blend(this, 0.267f, node_count, orientations, targets);
		}
		channels[2].clear();
		if (channel_valid(&channels[0]) && (channels[0].flags & 1))
		{
			channels[0].status_flags &= ~1;
		}
	}
	update_blend_flags();
	if (g_animation_movement_blend_enabled && channel_valid(&channels[1]))
	{
		s_animation *animation = channels[0].animation_channel_get_clip();
		real ratio = 0.0f;

		if (animation->frame_count > 0)
		{
			ratio = channels[0].frame_position / (real)animation->frame_count;
			ratio = PIN(ratio, 0.0f, 1.0f);
		}
		c_animation_channel_advance(&channels[1], (real)channels[1].animation_channel_get_clip()->frame_count * ratio, this,
			callback, user);
	}
	return result;
}

// Starts a given animation on a channel. No names are kept with it, so channel_refresh clears the channel.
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

// @retail 0x1cb4c0
bool s_animation_state::channel_play_named(c_animation_channel *channel, long name, dword channel_flags)
{
	bool result = false;

	if (graph_tag_index != NONE)
	{
		c_animation_in_graph animation_id = graph_get()->animation_by_name(name);

		if (animation_id.index != NONE)
		{
			result = channel_start(channel, animation_id, name, NONE, NONE, 0, channel_flags);
		}
	}
	return result;
}

bool animation_blend_counter_advance(s_blend_counter *p);

// Advances the blend counters by a tick and resets the pose blend when it ends. True while one of them runs.
// @retail 0x1cd4e0
bool s_animation_state::blend_counters_update()
{
	bool result = animation_blend_counter_advance((s_blend_counter *)&pose_blend);

	if (pose_blend.state_bits & 2)
	{
		s_animation_bits *bits = &pose_blend;

		bits->count = 0;
		bits->current_tick = 0;
		bits->state_bits = 0;
	}
	result |= animation_blend_counter_advance((s_blend_counter *)&unknown60);
	return result;
}

/* Samples the pose of the channels in use into the transforms: the transition alone, or the base animation
   and the one it is blended with by speed. The unused parameters only go on to the channels. */
// @retail 0x1cd590
void s_animation_state::sample(long unused1, real weight, dword const *node_mask, real_quaternion_transform *transforms,
	long unused5, long unused6, long node_count)
{
	if (g_animation_transitions_enabled && channel_valid(&channels[2]))
	{
		channels[2].sample((void const *)unused1, weight, node_mask, node_count, transforms, unused5, unused6);
		if (node_count > 0 && (!node_mask || (node_mask[0] & 1)))
		{
			translation_apply((s_animation_node_orientation *)transforms, weight);
		}
	}
	else if (g_animation_movement_blend_enabled && channel_valid(&channels[1]) && movement_blend >= 0.9999f)
	{
		channels[1].sample((void const *)unused1, weight, node_mask, node_count, transforms, unused5, unused6);
	}
	else if (g_animation_movement_blend_enabled && channel_valid(&channels[1]) && !(0.0001f >= movement_blend || movement_blend >= 0.9999f))
	{
		real fraction = blend_fraction_get();

		channels[0].sample((void const *)unused1, weight, node_mask, node_count, transforms, unused5, unused6);
		channels[1].sample((void const *)unused1, fraction * weight, node_mask, node_count, transforms, unused5, unused6);
	}
	else
	{
		channels[0].sample((void const *)unused1, weight, node_mask, node_count, transforms, unused5, unused6);
	}
}

/* an object, with the ticks it still has to stay awake after its creation */
struct s_animated_object
{
	byte unknown00[0xb3];
	byte awake_countdown;
};

struct s_animated_object_header
{
	byte unknown00[8];
	s_animated_object *object;
};

/* Gets the movement of the animation, as a vector and a second value, for each second. Zero while the
   object is in the first ticks after its creation. */
// @retail 0x1cd6c0
void s_animation_state::movement_rate_get(long object_index, vector3f *vector, real *value)
{
	bool frozen = object_index != NONE && ((s_animated_object_header *)g_object_headers->data)[object_index & 0xffff].object->awake_countdown > 0;

	if (!frozen)
	{
		if (g_animation_transitions_enabled && channel_valid(&channels[2]))
		{
			channels[2].movement_rate_get(vector, value);
		}
		else if (g_animation_movement_blend_enabled && channel_valid(&channels[1]) && movement_blend >= 0.9999f)
		{
			channels[1].movement_rate_get(vector, value);
		}
		else if (g_animation_movement_blend_enabled && channel_valid(&channels[1]) && !(0.0001f >= movement_blend) && !(movement_blend >= 0.9999f))
		{
			real fraction = blend_fraction_get();
			real blend_value;
			real base_value;
			vector3f blend_vector;
			vector3f base_vector;

			channels[1].movement_rate_get(&blend_vector, &blend_value);
			channels[0].movement_rate_get(&base_vector, &base_value);
			vector->i = (blend_vector.i - base_vector.i) * fraction + base_vector.i;
			vector->j = (blend_vector.j - base_vector.j) * fraction + base_vector.j;
			vector->k = (blend_vector.k - base_vector.k) * fraction + base_vector.k;
			*value = (blend_value - base_value) * fraction + base_value;
		}
		else if (channel_valid(&channels[0]))
		{
			channels[0].movement_rate_get(vector, value);
		}
		else
		{
			*vector = *g_real_math_zero_vector3d;
			*value = 0.0f;
		}
	}
	else
	{
		*vector = *g_real_math_zero_vector3d;
		*value = 0.0f;
	}
}

/* Gets the position of the animation's movement track at the current frame (in delta) and its change per
   second. False if there is no animation. */
// @retail 0x1cdcd0
bool s_animation_state::velocity_get(vector3f *delta, vector3f *velocity)
{
	if (g_animation_transitions_enabled && channel_valid(&channels[2]))
	{
		return channels[2].velocity_get(delta, velocity);
	}
	else if (g_animation_movement_blend_enabled && channel_valid(&channels[1]) && movement_blend >= 0.9999f)
	{
		return channels[1].velocity_get(delta, velocity);
	}
	else if (g_animation_movement_blend_enabled && channel_valid(&channels[1]) && !(0.0001f >= movement_blend) && !(movement_blend >= 0.9999f))
	{
		real fraction = blend_fraction_get();
		vector3f blend_velocity;
		vector3f blend_delta;
		vector3f base_velocity;
		vector3f base_delta;
		bool result = channels[1].velocity_get(&blend_delta, &blend_velocity);

		result &= channels[0].velocity_get(&base_delta, &base_velocity);
		delta->i = (blend_delta.i - base_delta.i) * fraction + base_delta.i;
		delta->j = (blend_delta.j - base_delta.j) * fraction + base_delta.j;
		delta->k = (blend_delta.k - base_delta.k) * fraction + base_delta.k;
		velocity->i = (blend_velocity.i - base_velocity.i) * fraction + base_velocity.i;
		velocity->j = (blend_velocity.j - base_velocity.j) * fraction + base_velocity.j;
		velocity->k = (blend_velocity.k - base_velocity.k) * fraction + base_velocity.k;
		return result;
	}
	return channels[0].velocity_get(delta, velocity);
}

// Looks up the base animation of a set for the current mode.
// @retail 0x1cb970
c_animation_in_graph s_animation_state::animation_get(long set, long weapon_class, long weapon_type)
{
	c_animation_in_graph none;
	c_animation_in_graph animation_id;
	s_animation_names found;
	s_animation_names names;

	if (animation_lookup(&names, &found, active_stance, weapon_class, weapon_type, set, 0, &animation_id))
	{
		none = animation_id;
	}
	return none;
}

/* Steps through the marker pairs of the current mode and weapon class. */
// @retail 0x1cbce0
bool s_animation_state::pairs_iterate(s_graph_pair_iterator *iterator)
{
	s_graph_tag *graph = graph_get();
	iterator->mode = active_stance;
	iterator->weapon_class = current_weapon_class;
	return animation_graph_next_weapon_pair(graph, iterator);
}

void animation_graph_build_mirrored_pose(s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root, short mirrored_node_index, short mirror_parent_index);

/* Builds the node matrices with one node mirrored across the XZ plane and attached to another parent. */
// @retail 0x1cbd80
void s_animation_state::nodes_compute_mirrored(transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root, short mirrored_node_index, short mirror_parent_index)
{
	animation_graph_build_mirrored_pose(graph_get(), matrices, orientations, root, mirrored_node_index, mirror_parent_index);
}

// @retail 0x1cc150
c_animation_in_graph s_animation_state::overlay_default_get()
{
	c_animation_in_graph animation_id = graph_get()->overlay_get(active_stance, current_weapon_class, current_weapon_type, 0x400004c, NULL, NULL, NULL);

	return animation_id;
}

// Returns the overlay of a set for the current mode and weapon, or none.
// @retail 0x1cc260
c_animation_in_graph s_animation_state::overlay_get(long set)
{
	c_animation_in_graph animation_id = graph_get()->overlay_get(active_stance, current_weapon_class, current_weapon_type, set, NULL, NULL, NULL);

	return animation_id;
}

// Tells whether the current mode and weapon have any of the three overlays of overlay_kind_get.
// @retail 0x1cc0a0
bool s_animation_state::overlay_exists()
{
	s_graph_tag *graph = graph_get();
	c_animation_in_graph animation_id = graph->overlay_get(active_stance, current_weapon_class, current_weapon_type, 0xe000044, NULL, NULL, NULL);

	if (animation_id.index == NONE)
	{
		animation_id = graph->overlay_get(active_stance, current_weapon_class, current_weapon_type, 0xe000045, NULL, NULL, NULL);
		if (animation_id.index == NONE)
		{
			animation_id = graph->overlay_get(active_stance, current_weapon_class, current_weapon_type, 0xb000046, NULL, NULL, NULL);
		}
	}
	byte exists = animation_id.index != NONE;
	return exists;
}

// Returns one of three overlays of the current mode and weapon by number (0 to 2), or none.
// @retail 0x1cc1a0
c_animation_in_graph s_animation_state::overlay_kind_get(long kind)
{
	s_graph_tag *graph = graph_get();
	c_animation_in_graph animation_id;

	if (kind == 1)
		animation_id = graph->overlay_get(active_stance, current_weapon_class, current_weapon_type, 0xe000045, NULL, NULL, NULL);
	else if (kind == 0)
		animation_id = graph->overlay_get(active_stance, current_weapon_class, current_weapon_type, 0xe000044, NULL, NULL, NULL);
	else if (kind == 2)
		animation_id = graph->overlay_get(active_stance, current_weapon_class, current_weapon_type, 0xb000046, NULL, NULL, NULL);
	return animation_id;
}

// Starts the overlay of a set on a channel. NONE and 0x7000101 stand for the current weapon class or type.
// @retail 0x1cb520
bool s_animation_state::overlay_play_for_class(c_animation_channel *channel, dword channel_flags, long weapon_class,
	long weapon_type, long set)
{
	bool result = false;

	if (weapon_class == 0x7000101 || weapon_class == NONE)
	{
		weapon_class = current_weapon_class;
	}
	if (weapon_type == 0x7000101 || weapon_type == NONE)
	{
		weapon_type = current_weapon_type;
	}
	if (graph_tag_index != NONE)
	{
		c_animation_in_graph animation_id = graph_get()->overlay_get(active_stance, weapon_class, weapon_type, set, NULL, NULL, NULL);

		if (animation_id.index != NONE)
		{
			result = channel_start(channel, animation_id, set, NONE, NONE, 1, channel_flags);
		}
	}
	return result;
}

/* Looks a channel's animation up again after the mode or the weapon has changed, by the kind of source it
   came from: 0 a base animation, 1 an overlay, 4 a suspension animation, 5 a function animation. Starts
   the new one if it is another, and clears the channel if there is none. */
// @retail 0x1cb230
bool s_animation_state::channel_refresh(c_animation_channel *channel, long weapon_class, long weapon_type)
{
	bool result = false;

	if (channel_valid(channel))
	{
		s_graph_tag *graph = graph_get();
		c_animation_in_graph old_animation_id = channel->animation_id;
		long name = channel->set_id;
		c_animation_in_graph animation_id;
		char kind;

		if (weapon_class == 0x7000101)
		{
			weapon_class = current_weapon_class;
		}
		if (weapon_type == 0x7000101)
		{
			weapon_type = current_weapon_type;
		}
		kind = channel->source_kind;
		switch (kind)
		{
		case 0:
			animation_id = graph->animation_get(active_stance, weapon_class, weapon_type, name, NULL, NULL, NULL);
			break;
		case 1:
			animation_id = graph->overlay_get(active_stance, weapon_class, weapon_type, name, NULL, NULL, NULL);
			break;
		case 4:
		{
			s_graph_element3c *element = (s_graph_element3c *)sorted_array_find_by_key((s_sorted_array *)&graph->unknown3c_count,
				name, sizeof(s_graph_element3c));

			if (element)
			{
				animation_id = element->animation_id;
			}
			break;
		}
		case 5:
		{
			s_graph_element44 *element = (s_graph_element44 *)sorted_array_find_by_key((s_sorted_array *)&graph->unknown44_count,
				name, sizeof(s_graph_element44));

			if (element)
			{
				animation_id = element->animation_id;
			}
			break;
		}
		}
		if (animation_id.index != NONE)
		{
			if (animation_id.graph_index == old_animation_id.graph_index && animation_id.index == old_animation_id.index)
			{
				result = true;
			}
			else
			{
				result = channel_start(channel, animation_id, name, NONE, NONE, kind, channel->flags);
			}
		}
		if (!result)
		{
			channel->clear();
		}
	}
	return result;
}

// Returns the overlay that overlay_play_for_class would start; a temporary channel takes it.
// @retail 0x1cb9d0
c_animation_in_graph s_animation_state::overlay_find_for_class(long weapon_class, long weapon_type, long set)
{
	c_animation_in_graph none;

	if (graph_tag_index != NONE)
	{
		c_animation_channel channel;

		if (overlay_play_for_class(&channel, 0, weapon_class, weapon_type, set))
		{
			none = channel.animation_id;
		}
	}
	return none;
}

// Returns the overlay of a set, or else its base animation.
// @retail 0x1cbad0
c_animation_in_graph s_animation_state::overlay_or_animation_get(long weapon_class, long set, long weapon_type)
{
	c_animation_in_graph animation_id;

	if (weapon_class == 0x7000101 || weapon_class == NONE)
	{
		weapon_class = current_weapon_class;
	}
	if (weapon_type == 0x7000101 || weapon_type == NONE)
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

/* the next animation index and the next item index to try when a set has no animation at an index */
short g_animation_index_fallback_table[11] = { 2, 0, 1, 1, 3, 0, 5, 1, 7, 0, 9 };
short const g_animation_side_fallback_table[4] = { 1, 3, 0, 2 };

/* Starts the animation at an item and animation index of a set. If it is missing, tries the other
   animation indices in the order of the fallback table, then the same for the next item. The indices found
   go out through the last two parameters. */
// @retail 0x1cbb50
bool s_animation_state::channel_play_indexed(c_animation_channel *channel, long set, short item_index,
	short animation_index, short *found_item_index, short *found_animation_index)
{
	c_animation_in_graph animation_id;
	s_graph_tag *graph = graph_get();
	short first_item_index = item_index;
	short first_animation_index = animation_index;
	bool searching = true;
	long attempts = 0;

	while (searching && attempts < 4)
	{
		long i;

		attempts++;
		animation_index = first_animation_index;
		i = 0;
		do
		{
			long found_mode;
			long found_weapon_class;
			long found_weapon_type;

			if (i >= 11)
			{
				break;
			}
			i++;
			animation_id = graph->animation_find(active_stance, current_weapon_class, current_weapon_type, set, item_index, animation_index,
				&found_mode, &found_weapon_class, &found_weapon_type);
			if (animation_id.index != NONE)
			{
				searching = false;
				break;
			}
			animation_index = g_animation_index_fallback_table[animation_index];
		}
		while (animation_index != first_animation_index);
		if (animation_id.index == NONE)
		{
			item_index = g_animation_side_fallback_table[item_index];
			if (item_index == first_item_index)
			{
				return false;
			}
		}
	}
	if (animation_id.index != NONE)
	{
		dword channel_flags = 0x3f;
		bool result;

		if (set == 0x600008b)
		{
			channel_flags = 0x803f;
		}
		result = channel_start(channel, animation_id, set, (char)item_index, (char)animation_index, 2, channel_flags);
		if (found_item_index)
		{
			*found_item_index = item_index;
		}
		if (found_animation_index)
		{
			*found_animation_index = animation_index;
		}
		return result;
	}
	return false;
}

// Plays an animation of a set by index as the base animation, alone.
// @retail 0x1cbcb0
bool s_animation_state::play_indexed(long set, short item_index, short animation_index, short *found_item_index,
	short *found_animation_index)
{
	bool result = channel_play_indexed(&channels[0], set, item_index, animation_index, found_item_index,
		found_animation_index);

	if (result)
	{
		secondary_channels_clear();
	}
	return result;
}

// Plays a given animation as the base animation, alone, under the set name 0xe0000c2.
// @retail 0x1ccae0
bool s_animation_state::play(c_animation_in_graph animation_id, dword channel_flags)
{
	bool result;

	animation_set(0x7000101, 0x7000101, 0x7000101, 0xe0000c2, 4, 0x3f);
	result = channel_play(&channels[0], animation_id, channel_flags);
	if (result)
	{
		secondary_channels_clear();
	}
	return result;
}

struct s_anim_data;
void animation_compute_average_movement(s_anim_data *data, vector3f *sum, real *w);
void c_animation_channel_data_get(c_animation_channel const *channel, s_animation_data *data);
real magnitude3d(vector3f const *vector);

/* Sets the blend between the base animation and the slower one of channel 1 so that together they move at the
   measured speed. The blend goes a tenth of the way at each call. The base animation is slowed so that the
   cycles of both take the same time. Does nothing while a transition is awaited or the object is new. */
// @retail 0x1cd8a0
bool __stdcall animation_blend_by_speed(s_animation_state *state, long object_index, vector3f const *velocity)
{
    bool result = false;
    if ((object_index == NONE || !(((s_animated_object_header *)g_object_headers->data)[object_index & 0xffff].object->awake_countdown > 0)) &&
        !(state->transition_flags & 1))
    {
    c_animation_channel *primary = &state->channels[0];
    c_animation_channel *secondary;
    s_animation *animation;
    if (g_animation_movement_blend_enabled && channel_valid(primary) && (animation = primary->animation_channel_get_clip()) != NULL &&
        animation->frame_info_type && animation_channel_has_animation((s_index_pair const *)(secondary = &state->channels[1])) &&
        secondary->animation_channel_get_clip() && secondary->animation_channel_get_clip()->frame_count > 0)
    {
        s_animation_data data;
        vector3f movement;
        real unused;
        c_animation_channel_data_get(primary, &data);
        real measured = magnitude3d(velocity);
        animation_compute_average_movement((s_anim_data *)&data, &movement, &unused);
        real primary_speed = magnitude3d(&movement) * 30.0f;
        real rate = 1.0f;
        c_animation_channel_data_get(secondary, &data);
        animation_compute_average_movement((s_anim_data *)&data, &movement, &unused);
        real secondary_speed = magnitude3d(&movement) * 30.0f;
        real weight = 0.0f;
        real difference = primary_speed - secondary_speed;
        if (difference > 0.0f)
        {
            real fraction = (measured - secondary_speed) / difference;
            if (fraction < 0.0f) fraction = 0.0f;
            else if (fraction > 1.0f) fraction = 1.0f;
            real primary_frames = (real)primary->animation_channel_get_clip()->frame_count;
            real ratio = primary_frames / (real)secondary->animation_channel_get_clip()->frame_count;
            rate = (1.0f - ratio) * fraction + ratio;
            weight = 1.0f - fraction;
            if (weight < 0.0f) weight = 0.0f;
            else if (weight > 1.0f) weight = 1.0f;
            rate = PIN(rate, 0.0f, 1.0f);
        }
        real smoothed = state->movement_blend * 0.9f;
        smoothed += weight * 0.1f;
        state->movement_blend = smoothed;
        if (rate > 0.9f)
            rate = 1.0f;
        primary->rate = rate;
        result = true;
    }
    else
        state->movement_blend = 0.0f;
    }
    return result;
}
