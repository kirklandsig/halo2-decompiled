/* The animation graph tag, which holds the animations of a model, and the lookups of its animations
   (src/animation_graph_lookups.cpp). An animation's data may sit in a streamed resource of the graph, which
   src/animation_cache.cpp loads; the lookups request the resources of the animations they find. */

#ifndef ANIMATION_GRAPH_LOOKUPS_H
#define ANIMATION_GRAPH_LOOKUPS_H

#include "base_definitions.h"
#include "globals.h"

struct s_cache_resource;

/* names an animation: the graph it is in (NONE for the graph itself, else an index into the graph's
   inheritance list) and its index in that graph's animation block */
struct c_animation_in_graph
{
	short graph_index;
	short index;

	c_animation_in_graph() : graph_index(NONE), index(NONE) {}
	bool operator==(c_animation_in_graph const &other) const { return graph_index == other.graph_index && index == other.index; }
	bool valid() const { return index != NONE; }
};

/* The animations are made for this rate. */
#define k_animation_frames_per_second 30.0f

/* The types of the frame events of an animation */
enum e_animation_event_type
{
	_animation_event_primary = 0,  /* the damage of a melee attack */
	_animation_event_secondary = 1,  /* the end of the attack */
	_animation_event_first_foot = 2,
	_animation_event_second_foot = 3,
	/* where a transition of the kinds 1 to 4 to another animation may start */
	_animation_event_first_transition = 5,
	_animation_event_second_transition = 6,
	_animation_event_third_transition = 7,
	_animation_event_fourth_transition = 8,
	/* other footsteps */
	_animation_event_other_step_9 = 9,
	_animation_event_other_step_10 = 10,
};

/* A frame event of an animation (e_animation_event_type). In the visual_triggers of an animation the type is an index
   into the graph's effects instead. */
struct s_animation_event
{
	short type;
	short frame;
};

/* The sizes in bytes of the parts of an animation's data (0x10 bytes). The static data comes first, then the
   animated data, the static node flags, the animated node flags, movement data and position keys. */
struct s_animation_data_sizes
{
	char static_node_flags_size;
	char animated_node_flags_size;
	short movement_data_size;
	short position_data_size;
	short static_data_size;
	long unknown08;
	long animated_data_size;
};

/* a sound event of an animation (8 bytes); sound is an index into the graph's entries */
struct s_animation_sound_event
{
	short sound;
	short frame;
	long marker_name;
};

/* What an animation is for: s_animation.type */
enum e_animation_type
{
	_animation_type_base = 0,
	_animation_type_overlay = 1,  /* played on top of a base animation */
};

/* The movement of the whole object that an animation holds for each frame: s_animation.frame_info_type */
enum e_animation_movement
{
	_animation_movement_none = 0,
	_animation_movement_xy = 1,
	_animation_movement_xy_turn = 2,
	_animation_movement_xyz_turn = 3,
};

/* In internal_flags: the data is in the graph's resource resource_index at resource_offset, not at data. */
enum { k_animation_is_in_resource_flag = 0x10 };

/* An animation (0x6c bytes).
   Variants of one animation are linked: parent_animation is the first of them (NONE in the first itself),
   next_animation the next one, and weight the upper end of the random numbers from 0 to 1 that choose it. */
struct s_animation
{
	long name;
	byte unknown04[0xc];
	byte type;
	char frame_info_type;
	char blend_screen;
	byte node_count;
	short frame_count;
	byte internal_flags;
	byte unknown17;
	union
	{
		byte playback_flags;
		struct
		{
			byte disables_blend_in : 1;
			byte disables_blend_out : 1;
			byte unknown18_2 : 4;
			byte disables_transition_offset : 1;
			byte unknown18_7 : 1;
		};
	};
	byte unknown19[3];
	real weight;
	byte unknown20[4];
	long resource_index;
	long resource_offset;
	short first_frame_index;
	short loop_frame_index;
	short parent_animation;
	short next_animation;
	long data_size;
	byte *data;
	s_animation_data_sizes sizes;
	long event_count;
	s_animation_event *events;
	long sound_event_count;
	s_animation_sound_event *sound_events;
	long effect_event_count;
	s_animation_event *visual_triggers;
	long object_space_parent_node_count;
	struct s_object_space_parent_node *object_space_parent_nodes;
};

/* A graph the graph inherits from (0x20 bytes). The node map gives this graph's node for each node of the
   other graph, and the flags are a bit vector of the nodes that have one. */
