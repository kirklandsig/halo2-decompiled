/* A model's animation graph maps modes (such as crouched or flying), weapons and actions to clips,
   its single animations. Start with s_graph_tag, whose methods look clips up, and
   c_animation_in_graph, the ID that a lookup returns. A graph can inherit clips from other graphs
   and map their bones to its own. Lookups request streamed data for playback, aiming, transitions
   and vehicle suspension. The last two functions build skeleton matrices, including a mirrored
   pose for a second first-person weapon. */

#ifndef ANIMATION_GRAPH_LOOKUPS_H
#define ANIMATION_GRAPH_LOOKUPS_H

#include "base_definitions.h"
#include "globals.h"
#include "animation_sampling.h"

/* The animations are made for this rate. */
#define k_animation_frames_per_second 30.0f

/* The types of the frame events of an animation */
enum e_animation_event_type
{
	_animation_event_primary = 0,  /* for example, melee damage or chambering a weapon */
	_animation_event_secondary = 1,  /* in melee, when another attack may start */
	_animation_event_first_foot = 2,
	_animation_event_second_foot = 3,
	/* Some unit actions can be broken off here. Weapons time drawing, putting away and recovery by it. */
	_animation_event_interrupt = 4,
	/* Transition kinds 1 through 4 use the following four events. */
	_animation_event_first_transition = 5,
	_animation_event_second_transition = 6,
	_animation_event_third_transition = 7,
	_animation_event_fourth_transition = 8,
	/* Both request a footstep effect at the movement contact point: the pivot _material_effect_footstep_turn and
	   event 10 _footstep_effect_for_animation_event_10. Nothing in the source shows what event 10 marks. */
	_animation_event_pivot = 9,
	_animation_event_other_step_10 = 10,
};

/* How to apply the pose according to s_animation.type. */
enum e_animation_type
{
	_animation_type_base = 0,
	_animation_type_overlay = 1,  /* played on top of a base animation */
};

/* The frame_info_type selects the movement and turn stored for each frame. */
enum e_animation_movement
{
	_animation_movement_none = 0,
	_animation_movement_xy = 1,
	_animation_movement_xy_turn = 2,
	_animation_movement_xyz_turn = 3,
};

/* A clip with this internal flag uses resource_index and resource_offset for its bytes. */
enum { k_animation_is_in_resource_flag = 0x10 };

/* The flags of an s_graph_entry limit when its sound or effect plays.
   A sound or effect restricted to one weapon hand needs that hand enabled in the channel flags. */
enum
{
	k_graph_entry_plays_for_player_flag = 1,  /* permits object sounds on player-controlled units */
	k_graph_entry_plays_for_offhand_weapon_flag = 2,
	k_graph_entry_plays_for_primary_weapon_flag = 4,
	k_graph_entry_plays_only_in_first_person_flag = 8,
	k_graph_entry_plays_only_forwards_flag = 0x10,
	k_graph_entry_plays_only_backwards_flag = 0x20,
};

/* A flag in s_graph_inheritance.flags. With it, only the source root can pass on translation and scale.
   Other mapped nodes contribute rotation only, subject to the destination mask. */
enum { k_graph_inherits_only_rotations_except_root_flag = 1 };

/* Maximum number of graph nodes in the pose builders' queues. */
enum { k_animation_node_limit = 255 };

enum
{
	k_animation_graph_index_mask = 0xffff,
	k_animation_quaternion_component_count = 4
};

struct s_cache_resource;
struct real_quaternion_transform;
struct rigid_transform_scaled;

/* A clip reference in the graph. A missing clip has index NONE. */
struct c_animation_in_graph
{
	short graph_index; /* NONE for the local graph, otherwise an inheritance index */
	short index;

	c_animation_in_graph() : graph_index(NONE), index(NONE) {}
	bool operator==(c_animation_in_graph const &other) const
	{
		return graph_index == other.graph_index && index == other.index;
	}
	bool valid() const { return index != NONE; }
};

/* Something that happens at a frame of an animation, such as a footstep. In the events of an animation the type is
   an e_animation_event_type. In its effect_event_list the type is an index into the graph's effects. */
