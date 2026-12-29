/* s_animation_state controls playback for an object or a first person weapon. Start with animation_set
   to select an action, update to advance one tick and sample to apply the pose. Three channels play
   the base animation, a slower stride blended with it and a transition between actions.
   The state keeps the mode, weapon class and weapon type used to find an action. The set names
   the action within that group. The state also finds overlays (clips played over a pose),
   selects hit reactions, measures movement and builds the skeleton's node matrices. */

#ifndef ANIMATION_STATE_H
#define ANIMATION_STATE_H

#include "base_definitions.h"
#include "animation_playback_sampling.h"
#include "layout_checks.h"

/* How counter progress sets blend weight in either direction. */
enum e_animation_blend_curve
{
	_animation_blend_linear = 0,
	_animation_blend_smoothstep = 1,  /* eases in and out */
	_animation_blend_quintic = 2,  /* eases in and out, more */
	_animation_blend_quadratic_out = 3,  /* eases only out */
	_animation_blend_cubic_out = 4,
};

/* s_animation_blend_counter.blend_flags */
enum
{
	k_animation_blend_counts_up_flag = 1,
	k_animation_blend_has_finished_flag = 2,
};

/* The channels of an s_animation_state */
enum
{
	_animation_channel_base = 0,
	_animation_channel_slow_movement = 1,  /* mixed with the base animation by movement_blend */
	_animation_channel_transition = 2,  /* played before the base animation */
	k_animation_state_channel_count = 3,
};

/* The side of the body that a hit reaction is for. The two angles are those from the blow's direction to the facing. */
enum
{
	_unit_hit_front = 0,
	_unit_hit_positive_angle = 1,
	_unit_hit_negative_angle = 2,
	_unit_hit_back = 3
};

/* s_animation_state.flags */
enum
{
	k_animation_state_is_frozen_flag = 1,
	_animation_state_has_fixed_seed_bit = 1,  /* pick variants with the deterministic random seed */
	k_animation_state_has_fixed_seed_flag = 1 << _animation_state_has_fixed_seed_bit,
	/* The old base forbids blending out or the new base or transition forbids blending in. */
	_animation_state_blend_forbidden_bit = 4,
	k_animation_state_blend_forbidden_flag = 1 << _animation_state_blend_forbidden_bit,
	k_animation_state_second_leads_flag = 0x20,  /* the events come from _animation_channel_slow_movement */
};

/* s_animation_state.transition_flags */
enum
{
	k_transition_waits_for_event_flag = 1,
	k_transition_has_offset_flag = 2,
};

/* Options for animation_lookup and animation_set. Callers pass bit zero but neither function tests it. */
enum
{
	k_animation_set_is_unused_flag = 1,
	k_animation_set_tries_default_set_flag = 2,
	k_animation_set_accepts_names_flag = 4,  /* the names count as set even if nothing plays */
	k_animation_set_only_looks_up_flag = 8,
	k_animation_set_clears_first_flag = 0x10,
	/* Without a transition, start at the old clip's fraction of playback or count it from the end.
	   A transition holds the new base clip at frame zero instead. */
	k_animation_set_keeps_fraction_flag = 0x20,
	k_animation_set_reverses_fraction_flag = 0x40,
	k_animation_set_without_movement_blend_flag = 0x100,
	k_animation_set_without_transition_flag = 0x200,
	_animation_set_may_wait_bit = 10,
	k_animation_set_may_wait_flag = 1 << _animation_set_may_wait_bit,  /* for a transition event */
};

struct rigid_transform_scaled;
struct s_blend_orientation;

/* Call blend_counters_update separately from update each tick. It uses the signed view
   s_blend_counter. Unit fades in s_unit_animation_fade use the same fields. */
struct s_animation_blend_counter
{
	byte progress_ticks;
	byte duration_ticks; /* The duration in ticks minus one, capped at 126. Zero means no blend. */
	byte curve_type; /* e_animation_blend_curve */
	byte blend_flags;