struct s_graph_inheritance
{
	long group_tag;
	long graph_tag_index;
	long node_map_count;
	void *node_map;
	long node_map_flag_count;
	void *node_map_flags;
	real root_z_offset;
	long flags;
};

/* a blend screen (0x1c bytes): how many frames an aiming animation has to each side, and the angle between
   two of them */
struct s_blend_screen
{
	long name;
	real right_yaw_per_frame;
	real left_yaw_per_frame;
	short right_frame_count;
	short left_frame_count;
	real down_pitch_per_frame;
	real up_pitch_per_frame;
	short down_frame_count;
	short up_frame_count;
};

/* a node of the graph's skeleton (0x20 bytes) */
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

/* This describes the clip data passed to animation_sample_clip_nodes. */
struct s_animation_data
{
	byte *data;
	s_animation_data_sizes *sizes;
	byte node_count;
	char frame_info_type;
	short frame_count;

	s_animation_data() : data(NULL), sizes(NULL), node_count(0), frame_info_type(0) {}

	/* defined in src/unit_animation_layers.cpp */
	byte *get_animated_position_flags();
	bool has_animated_position(short bit);
};

/* When a sound or an effect of an animation plays: s_graph_entry.flags. Those for one of the two weapons that a unit holds
   need the leave of the channel (k_channel_plays_*_weapon_entries_flag). */
enum
{
	k_graph_entry_plays_for_player_flag = 1,  /* also on a unit that a player controls */
	k_graph_entry_plays_for_offhand_weapon_flag = 2,
	k_graph_entry_plays_for_primary_weapon_flag = 4,
	k_graph_entry_plays_only_in_first_person_flag = 8,
	k_graph_entry_plays_only_forwards_flag = 0x10,
	k_graph_entry_plays_only_backwards_flag = 0x20,
};

/* a sound or effect the graph's animations play (12 bytes): an element of the graph's entries (sounds) or
   effects */
struct s_graph_entry
{
	long group_tag;
	long tag_index;
	word flags;
	word unknown0a;
};

/* a tag block: a count and the elements */
struct s_graph_block
{
	long count;
	void *elements;
};

/* A transition to another mode and set (0x14 bytes). An event_kind of 0 needs no frame event.
   Kinds 1 through 4 correspond to event types 5 through 8. The animation state can select the
   transition on the event frame or either of the two preceding frames. */
struct s_graph_transition
{
	byte unknown00[4];
	long destination_mode;
	long destination_set;
	char event_kind;
	byte unknown0d;
	char unknown0e;
	char unknown0f;
	c_animation_in_graph animation_id;
};

/* the transitions that start from the animation called name (0x14 bytes) */
struct s_graph_transition_group
{
	byte unknown00[4];
	long name;
	byte unknown08[2];
	char unknown0a;
	char unknown0b;
	long transition_count;
	s_graph_transition *transitions;
};

/* A suspension animation of a vehicle (0x28 bytes): the marker the ray to the ground starts at and the travel
   of the suspension, with a second set of distances for when the named damage region is damaged. */
struct s_graph_suspension_animation
{
	long unknown00;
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

/* An animation driven by a named value of the object (0x14 bytes). The binding holds a short at +2, which is
   0 if the value picks the frame and 1 if the animation runs by itself and the value is its weight, and the
   name of the value at +4. */
struct s_graph_function_animation
{
	long name;
	c_animation_in_graph animation_id;
	short unknown08;
	short kind;  /* how the value drives it (src/object_transforms.cpp) */
	long value_name;  /* of a value of the object */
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
	short next_index;