struct s_animation_event
{
	short type;
	short frame;
};

/* The sizes in bytes of the parts of an animation's data (0x10 bytes). Static data holds one value per channel
   for the whole clip. The node flags mark which components each node stores. The static data comes first, then the
   animated data, the static node flags, the animated node flags, movement data and position keys. */
struct s_animation_data_sizes
{
	char static_node_flags_size;
	char animated_node_flags_size;
	short movement_data_size;
	short position_data_size;
	short static_data_size;
	long additional_data_size; /* included in the byte count for prefetching */
	long animated_data_size;
};

/* Schedules a graph sound at a frame and an optional object marker.
   Missing markers and first-person weapon sounds use the origin of node zero. */
struct s_animation_sound_event
{
	short sound; /* index in the graph's sounds, NONE skips the sound */
	short frame;
	long marker_name;
};

/* Bit numbers in s_animation.playback_flags. A base clip or action overlay can suppress these unit layers.
   Disabling aim in a first-person weapon's base clip fades all four overlays: movement, charge,
   aim and sway. */
enum
{
	_disable_parent_hold_bit = 2,
	_disable_weapon_grip_bit = 3,
	_disable_aim_bit = 4,
	_disable_look_bit = 5,
	k_animation_fade_overlays = 1 << _disable_aim_bit
};

/* One clip of the graph: its length, movement format, flags, events and the place of its data.
   Variants are clips in a list linked by next_variant_index, from which one is chosen by weight.
   A first weight of at least 1 wins without a draw. Otherwise the first weight
   to reach the draw wins, or the last clip if none does. */
struct s_animation
{
	long name;
	byte unknown04[0xc];
	byte type; /* e_animation_type */
	char frame_info_type; /* e_animation_movement */
	char blend_screen; /* index in blend_screens, NONE for no aiming grid */
	byte node_count;
	short frame_count;
	byte internal_flags; /* k_animation_is_in_resource_flag */
	byte unknown17;
	union
	{
		byte playback_flags;
		struct
		{
			byte disables_blend_in : 1;
			byte disables_blend_out : 1;
			byte disables_parent_hold : 1;
			byte disables_weapon_grip : 1;
			byte disables_aim : 1;
			byte disables_look : 1;
			byte disables_transition_offset : 1;
			byte unknown18_7 : 1;
		};
	};
	byte unknown19[3];
	real weight; /* cumulative threshold from 0 to 1 */
	byte unknown20[4];
	long resource_index;
	long resource_offset; /* bytes from the beginning of the cache block */
	short first_frame_index; /* NONE when the graph has no saved root transform */
	short loop_frame_index; /* A loop resumes here plus the excess time, capped at the clip's end. */
	short first_variant_index; /* NONE on the first variant itself */
	short next_variant_index; /* NONE ends the variant list */
	long data_size; /* bytes of clip data in the tag */
	byte *data;
	s_animation_data_sizes sizes;
	long event_count;
	s_animation_event *events;
	long sound_event_count;
	s_animation_sound_event *sound_events;
	long effect_event_count;
	s_animation_event *effect_event_list; /* here type is an index into the graph's effects */
	long object_space_parent_node_count;
	struct s_object_space_parent_node *object_space_parent_nodes;
};

/* Another graph whose clips this graph can use, with a map from its nodes to the nodes of this graph.
   The sampler reads the map only for nodes whose bit is set in node_map_flags. */
struct s_graph_inheritance
{
	long group_tag;
	long graph_tag_index;
	long node_map_count;
	short *node_map; /* for each node of the inherited graph, the index of a node in this one */
	long node_map_flag_count;
	dword *node_map_flags; /* one bit per node of the inherited graph */
	real root_z_scale; /* multiplies the root's vertical translation when blending or overlaying a pose */
	long flags;
};

/* An aiming grid in the graph. Frame counts extend from the center in each direction.
   Yaw and pitch steps are in radians per frame. */
struct s_aiming_screen
{
	real right_yaw_per_frame;
	real left_yaw_per_frame;
	short right_frame_count;
	short left_frame_count;
	real down_pitch_per_frame;
	real up_pitch_per_frame;
	short down_frame_count;
	short up_frame_count;
};