	s_animation_blend_counter() : progress_ticks(0), duration_ticks(0), curve_type(0), blend_flags(0) {}
};

/* The names (string ids) an animation is looked up by. In a request _string_id_current stands for the state's
   present name and _string_id_default for the default one. */
struct s_animation_names
{
	long mode;
	long weapon_class;
	long weapon_type;
	long set;
};

/* The orientation of one node in a sampled pose. The methods below take the same record under other names:
   sample as real_quaternion_transform, update and orientations_blend as s_blend_orientation, and
   nodes_compute as rigid_transform_scaled.
   s_blend_orientation in animation_blend_counter.cpp indexes translation as an array. */
struct s_animation_node_orientation
{
	quaternionf quaternion;
	point3f translation;
	real scale;
};

/* Shifting the size of a pose in bytes right by this gives its number of nodes. */
enum { k_orientation_size_shift = 5 };
CHECK_SIZE(s_animation_node_orientation, 1 << k_orientation_size_shift);

/* Playback, pose blending and the current graph search for one object or first person weapon. */
struct s_animation_state
{
	c_animation_channel channels[k_animation_state_channel_count];
	s_animation_blend_counter second_blend; /* Advances alongside pose_blend. animation_state.cpp never starts it.
	                                          No pose reads its weight here. */
	s_animation_blend_counter pose_blend; /* the blend from the pose an earlier animation left */
	long graph_tag_index; /* NONE after reset */
	word flags;
	word transition_flags;
	union
	{
		s_animation_names stored_names;
		struct
		{
			long current_mode;
			long current_weapon_class;
			long current_weapon_type;
			long current_set;
		};
	};
	real movement_blend; /* Slow stride weight during movement blending. 0 selects the base stride, 1 the slow stride. */
	vector3f transition_offset; /* from the transition's last position to the base animation's first */

	s_animation_state();
	/* Forget the graph, names, clips and blends. */
	void reset();

	/* Expand current and default names. A weapon type can override the class except for dual weapons. */
	void names_resolve(s_animation_names *names, long mode, long weapon_class, long weapon_type, long set);
	/* Return true for a clip or, with k_animation_set_accepts_names_flag, a matching weapon type
	   even if result->index is NONE. Request resources on success. names gets the resolved request.
	   found gets the last mode, weapon class and type tried, or NONE for each untried field.
	   Its set changes to idle only on a successful fallback. A names-only match replaces only
	   fields the graph accepts as "any". */
	bool animation_lookup(s_animation_names *names, s_animation_names *found, long mode, long weapon_class,
		long weapon_type, long set, long lookup_flags, c_animation_in_graph *result);
	/* Return the slower stride and write its set to partner_set, both NONE if unavailable. */
	c_animation_in_graph movement_blend_lookup(long set, long mode, long weapon_class, long weapon_type,
		long *partner_set);
	/* Return a transition clip for the requested mode and set, or NONE. Prefer a matching event
	   on this frame or the next two. Set wait_for_transition_event only if a matching event exists
	   but neither an event transition nor an ordinary one can start now. */
	c_animation_in_graph transition_find(long mode, long set, bool *wait_for_transition_event);
	/* Measure the gap between root positions, or clear it without both clips or permission to offset. */
	void transition_offset_compute();

	/* Switch the base channel to the clip for these names, with its slow stride and transition if any.
	   Return true if the base clip starts with channel_flags or k_animation_set_accepts_names_flag
	   is set. On success save the resolved request even on a miss. The other k_animation_set_*
	   flags control fallback, progress, blending and transitions. */
	bool animation_set(long mode, long weapon_class, long weapon_type, long set, long state_flags,
		long channel_flags);
	/* Set up the graph and return true if node counts match or model_tag_index is NONE.
	   Start idle if available. */
	bool initialize(long graph_tag_index, long model_tag_index, bool use_fixed_seed);
	/* Forget clips and delays but keep channel positions and flags. */
	__declspec(noinline) void channels_clear_partial();