	/* a new iterator, before the block's first element */
	s_graph_suspension_iterator() : marker_name(NONE), ray_offset(0.0f), extension_depth(0.0f), compression_depth(0.0f), index(NONE),
		unknown28(NONE), next_index(NONE)
	{
	}
};

/* the root node in the first frame of an animation (0x18 bytes): a quantized rotation, a position and a
   scale */
struct s_animation_first_frame
{
	short rotation[4];
	point3f position;
	real scale;
};

/* the yaw and pitch frames of an aiming screen (an s_blend_screen without its name) */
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

/* An iterator over the marker pairs of a mode (animation_graph_next_mode_pair) or of a mode's weapon class
   (animation_graph_next_weapon_pair). a and b are the current pair, step says which of the names are
   replaced by "any" at the moment. */
struct s_graph_pair_iterator
{
	long a;
	long b;
	short index;
	short step;
	long mode;
	long weapon_class;
};

/* In s_graph_inheritance.flags: only the rotations are taken from that graph, and translation and scale just for the
   root node. */
enum { k_graph_inherits_only_rotations_flag = 1 };

/* The nodes of a graph that the queues of the pose builders hold at most */
enum { k_animation_node_limit = 255 };

/* The graph tag groups animations by mode, weapon class and weapon type. Each name can fall back
   to "any" (_string_id_any). Within a weapon type, set names a base animation, an overlay or a list of
   animations. On success the optional outputs give the mode, class and type that matched. */
struct s_graph_tag
{
	// The source and destination keys match the extra bytes in the group and transition.
	// The animation state passes NONE for all four keys.
	c_animation_in_graph transition_find(long mode, long weapon_class, long weapon_type, long source_set,
		char source_key_0, char source_key_1, long destination_mode, long destination_set, char destination_key_0,
		char destination_key_1, char event_kind);
	c_animation_in_graph animation_get(long mode, long weapon_class, long weapon_type, long set, long *found_mode,
		long *found_weapon_class, long *found_weapon_type);
	c_animation_in_graph overlay_get(long mode, long weapon_class, long weapon_type, long set, long *found_mode,
		long *found_weapon_class, long *found_weapon_type);
	/* the animation of the given name here or in the graphs this one inherits from */
	c_animation_in_graph animation_by_name(long name);
	c_animation_in_graph animation_find(long mode, long weapon_class, long weapon_type, long set, long item_index,
		long animation_index, long *found_mode, long *found_weapon_class, long *found_weapon_type);