struct s_blend_screen
{
	long name;
	s_aiming_screen grid;
};
CHECK_SIZE(s_aiming_screen, 0x18);
CHECK_OFFSET(s_blend_screen, grid, 4);

/* A bone in the graph's skeleton. NONE means there is no sibling, child or parent at that link. */
struct s_graph_node
{
	long name;
	short next_sibling_index;
	short first_child_index;
	short parent_index;
	byte flags;
	byte joint_flags;
	byte unknown0c[0x14];
};

/* The decoders' input for one clip: its bytes, the sizes of their parts, the node and frame counts
   and the movement format. animation_graph_get_codec_input fills it in.
   This record stores frame_info_type as a signed char. Movement readers use the unsigned
   view s_animation_motion_data in animation_frame_motion.h. */
struct s_animation_data
{
	byte *data;
	s_animation_data_sizes *sizes;
	byte node_count;
	char frame_info_type;
	short frame_count;

	s_animation_data() : data(NULL), sizes(NULL), node_count(0), frame_info_type(0) {}

	/* Get the animated translation mask or test whether a source node has animated positions.
	   The mask follows the rotation mask. A set bit means the clip stores positions for that node. */
	byte *get_animated_position_flags();
	bool has_animated_position(short node_index);
};

/* A sound or effect in the graph. An event names it by its index in the graph's sounds or effects. */
struct s_graph_entry
{
	long group_tag;
	long tag_index;
	word flags;
	word unknown0a;
};

/* Entries are sorted by the key in their first long. The graph's records store the same pair as two
   fields, such as mode_count and modes. The lookups cast the address of the count to this type. */
struct s_sorted_array
{
	long count;
	byte *elements;
};
CHECK_SIZE(s_sorted_array, 8);

/* A clip that leads to a destination mode and set (0x14 bytes). An event_kind of 0 needs no frame event.
   Kinds 1 through 4 match events 5 through 8 and allow selection on the event
   frame or either of the two preceding frames.
   What the two destination keys select is not known (see s_graph_transition_group). */
struct s_graph_transition
{
	byte unknown00[4];
	long destination_mode;
	long destination_set;
	char event_kind;
	byte unknown0d;
	char destination_key_0;
	char destination_key_1;
	c_animation_in_graph animation_id;
};

/* The transitions from one source set. name is the set name. Both keys must match even for NONE.
   What the source and destination keys select is not known. The only caller passes NONE for all four. */
struct s_graph_transition_group
{
	byte unknown00[4];
	long name;
	byte unknown08[2];
	char source_key_0;
	char source_key_1;
	long transition_count;
	s_graph_transition *transitions;
};

/* A clip that poses a vehicle's suspension at one marker, with the settings to measure its travel.
   The vehicle measures suspension travel in world units with a downward ray
   from an offset above a node-zero marker. Other nodes give a compression target of zero.
   A matching wheel uses the damaged settings at its region's damage threshold. */
struct s_graph_suspension_animation
{
	long set_id; /* channel_refresh searches the suspension list by this key */
	c_animation_in_graph animation_id;
	long marker_name;
	real ray_offset;
	real extension_depth;
	real compression_depth;
	long damage_region_name;
	real damaged_ray_offset;
	real damaged_extension_depth;
	real damaged_compression_depth;
};

/* The object drives this animation with a named value. A zero value_name skips playback. */
struct s_graph_function_animation
{
	long name;
	c_animation_in_graph animation_id;
	short unknown08;
	short kind;  /* 0 selects a frame by the value, 1 plays over time with the value as weight */
	long value_name;
	byte unknown10[4];
};

/* the iterator over the graph's suspension animations (animation_graph_next_suspension), with the settings
   of the current one */
struct s_graph_suspension_iterator
{
	long marker_name;
	long damage_region_name;
	real ray_offset;
	real extension_depth;
	real compression_depth;
	real damaged_ray_offset;
	real damaged_extension_depth;
	real damaged_compression_depth;
	long index;
	c_animation_in_graph animation_id;
	short unknown28;
	short last_index; /* last suspension visited, NONE before the first */