	/* Return the number of skeleton nodes. Requires a graph. node_count also handles a null graph pointer. */
	short node_count_get();
	/* Return the graph node index for this name, or NONE. */
	long node_find(long name);
	/* Return a sound entry, or NULL for NONE. */
	s_graph_entry *sound_entry_get(long index);
	/* Returns the skeleton node count, or zero if the graph pointer is null. */
	long node_count();
	/* Returns the graph for the state. Requires a valid graph tag index. */
	s_graph_tag *graph_get();

	/* Choose which stride sends events. The base stride sends them below 0.45 movement_blend,
	   the slow stride above 0.55. In between, the same stride keeps sending events.
	   Without a movement blend the base stride sends them. */
	void update_blend_flags();
	/* Clears all three channels and keeps the saved lookup names. */
	void channels_clear();
	/* Clears all channels except the base channel. */
	void secondary_channels_clear();
	/* Prefer an enabled transition, then a slow stride with movement blending enabled
	   and weight at least 0.9999, then the base clip. Return NONE if none is available. */
	c_animation_in_graph current_animation_get();
	/* Return movement_blend biased slightly toward the slow stride and clamped to [0, 1].
	   Leave the stored weight unchanged. */
	real blend_fraction_get();
	/* Request the clip and its linked variants. Does nothing without a graph or an active animation cache. */
	void animation_touch(c_animation_in_graph animation_id);
	/* Map model nodes to graph nodes by name and return true if every node matches.
	   Write the model node count and one graph index per model node. Missing nodes get NONE. */
	bool node_map_build(long render_model_tag_index, long *node_count, long *node_map);

	/* Advance the channel and return true if the state has a graph and the channel has a graph
	   and a clip. A frozen state still succeeds but skips the tick. */
	bool channel_update(c_animation_channel *channel, animation_event_callback callback, long user);
	/* Return the inherited node mapping, or NULL for a local clip or no usable mapping. */
	s_graph_inheritance *inheritance_get(c_animation_in_graph animation_id);
	/* Pick a linked variant at random using the state's seed setting. Return the original ID
	   if none are linked. The first variant in the list always wins if its weight is at least 1. */
	c_animation_in_graph variant_get(c_animation_in_graph animation_id);
	/* Return true if the channel starts the clip or a requested variant.
	   Requires a graph and clip. On success, save the set, indices and source kind.
	   channel_refresh uses the set and source kind to repeat supported lookups.
	   For an indexed hit reaction, channel_start saves the side and variant.
	   channel_refresh clears the clip and both indices. */
	bool channel_start(c_animation_channel *channel, c_animation_in_graph animation_id, long set_id,
		char item_index, char animation_index, char source_kind, dword channel_flags);
	/* Apply the transition offset to the root in proportion to playback progress and scale. */
	void translation_apply(real_quaternion_transform *root_transform, real scale);
	/* Request either or both priority groups for the resolved names, including fallbacks and inherited clips. */
	void resources_request(long mode, long weapon_class, long weapon_type, bool urgent, bool nonurgent);
	/* Drop the transition and pose blend and stop the other clips on their last frame. */
	void channels_finish();

	/* Sample the root at the given time, using the stored first frame near time zero if available.
	   transform needs 16-byte alignment. Set it to the identity before sampling an overlay. */
	void animation_transform_get(c_animation_in_graph animation_id, real seconds,
		real_quaternion_transform *transform);
	/* Write the root transform at the given time to matrix with scale 1. */
	void animation_matrix_get(c_animation_in_graph animation_id, real seconds, long unused, transform4x3f *matrix);
	/* Write the root velocity in units per second at playback rate. Measure it over the frame
	   ending at seconds. Use the first frame interval for earlier times. */
	void animation_velocity_get(c_animation_in_graph animation_id, real seconds, real rate, long unused,
		vector3f *velocity);
	/* Find a clip by name, or return an ID with index NONE. */
	c_animation_in_graph animation_find(long name);
	/* Build skeleton matrices below root from the local node orientations. */
	void nodes_compute(transform4x3f *matrices, rigid_transform_scaled const *orientations,
		transform4x3f const *root);
	/* Blend from the previous pose toward orientations in place using pose_blend.
	   NULL mask selects all nodes. A disabled blend leaves orientations unchanged. */
	void orientations_blend(s_blend_orientation const *previous_orientations, short count, dword const *mask,
		s_blend_orientation *orientations);