	byte unknown00[0xc];
	long node_count;
	s_graph_node *nodes;
	long entry_count;
	s_graph_entry *entries;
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
	s_graph_block weapons;
	dword left_arm_node_mask[8];
	dword right_arm_node_mask[8];
	byte unknown9c[0xac - 0x9c];
	long resource_count;
	s_cache_resource *resources;
	long first_frame_count;
	s_animation_first_frame *first_frames;
};

inline s_graph_tag *graph_tag_get(long tag_index)
{
	return (s_graph_tag *)g_tag_instances[tag_index & 0xffff].bytes;
}

inline s_animation *graph_animation_get(s_graph_tag *graph, long index)
{
	s_animation *animation = NULL;

	if (index != NONE)
	{
		animation = &graph->animations[index];
	}
	return animation;
}

/* The graph at an index of the inheritance list, or null. The index must not be NONE, which is not caught.
   animation_graph_lookup_parent calls this helper. */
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

/* The frame of an animation's first event of a type, or NONE. animation_find_event_frame does the same
   search out of line. */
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

/* a binary search of a block sorted by the long at the start of each element (src/sorted_array.cpp) */
struct s_sorted_array;
void *__stdcall sorted_array_find_by_key(s_sorted_array *array, long key, long element_size);

/* the animations of a weapon type (0x34 bytes), and the indices of the graph's resources they need: the
   urgent ones first, then the rest */
struct s_graph_weapon_type
{
	c_animation_in_graph find_transition(long source_set, char source_key_0, char source_key_1,
		long destination_mode, long destination_set, char destination_key_0, char destination_key_1, char event_kind);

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

/* the names of two markers to bring together: a is on the unit or the first person arms, b on the unit's
   target or the first person weapon */
struct s_graph_pair
{
	long a;
	long b;
};

/* an entry of the graph's modes or of a mode's weapon classes (0x14 bytes); its children are the weapon
   classes of the mode or the weapon types of the class */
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
   (0xc bytes) */
struct s_graph_set_entry
{
	long name;
	long item_count;
	s_graph_set_entry_item *items;
};

/* The search of a graph's weapon types with the "any" names as fallbacks. The bits of step say which name is
   replaced by "any": 1 the weapon type, 2 the weapon class, 4 the mode; the search ends at 8. */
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

/* Returns the next matching weapon type or null. Keep the three output names between calls because
   the iterator skips writing names for mode and class entries it has cached. */
s_graph_weapon_type *graph_weapon_type_iterate(s_graph_weapon_type_iterator *iterator, long *found_mode,
	long *found_weapon_class, long *found_weapon_type);

/* The animations of exactly this mode, weapon class and weapon type, or null.
   animation_graph_find_weapon_type calls this helper. */
inline void *graph_weapon_type_get(s_graph_tag *graph, long mode, long weapon_class, long weapon_type)
{
	void *result = NULL;
	byte *mode_entry = (byte *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, mode, sizeof(s_graph_mode_entry));

	if (mode_entry)
	{
		byte *weapon_class_entry = (byte *)sorted_array_find_by_key((s_sorted_array *)(mode_entry + offsetof(s_graph_mode_entry, child_count)), weapon_class, sizeof(s_graph_mode_entry));

		if (weapon_class_entry)
		{
			result = sorted_array_find_by_key((s_sorted_array *)(weapon_class_entry + offsetof(s_graph_mode_entry, child_count)), weapon_type, sizeof(s_graph_weapon_type));
		}
	}
	return result;
}

s_animation *animation_graph_resolve_and_request(s_graph_tag *graph, c_animation_in_graph animation_id);
s_graph_inheritance *animation_graph_resolve_node_mapping(s_graph_tag *graph, c_animation_in_graph animation_id);
s_graph_tag *animation_graph_lookup_parent(s_graph_tag *graph, long graph_index);
void animation_graph_request_clip_resource(s_graph_tag *graph, long animation_index);
void animation_graph_request_variants(s_graph_tag *graph, c_animation_in_graph animation_id);
short animation_find_event_frame(s_animation const *animation, long type);
short animation_find_next_event_frame(s_animation const *animation, long type, long frame);
short animation_primary_event_frame(s_animation const *animation);
short animation_secondary_event_frame(s_animation const *animation);
long animation_first_sound_index(s_animation const *animation);
real *animation_graph_get_aiming_screen(s_graph_tag *graph, c_animation_in_graph animation_id);
void *animation_graph_find_weapon_type(s_graph_tag *graph, long mode, long weapon_class, long weapon_type);
long animation_graph_find_flagged_node(s_graph_tag *graph, long flags);
bool animation_graph_map_model_nodes(long render_model_tag_index, s_graph_tag *graph, long *node_count, long *node_map);
c_animation_in_graph *animation_graph_get_variant_root(s_graph_tag *graph, c_animation_in_graph animation_id, c_animation_in_graph *output);
c_animation_in_graph *animation_graph_choose_variant(s_graph_tag *graph, c_animation_in_graph *result,
	c_animation_in_graph animation_id, bool use_deterministic_seed);
byte *animation_graph_get_clip_bytes(s_graph_tag *graph, c_animation_in_graph animation_id);
void animation_graph_resolve_clip(s_graph_tag *graph, c_animation_in_graph animation_id, s_graph_tag **clip_graph, s_animation **animation);
void animation_graph_request_local_resources(s_graph_tag *graph);
void animation_graph_request_all_resources(s_graph_tag *graph);
void animation_graph_get_codec_input(s_animation_data *codec_input, s_graph_tag *graph, c_animation_in_graph animation_id);
void animation_graph_request_weapon_resources(s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool predicted);
struct real_quaternion_transform;
bool animation_graph_get_initial_transform(s_graph_tag *graph, c_animation_in_graph animation_id, real_quaternion_transform *transform);
bool animation_graph_next_mode_pair(s_graph_tag *graph, s_graph_pair_iterator *iterator);
bool animation_graph_next_weapon_pair(s_graph_tag *graph, s_graph_pair_iterator *iterator);

struct rigid_transform_scaled;

/* Sets an s_graph_pair_iterator, passed as longs, before its first pair. The caller fills in the mode and
   the weapon class afterwards. */
void __fastcall animation_marker_pair_iterator_reset(long *iterator);

/* Sums consecutive movement values through the primary event and through the end. Either output may be
   null. */
void __fastcall animation_measure_travel_distances(
	s_graph_tag *graph, c_animation_in_graph animation_id, real *event_distance, real *distance);

/* Advances to the graph's next suspension animation, copies its marker and travel settings and requests
   it. Returns false after the last one. */
bool __fastcall animation_graph_next_suspension(s_graph_suspension_iterator *iterator, s_graph_tag *graph);

/* Builds the matrices of the skeleton's nodes from the orientations relative to their parents; the root
   node's is relative to the given matrix. */
void __fastcall animation_graph_build_node_matrices(
	s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root);

/* For a second first-person weapon, mirror the node's position, forward and up across the parent's XZ
   plane, rebuild the left axis and set the local scale to 1. */
void __fastcall animation_graph_build_mirrored_pose(
	s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root, short mirrored_node_index, short mirror_parent_index);

extern real_quaternion_transform *g_real_math_identity_transform;

#endif