	/* Positions the iterator before the first suspension animation. */
	s_graph_suspension_iterator() : marker_name(NONE), ray_offset(0.0f),
		extension_depth(0.0f), compression_depth(0.0f), index(NONE),
		unknown28(NONE), last_index(NONE)
	{
	}
};

/* The graph saves the root transform for the start of a clip, with rotation in signed words. */
struct s_animation_first_frame
{
	short rotation[k_animation_quaternion_component_count];
	point3f position;
	real scale;
};

/* The first step of both marker pair searches uses the names as they are. */
enum { _marker_pair_exact = 0 };

/* Walk marker pairs for a mode or its weapon class. step selects which names fall back
   to "any". index is NONE before the first pair. */
struct s_graph_pair_iterator
{
	long marker_name;
	long target_marker_name;
	short index;
	short step; /* _marker_pair_exact, then the fallbacks listed in animation_graph_lookups.cpp */
	long mode;
	long weapon_class;
};

/* The graph groups animations by mode, weapon class and weapon type. A class contains types, and a
   weapon's definition names both. Two weapons held at once normally use the dual class. Each name can fall back to
   "any" (_string_id_any). set names a base animation, an overlay or a list of animations.
   Optional outputs receive the last names tried, even on failure, or NONE for levels never
   reached. A weapon class of NONE leaves them untouched. Missing clips have index NONE. */
struct s_graph_tag
{
	/* Find the first exact transition using mode and weapon fallbacks. The animation state
	   passes NONE for all four keys. A match requests variants and urgent resources for
	   the destination mode and matching weapon. */
	c_animation_in_graph transition_find(long mode, long weapon_class, long weapon_type, long source_set,
		char source_key_0, char source_key_1, long destination_mode, long destination_set,
		char destination_key_0, char destination_key_1, char event_kind);

	/* Find the base clip or overlay for the named set. A match requests variants
	   and urgent resources for both the requested and matched weapons. */
	c_animation_in_graph animation_get(long mode, long weapon_class, long weapon_type, long set, long *found_mode,
		long *found_weapon_class, long *found_weapon_type);
	c_animation_in_graph overlay_get(long mode, long weapon_class, long weapon_type, long set, long *found_mode,
		long *found_weapon_class, long *found_weapon_type);

	/* Return the first clip ID with this name and request its variants.
	   Search locally, then in inheritance order. Stop at the first missing graph. */
	c_animation_in_graph animation_by_name(long name);

	/* Find a clip by its item index and animation index in the named set. Try "any" for
	   the mode, weapon class and weapon type as needed. Both indices must be in range. */
	c_animation_in_graph animation_find(long mode, long weapon_class, long weapon_type, long set, long item_index,
		long animation_index, long *found_mode, long *found_weapon_class, long *found_weapon_type);

	byte unknown00[0xc];
	long node_count;
	s_graph_node *nodes;
	long sound_count;
	s_graph_entry *sounds;
	long effect_count;
	s_graph_entry *effects;
	byte unknown24[0x28 - 0x24];
	s_blend_screen *blend_screens;
	long animation_count;
	s_animation *animations;
	long mode_count;
	void *modes;
	long suspension_animation_count;
	struct s_graph_suspension_animation *suspension_animations;
	long function_animation_count;
	struct s_graph_function_animation *function_animations;
	long inheritance_count;
	s_graph_inheritance *inheritance;
	s_sorted_array weapons; /* default weapon classes sorted by weapon type */
	dword left_arm_node_mask[k_animation_node_mask_words];
	dword right_arm_node_mask[k_animation_node_mask_words];
	byte unknown9c[0xac - 0x9c];
	long resource_count;
	s_cache_resource *resources;
	long first_frame_count;
	s_animation_first_frame *first_frames;
};

/* Each weapon type lists its clips and their resource indices, grouped by urgency. */
struct s_graph_weapon_type
{
	/* Return the first transition clip ID that matches the sets, destination mode,
	   four keys and event kind exactly. A miss has index NONE. */
	c_animation_in_graph find_transition(long source_set, char source_key_0, char source_key_1,
		long destination_mode, long destination_set, char destination_key_0, char destination_key_1,
		char event_kind);

