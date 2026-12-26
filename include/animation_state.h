/* The animation state of an object or a first person weapon (src/animation_state.cpp): three animation
   channels of one graph, and the names their animations were looked up by. */

#ifndef ANIMATION_STATE_H
#define ANIMATION_STATE_H

#include "base_definitions.h"
#include "animation_playback_sampling.h"

struct rigid_transform_scaled;
struct s_blend_orientation;

/* How the weight of a timed blend grows with its time */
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

/* the counter of a timed blend, which src/animation_blend_counter.cpp runs */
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

/* an orientation: a quaternion, a translation and a scale */
struct s_animation_node_orientation
{
	real quaternion[4];
	point3f translation;
	real scale;
};

/* The channels of an s_animation_state */
enum
{
	_animation_channel_base = 0,
	_animation_channel_slow_movement = 1,  /* mixed with the base animation by movement_blend */
	_animation_channel_transition = 2,  /* played before the base animation */
	k_animation_state_channel_count = 3,
};

/* s_animation_state.flags */
enum
{
	k_animation_state_is_frozen_flag = 1,
	_animation_state_has_fixed_seed_bit = 1,
	k_animation_state_has_fixed_seed_flag = 1 << _animation_state_has_fixed_seed_bit,  /* picks variants with the deterministic random seed */
	k_animation_state_blend_forbidden_flag = 0x10,  /* by an animation of the last change */
	k_animation_state_second_leads_flag = 0x20,  /* the events come from _animation_channel_slow_movement */
};

/* s_animation_state.transition_flags */
enum
{
	k_transition_waits_for_event_flag = 1,
	k_transition_has_offset_flag = 2,
};

/* What animation_lookup and animation_set do besides starting the animation: state_flags and lookup_flags. 1 is given
   to them but never asked for. */
enum
{
	k_animation_set_is_unused_flag = 1,
	k_animation_set_tries_default_set_flag = 2,
	k_animation_set_accepts_names_flag = 4,  /* the names count as set even if nothing plays */
	k_animation_set_only_looks_up_flag = 8,
	k_animation_set_clears_first_flag = 0x10,
	k_animation_set_keeps_fraction_flag = 0x20,  /* starts as far into the animation as the old one was */
	k_animation_set_reverses_fraction_flag = 0x40,  /* the same, counted from the end */
	k_animation_set_without_movement_blend_flag = 0x100,
	k_animation_set_without_transition_flag = 0x200,
	_animation_set_may_wait_bit = 10,
	k_animation_set_may_wait_flag = 1 << _animation_set_may_wait_bit,  /* for a transition event of the playing animation */
};

struct s_animation_state
{
	c_animation_channel channels[k_animation_state_channel_count];
	s_animation_blend_counter unknown60;
	s_animation_blend_counter pose_blend; /* the blend from the pose an earlier animation left */
	long graph_tag_index;
	word flags;
	word transition_flags;
	union
	{
		s_animation_names stored_names;
		struct
		{
			long active_stance;
			long current_weapon_class;
			long current_weapon_type;
			long current_set;
		};
	};
	real movement_blend; /* 0 plays only channel 0, 1 only channel 1 */
	vector3f transition_offset; /* from the transition's last position to the base animation's first */