	/* Return true if the channel starts the clip or a requested random variant.
	   Neither has lookup keys, so refreshing the channel clears it. */
	bool channel_play(c_animation_channel *channel, c_animation_in_graph animation_id, dword channel_flags);
	/* Return true if the state has a graph tag index. channel_play and channel_start use this test. */
	bool has_graph() const { return graph_tag_index != NONE; }
	/* Look up the clip by name in the graph and return true if the channel starts it
	   or a requested random variant. */
	bool channel_play_named(c_animation_channel *channel, long name, dword channel_flags);
	/* Return true if either blend advanced, including the tick that finishes it. */
	bool blend_counters_update();

	/* Apply the current animation to 16-byte-aligned transforms, preserving unstored components.
	   Use an enabled transition alone if present. Otherwise sample the base stride unless a slow
	   stride is available and movement blending is enabled. Then sample only the base stride at
	   movement_blend up to 0.0001, only the slow stride at 0.9999 or above, and mix both in between.
	   NULL node_mask allows all nodes within each arm restriction.
	   The root transition offset obeys node_mask but ignores arm restrictions. */
	void sample(long render_model, real weight, dword const *node_mask, real_quaternion_transform *transforms,
		long unused, long object_index, long node_count);
	/* Write movement and turn per second to velocity and turn_rate. Both are zero without an active
	   clip or while the object's awake_ticks is positive, the short countdown that keeps a new
	   animated object awake. Pass NONE to skip the object check. */
	void movement_rate_get(long object_index, vector3f *velocity, real *turn_rate);
	/* Read the current position key and velocity per second and return true if all required channels
	   have clips. Blend both values for movement. A clip without position keys contributes zero
	   to both values. A missing clip returns false. */
	bool velocity_get(vector3f *position_out, vector3f *velocity);
	/* Return the base clip of a set in the current mode, or an ID with index NONE. */
	c_animation_in_graph animation_get(long set, long weapon_class, long weapon_type);
	/* Advance the iterator and return true for another pair, false at the end. Each pair names
	   a marker on a limb and the marker it should reach on another model. A marker gives a position
	   and orientation. Search the current mode and class, then any class, any mode and both. */
	bool pairs_iterate(s_graph_pair_iterator *iterator);
	/* Build skeleton matrices below root as nodes_compute does. Reflect one node across the XZ plane,
	   set its local scale to 1 and attach it to mirror_parent_index. */
	void nodes_compute_mirrored(transform4x3f *matrices, rigid_transform_scaled const *orientations,
		transform4x3f const *root, short mirrored_node_index, short mirror_parent_index);

	/* Look up overlays for the current mode and weapon. A missing overlay has index NONE. */
	c_animation_in_graph overlay_default_get();
	c_animation_in_graph overlay_get(long set);
	/* Test for an acceleration overlay on any axis, for a rider or a vehicle. */
	bool acceleration_overlay_exists();
	/* Find the overlay for forward (0), sideways (1) or vertical (2) acceleration. */
	c_animation_in_graph acceleration_overlay_get(long axis);
	/* Look up the overlay and return true if it starts on the channel.
	   NONE and _string_id_current select the current weapon class or type. */
	bool overlay_play_for_class(c_animation_channel *channel, dword channel_flags, long weapon_class,
		long weapon_type, long set);
	/* Start the overlay on the channel and return true if it starts.
	   Unit animation callers pass the set before the weapon class. */
	bool overlay_play(c_animation_channel *channel, dword channel_flags, long set, long weapon_class,
		long weapon_type)
	{
		return overlay_play_for_class(channel, channel_flags, weapon_class, weapon_type, set);
	}