	long name;
	long named_animation_count;
	struct s_graph_named_animation *named_animations;
	long overlay_count;
	struct s_graph_named_animation *overlays;
	long set_count;
	struct s_graph_set_entry *sets;
	long transition_group_count;
	s_graph_transition_group *transition_groups;
	long urgent_resource_count;
	long *urgent_resources;
	long resource_count;
	long *resources;
};

/* A mode or weapon class pairs a marker on the unit or arms with one on the target or weapon. */
struct s_graph_pair
{
	long marker_name;
	long target_marker_name;
};

/* A graph mode lists its weapon classes. Each class uses the same record to list its weapon types. */
struct s_graph_mode_entry
{
	long name;
	long child_count;
	void *children;
	long pair_count;
	s_graph_pair *pairs;
};

/* an animation of a weapon type found by name (8 bytes) */
struct s_graph_named_animation
{
	long name;
	c_animation_in_graph animation_id;
};

/* a list of animations in a set */
struct s_graph_set_entry_item
{
	long count;
	c_animation_in_graph *animation_ids;
};

/* a set of a weapon type whose animations are picked by two indices, the item and the animation in it
   (0xc bytes). In a set of hit reactions the items are the sides that a hit can come from. */
struct s_graph_set_entry
{
	long name;
	long item_count;
	s_graph_set_entry_item *items;
};

/* A weapon lookup starts with exact names and empty caches. Bits of step substitute "any"
   for weapon type (1), class (2) and mode (4). The search ends at 8. */
struct s_graph_weapon_type_iterator
{
	s_graph_tag *graph;
	long mode;
	long weapon_class;
	long weapon_type;
	dword step;
	s_graph_mode_entry *mode_entry;
	s_graph_mode_entry *class_entry;
};

extern real_quaternion_transform *g_real_math_identity_transform;

/* Returns the animation graph for a valid graph tag handle.
   The caller must supply a valid handle. Only the low word selects the tag instance. */
inline s_graph_tag *graph_tag_get(long tag_index)
{
	return (s_graph_tag *)g_tag_instances[tag_index & k_animation_graph_index_mask].bytes;
}

/* Return the local clip or NULL for NONE. Other indices must be in range. */
inline s_animation *graph_animation_get(s_graph_tag *graph, long index)
{
	s_animation *animation = NULL;

	if (index != NONE)
	{
		animation = &graph->animations[index];
	}
	return animation;
}

/* Return the inherited graph at the given index, or NULL past the list or for a missing tag.
   The caller must supply a nonnegative index. The lookup does not catch NONE.
   animation_graph_lookup_parent calls this helper. The resource walks assume every inherited
   graph is present and pass the result on unchecked, as in the original. */
inline s_graph_tag *graph_inherited_get(s_graph_tag *graph, long graph_index)
{
	s_graph_tag *result = NULL;

	if (graph_index < graph->inheritance_count)
	{
		s_graph_inheritance *inheritance = &graph->inheritance[graph_index];

		if (inheritance->graph_tag_index != NONE)
		{
			result = graph_tag_get(inheritance->graph_tag_index);
		}
	}
	return result;
}

/* Return the frame of the first event of the given type, or NONE.
   animation_find_event_frame does the same search out of line. */
inline short animation_event_frame_get(s_animation const *animation, long type)
{
	long i;

	for (i = 0; i < animation->event_count; i++)
	{
		s_animation_event const *event = &animation->events[i];

		if (event->type == type)
		{
			return event->frame;
		}
	}
	return NONE;
}

/* Search a block sorted by its leading long. element_size is in bytes. Return NULL on a miss. */
void *__stdcall sorted_array_find_by_key(s_sorted_array *array, long key, long element_size);

/* Returns the next matching weapon type or null. Keep the three output names between calls because
   the iterator skips writing names for mode and class entries it has cached. */
