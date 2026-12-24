/* ANIMATION_STATE.H: the object that drives three animation channels of one
   graph (src/animation_state.cpp) */

#ifndef ANIMATION_STATE_H
#define ANIMATION_STATE_H

#include "base_definitions.h"
#include "animation_playback_sampling.h"

struct rigid_transform_scaled;
struct s_blend_orientation;

/* a 4 byte state at +0x60 and +0x64 of the animation state */
struct s_animation_bits
{
	byte current_tick;
	byte count;
	byte curve_type;
	byte state_bits;

	s_animation_bits() : current_tick(0), count(0), curve_type(0), state_bits(0) {}
};

/* the names an animation is looked up by */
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

struct s_animation_state
{
	c_animation_channel channels[3];
	s_animation_bits unknown60;
	s_animation_bits pose_blend;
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
	real movement_blend;
	vector3f transition_offset;

	s_animation_state();
	void reset();
	void names_resolve(s_animation_names *names, long mode, long weapon_class, long weapon_type, long set);
	bool animation_lookup(s_animation_names *names, s_animation_names *found, long mode, long weapon_class,
		long weapon_type, long set, long lookup_flags, c_animation_in_graph *result);
	c_animation_in_graph transition_lookup(long set, long mode, long weapon_class, long weapon_type, long *transition_set);
	c_animation_in_graph transition_find(long mode, long set, bool *blend);
	void transition_offset_compute();
	bool animation_set(long mode, long weapon_class, long weapon_type, long set, long state_flags, long channel_flags);
	bool initialize(long graph_tag_index, long model_tag_index, bool flag);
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
	bool channel_start(c_animation_channel *channel, c_animation_in_graph animation_id, long unknown08, char unknown0c,
		char unknown0d, char unknown0e, dword channel_flags);
	void translation_apply(s_animation_node_orientation *orientation, real scale);
	void resources_request(long mode, long weapon_class, long weapon_type, bool urgent, bool other);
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
	void sample(long unused1, real weight, dword const *node_mask, real_quaternion_transform *transforms, long unused5,
		long unused6, long node_count);
	void movement_rate_get(long object_index, vector3f *vector, real *value);
	bool velocity_get(vector3f *delta, vector3f *velocity);
	c_animation_in_graph animation_get(long set, long weapon_class, long weapon_type);
	bool pairs_iterate(s_graph_pair_iterator *iterator);
	void nodes_compute_mirrored(transform4x3f *matrices, rigid_transform_scaled const *orientations,
		transform4x3f const *root, short mirrored_node_index, short mirror_parent_index);
	c_animation_in_graph overlay_default_get();
	c_animation_in_graph overlay_get(long set);
	bool overlay_exists();
	c_animation_in_graph overlay_kind_get(long kind);
	bool overlay_play_for_class(c_animation_channel *channel, dword channel_flags, long weapon_class, long weapon_type,
		long set);
	/* the same call with the set before the weapon class, for callers written that way (src/unit_animation_control.cpp) */
	bool overlay_play(c_animation_channel *channel, dword channel_flags, long set, long weapon_class, long weapon_type)
	{
		return overlay_play_for_class(channel, channel_flags, weapon_class, weapon_type, set);
	}
	bool channel_refresh(c_animation_channel *channel, long weapon_class, long weapon_type);
	bool update(animation_event_callback callback, long user, long node_count, s_blend_orientation *orientations,
		s_blend_orientation const *targets);
	c_animation_in_graph overlay_find_for_class(long weapon_class, long weapon_type, long set);
	/* the same lookup with the set first, for callers written that way (src/vehicles.cpp) */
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

/* an overlay of the set, or else its animation (0x1cbad0), and that animation's
   definition (animation_find_weapon_set_entry, first_person_users.cpp calls it) */
inline c_animation_in_graph animation_state_overlay_or_animation_get(s_animation_state *state, long weapon_class, long set,
	long weapon_type)
{
	return state->overlay_or_animation_get(weapon_class, set, weapon_type);
}
s_animation const *animation_find_weapon_set_entry(s_animation_state *state, long weapon_class, long weapon_type, long set);

#endif