	/* Look up the clip after a mode or weapon change and return true if the channel keeps its clip
	   or starts a replacement. Use a named clip's name as a set. Keep the frame for the same clip.
	   Clear the channel and return false if the lookup or the replacement start fails.
	   Indexed clips, transitions and clips without a source kind also clear and return false. */
	bool channel_refresh(c_animation_channel *channel, long weapon_class, long weapon_type);
	/* Update active channels and return true with a graph or no active channels. Synchronize
	   strides when movement blending is enabled. With one tick or less left, clear the transition
	   and release the base clip. If blending out is allowed, copy the current pose to
	   previous_orientations and start a 0.267-second blend unless there are no nodes or a longer blend remains. */
	bool update(animation_event_callback callback, long user, long node_count,
		s_blend_orientation *previous_orientations, s_blend_orientation const *current_orientations);
	/* Try the overlay on a temporary channel. Return its ID on success or an ID with index NONE. */
	c_animation_in_graph overlay_find_for_class(long weapon_class, long weapon_type, long set);
	c_animation_in_graph overlay_find(long set, long weapon_class,
		long weapon_type)
	{
		return overlay_find_for_class(weapon_class, weapon_type, set);
	}
	/* Return the set's overlay or, if it has none, its base clip.
	   The returned index is NONE if neither exists. */
	c_animation_in_graph overlay_or_animation_get(long weapon_class, long set, long weapon_type);

	/* Find a hit reaction and return true if it starts on the channel.
	   Supply a hit_side (_unit_hit_front and so on) and a hit_variant from 0 to 10, the number of a reaction on that side.
	   The struck node supplies the variant. Use 0 for an unspecified variant.
	   Follow the variant fallback table before changing sides. Start each side at the requested variant.
	   Optional outputs get the selected side and variant on a match, even if playback fails to start.
	   Soft flinches start two ticks late. */
	bool channel_play_indexed(c_animation_channel *channel, long set, short hit_side, short hit_variant,
		short *found_hit_side, short *found_hit_variant);
	/* Return true if the indexed reaction starts on the base channel.
	   Clear both other channels on success. */
	__declspec(noinline) bool play_indexed(long set, short hit_side, short hit_variant,
		short *found_hit_side, short *found_hit_variant);
	/* Return true if the base channel starts the given clip or a requested random variant.
	   Select the scripted set first, even if playback later fails.
	   On success, clear both other channels so the selected clip plays alone. */
	bool play(c_animation_in_graph animation_id, dword channel_flags);
};

extern bool g_animation_movement_blend_enabled;

/* Return the set's overlay or, if it has none, its base animation.
   The returned index is NONE if neither exists. */
inline c_animation_in_graph animation_state_overlay_or_animation_get(s_animation_state *state, long weapon_class,
	long set, long weapon_type)
{
	return state->overlay_or_animation_get(weapon_class, set, weapon_type);
}

/* Return the definition of the overlay or base clip, or NULL if neither exists. */
s_animation const *animation_find_weapon_set_entry(s_animation_state *state, long weapon_class, long weapon_type,
	long set);

/* Seek at 30 frames per second, without reporting events. Empty channels stay empty. */
void __fastcall animation_channel_set_time(c_animation_channel *channel, real seconds);

/* Returns the length of the channel's animation in seconds, or zero if it has none. */
real __fastcall animation_channel_get_duration(c_animation_channel const *channel);

/* Request urgent resources and return true if the graph lists this mode explicitly.
   animation_state is an s_animation_state, untyped because some callers find it by its byte offset in an object. */
bool __fastcall animation_can_request_mode(void *animation_state, long mode);

/* Match the strides to the object's speed and return true when both the base rate and slow stride weight are set.
   Move the slow stride's weight a tenth of the way toward its share at this speed.
   Return false and leave both alone while awaiting a transition event or while the object's awake_ticks is positive.
   Otherwise a missing blend or missing base movement data clears the weight, leaves the rate alone and returns false. */
bool __stdcall animation_blend_by_speed(s_animation_state *state, long object_index, vector3f const *velocity);

#endif