s_graph_weapon_type *graph_weapon_type_iterate(s_graph_weapon_type_iterator *iterator, long *found_mode,
	long *found_weapon_class, long *found_weapon_type);

/* Return the weapon type entry that matches the mode, weapon class and weapon type exactly, or NULL.
   animation_graph_find_weapon_type calls this helper. */
inline void *graph_weapon_type_get(s_graph_tag *graph, long mode, long weapon_class, long weapon_type)
{
	void *result = NULL;
	s_graph_mode_entry *mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
		(s_sorted_array *)&graph->mode_count,
		mode, sizeof(s_graph_mode_entry));

	if (mode_entry)
	{
		s_graph_mode_entry *weapon_class_entry = (s_graph_mode_entry *)sorted_array_find_by_key(
			(s_sorted_array *)&mode_entry->child_count,
			weapon_class, sizeof(s_graph_mode_entry));

		if (weapon_class_entry)
		{
			result = sorted_array_find_by_key(
				(s_sorted_array *)&weapon_class_entry->child_count,
				weapon_type, sizeof(s_graph_weapon_type));
		}
	}
	return result;
}

/* Return the local or inherited clip and request its variants. An empty ID returns NULL. */
s_animation *animation_graph_resolve_and_request(s_graph_tag *graph, c_animation_in_graph animation_id);

/* Return the entry that maps the inherited clip's nodes to this graph, or NULL for a local clip
   or missing mapping. Both the node map and its flag array must exist and have positive counts.
   An active cache requires the inherited graph and requests the clip's variants before checking the map.
   It repeats the request if the entry has a tag but lacks a usable map. */
s_graph_inheritance *animation_graph_resolve_node_mapping(s_graph_tag *graph, c_animation_in_graph animation_id);

/* Returns the graph at the given inheritance index, or NULL past the list or for a missing tag.
   The caller must supply a nonnegative index. */
s_graph_tag *animation_graph_lookup_parent(s_graph_tag *graph, long graph_index);

/* Request a streamed local clip urgently. animation_index must name a clip.
   A full queue can drop the request. A duplicate keeps its original priority. */
void animation_graph_request_clip_resource(s_graph_tag *graph, long animation_index);

/* With the cache active, request the selected clip and every variant after the root, the first in the list.
   Selecting a later variant requests it twice and skips the root. The duplicate request
   queues no extra read. An index of NONE does nothing. */
void animation_graph_request_variants(s_graph_tag *graph, c_animation_in_graph animation_id);

/* Return the first frame of this event type or NONE. */
short animation_find_event_frame(s_animation const *animation, long type);

/* Return the frame number of the first matching event strictly after frame, or NONE.
   Pass NONE to start before frame zero. */
short animation_find_next_event_frame(s_animation const *animation, long type, long frame);

/* Return the first primary and secondary event frames respectively, or NONE if absent.
   For melee strikes these set the damage time and the earliest time for another attack. */
short animation_primary_event_frame(s_animation const *animation);
short animation_secondary_event_frame(s_animation const *animation);

/* Return the first sound event's index in the graph's sound list, or NONE. */
long animation_first_sound_index(s_animation const *animation);

/* Return the aiming grid just past the name in s_blend_screen, or NULL when absent. */
real *animation_graph_get_aiming_screen(s_graph_tag *graph, c_animation_in_graph animation_id);

/* Returns the weapon type entry or NULL. The mode, weapon class and weapon type must all match exactly. */
void *animation_graph_find_weapon_type(s_graph_tag *graph, long mode, long weapon_class, long weapon_type);

/* Return the index of the first node with all requested flags, or NONE. */
long animation_graph_find_flagged_node(s_graph_tag *graph, long flags);

/* Map the render model's nodes to graph nodes by name and return true if every node has a match.
   Write the model's node count and each matching graph index. Mark missing nodes NONE
   and return false if any are missing. */
bool animation_graph_map_model_nodes(long render_model_tag_index, s_graph_tag *graph, long *node_count, long *node_map);

/* Write the first variant or the original ID if unlinked. Return output. */
c_animation_in_graph *animation_graph_get_variant_root(
	s_graph_tag *graph, c_animation_in_graph animation_id, c_animation_in_graph *output);