	s_animation_state();
	void reset();
	void names_resolve(s_animation_names *names, long mode, long weapon_class, long weapon_type, long set);
	bool animation_lookup(s_animation_names *names, s_animation_names *found, long mode, long weapon_class,
		long weapon_type, long set, long lookup_flags, c_animation_in_graph *result);
	c_animation_in_graph movement_blend_lookup(long set, long mode, long weapon_class, long weapon_type, long *partner_set);
	c_animation_in_graph transition_find(long mode, long set, bool *wait_for_transition_event);
	void transition_offset_compute();
	/* state_flags are k_animation_set_*_flag, channel_flags the flags of the channel of the animation */
	bool animation_set(long mode, long weapon_class, long weapon_type, long set, long state_flags, long channel_flags);
	bool initialize(long graph_tag_index, long model_tag_index, bool use_fixed_seed);
	__declspec(noinline) void channels_clear_partial();
	short node_count_get();
	long node_find(long name);
	s_graph_entry *entry_get(long index);
	long node_count();
	s_graph_tag *graph_get();
	void update_blend_flags();
	void channels_clear();
	void secondary_channels_clear();
	c_animation_in_graph current_animation_get();
	real blend_fraction_get();
	void animation_touch(c_animation_in_graph animation_id);
	bool node_map_build(long render_model_tag_index, long *node_count, long *node_map);
	bool channel_update(c_animation_channel *channel, animation_event_callback callback, long user);
	s_graph_inheritance *inheritance_get(c_animation_in_graph animation_id);
	c_animation_in_graph variant_get(c_animation_in_graph animation_id);
	bool channel_start(c_animation_channel *channel, c_animation_in_graph animation_id, long set_id, char item_index,
		char animation_index, char source_kind, dword channel_flags);
	void translation_apply(s_animation_node_orientation *orientation, real scale);
	void resources_request(long mode, long weapon_class, long weapon_type, bool urgent, bool nonurgent);
	void channels_finish();
	void animation_transform_get(c_animation_in_graph animation_id, real seconds, real_quaternion_transform *transform);
	void animation_matrix_get(c_animation_in_graph animation_id, real seconds, long unused, transform4x3f *matrix);
	void animation_velocity_get(c_animation_in_graph animation_id, real seconds, real rate, long unused, vector3f *velocity);
	c_animation_in_graph animation_find(long name);
	void nodes_compute(transform4x3f *matrices, rigid_transform_scaled const *orientations, transform4x3f const *root);
	void orientations_blend(s_blend_orientation const *targets, short count, dword const *mask,
		s_blend_orientation *orientations);
	bool channel_play(c_animation_channel *channel, c_animation_in_graph animation_id, dword channel_flags);
	/* whether the state has an animation graph (channel_play and channel_start test it through this) */
	bool has_graph() const { return graph_tag_index != NONE; }
	bool channel_play_named(c_animation_channel *channel, long name, dword channel_flags);
	bool blend_counters_update();
	void sample(long render_model, real weight, dword const *node_mask, real_quaternion_transform *transforms, long unused,
		long object_index, long node_count);
	void movement_rate_get(long object_index, vector3f *velocity, real *turn_rate);
	bool velocity_get(vector3f *position_out, vector3f *velocity);
	c_animation_in_graph animation_get(long set, long weapon_class, long weapon_type);
	bool pairs_iterate(s_graph_pair_iterator *iterator);
	void nodes_compute_mirrored(transform4x3f *matrices, rigid_transform_scaled const *orientations,
		transform4x3f const *root, short mirrored_node_index, short mirror_parent_index);
	c_animation_in_graph overlay_default_get();
	c_animation_in_graph overlay_get(long set);
	bool overlay_exists();
	c_animation_in_graph overlay_kind_get(long axis);
	bool overlay_play_for_class(c_animation_channel *channel, dword channel_flags, long weapon_class, long weapon_type,
		long set);
	/* the same call with the set before the weapon class, for callers written that way
	   (src/unit_animation_control.cpp) */
	bool overlay_play(c_animation_channel *channel, dword channel_flags, long set, long weapon_class, long weapon_type)
	{
		return overlay_play_for_class(channel, channel_flags, weapon_class, weapon_type, set);
	}
	bool channel_refresh(c_animation_channel *channel, long weapon_class, long weapon_type);
	bool update(animation_event_callback callback, long user, long node_count, s_blend_orientation *orientations,
		s_blend_orientation const *targets);
	c_animation_in_graph overlay_find_for_class(long weapon_class, long weapon_type, long set);
	c_animation_in_graph overlay_find(long set, long weapon_class, long weapon_type)
	{
		return overlay_find_for_class(weapon_class, weapon_type, set);
	}
	c_animation_in_graph overlay_or_animation_get(long weapon_class, long set, long weapon_type);
	bool channel_play_indexed(c_animation_channel *channel, long set, short item_index, short animation_index,
		short *found_item_index, short *found_animation_index);
	__declspec(noinline) bool play_indexed(long set, short item_index, short animation_index, short *found_item_index,
		short *found_animation_index);
	bool play(c_animation_in_graph animation_id, dword channel_flags);
};

/* the overlay of a set, or the set's animation if it has no overlay */
inline c_animation_in_graph animation_state_overlay_or_animation_get(s_animation_state *state, long weapon_class, long set,
	long weapon_type)
{
	return state->overlay_or_animation_get(weapon_class, set, weapon_type);
}

/* the definition of the animation animation_state_overlay_or_animation_get finds, or NULL */
s_animation const *animation_find_weapon_set_entry(s_animation_state *state, long weapon_class, long weapon_type, long set);

/* Moves a channel to a time in seconds; an animation has 30 frames a second. */
void __fastcall animation_channel_set_time(c_animation_channel *channel, real seconds);

/* Returns the length of the channel's animation in seconds, or zero if it has none. */
real __fastcall animation_channel_get_duration(c_animation_channel const *channel);

// Request urgent resources only if the graph lists the mode explicitly.
bool __fastcall animation_can_request_mode(void *animation_state, long mode);

/* If channel 1 is slower, moves its weight a tenth of the way toward the share implied by speed. */
bool __stdcall animation_blend_by_speed(s_animation_state *state, long object_index, vector3f const *velocity);

extern bool g_animation_movement_blend_enabled;

#endif