/* Write the chosen variant ID to result and return result. Empty and unlinked IDs pass through.
   A root weight of at least 1 wins without a draw. Otherwise take the first weight
   that reaches a single random draw, or the last clip if none does. */
c_animation_in_graph *animation_graph_choose_variant(
	s_graph_tag *graph, c_animation_in_graph *result,
	c_animation_in_graph animation_id, bool use_deterministic_seed);

/* Return the clip bytes in the tag or wait for their cache block. Requires a valid clip. */
byte *animation_graph_get_clip_bytes(s_graph_tag *graph, c_animation_in_graph animation_id);

/* Write the owning graph and its clip without requesting data. An index of NONE gives a NULL clip. */
void animation_graph_resolve_clip(
	s_graph_tag *graph, c_animation_in_graph animation_id, s_graph_tag **clip_graph, s_animation **animation);

/* Request predicted reads for this graph's streamed resources only.
   The cache tries urgent requests first. */
void animation_graph_request_local_resources(s_graph_tag *graph);

/* Request advance reads at predicted priority for every streamed resource in this graph
   and each graph in its inheritance list. */
void animation_graph_request_all_resources(s_graph_tag *graph);

/* Fill the clip layout and wait for its data if necessary. An empty ID leaves codec_input alone. */
void animation_graph_get_codec_input(
	s_animation_data *codec_input, s_graph_tag *graph, c_animation_in_graph animation_id);

/* Request either or both resource lists here and in inherited graphs.
   Try all five combinations, even after a match: the exact names, then "any"
   for the type, the class, both and finally all three names. */
void animation_graph_request_weapon_resources(
	s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool predicted);

/* Write the clip's saved first-frame root transform and return true if it exists.
   The caller must supply a valid clip. If the clip has no saved transform, write the identity
   and return false. The output needs 16-byte alignment. */
bool animation_graph_get_initial_transform(
	s_graph_tag *graph, c_animation_in_graph animation_id, real_quaternion_transform *transform);

/* Return true and save the next marker pair for the mode or "any".
   A missing mode starts the fallback at zero. An exhausted list carries over
   the next index. Failure leaves the saved index unchanged. */
bool animation_graph_next_mode_pair(s_graph_tag *graph, s_graph_pair_iterator *iterator);

/* Return true and save the next marker pair for the mode and weapon class.
   Try the exact names, then "any" for the class, the mode and finally both.
   The pair index follows the same rules as in animation_graph_next_mode_pair. */
bool animation_graph_next_weapon_pair(s_graph_tag *graph, s_graph_pair_iterator *iterator);

/* Reset an s_graph_pair_iterator, passed as longs, to before its first pair.
   Then supply the mode and, for weapon pairs, the weapon class. */
void __fastcall animation_marker_pair_iterator_reset(long *iterator);

/* Sum one consecutive real per frame through the first primary event and through the end.
   The sums can mix axes and turns. Missing movement gives zero, as does a missing event
   for the event sum. Supply a valid clip. Either output may be NULL. */
void __fastcall animation_measure_travel_distances(
	s_graph_tag *graph, c_animation_in_graph animation_id, real *event_distance, real *distance);

/* Copy the next suspension entry's clip ID, marker, damage region and travel settings
   into the iterator and return true. Request the clip and its variants if the clip index
   is not NONE. Return false after the last entry. */
bool __fastcall animation_graph_next_suspension(s_graph_suspension_iterator *iterator, s_graph_tag *graph);

/* Combine each bone's local orientation with its parent's completed matrix, starting with root
   as the parent matrix of node zero. */
void __fastcall animation_graph_build_node_matrices(
	s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root);

/* Builds the skeleton's node matrices for a second first-person weapon and attaches one mirrored
   node to a new parent. Mirrors its position, forward and up across the new parent's XZ plane,
   rebuilds the left axis and sets the local scale to 1. The new parent's matrix must be built first. */
void __fastcall animation_graph_build_mirrored_pose(
	s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root, short mirrored_node_index, short mirror_parent_index);

#endif
