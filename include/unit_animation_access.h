/* The animation data of a unit, as src/unit_animation_access.cpp reads it. A unit holds two blocks of it: the
   animation state (animation_state.h), which plays the base animation, and the animation control, whose
   channels and layers add other animations to the base one. The unit stores the offset of each block from its
   own start. */

#ifndef UNIT_ANIMATION_ACCESS_H
#define UNIT_ANIMATION_ACCESS_H

#include "base_definitions.h"
#include "unit_animation_control.h"
#include "animation_graph_lookups.h"
#include "animation_playback_sampling.h"
#include "layout_checks.h"

struct s_animated_unit
{
	long definition_index;
	byte unknown004[0xb3 - 4];
	byte awake_countdown; /* keeps a new object awake; unit_animation_get_timing fails until it is 0 */
	byte unknown0b4[0x12a - 0xb4];
	short animation_state_offset;
	byte unknown12c[0x14c - 0x12c];
	long stance_name; /* a string id that unit_animation_mode_from_stance turns into a mode */
	byte unknown150[0x33e - 0x150];
	short control_offset;
};
CHECK_OFFSET(s_animated_unit, animation_state_offset, 0x12a);
CHECK_OFFSET(s_animated_unit, stance_name, 0x14c);
CHECK_SIZE(s_animated_unit, 0x340);

struct s_animated_unit_header
{
	byte unknown00[8];
	s_animated_unit *unit;
};

// These channels add to the pose. The base animation has its own channels in s_animation_state.
enum
{
	_unit_overlay_action = 0,
	_unit_overlay_offhand = 1,
	_unit_overlay_flinch_or_default = 2,
	k_unit_overlay_channel_count = 3,
	k_unit_ride_overlay_count = 3,
	k_unit_animation_blend_channel_count = 13,
	k_lipsync_sample_count = 12,
	k_periodic_frame_countdown_limit = 7
};

/* A sound adds the first frame of triggered_animation and up to twelve frames of periodic_animation
   to the pose. At zero weight, countdown values 6 through 1 briefly show frame 17 of periodic_animation
   if it exists. */
struct s_unit_animation_periodic_layer
{
	c_animation_in_graph triggered_animation;
	c_animation_in_graph periodic_animation;
	long sound_tag_index;
	real sound_time_seconds;
	real layer_weight;
	signed char frames[k_lipsync_sample_count];
	signed char blend_weights[k_lipsync_sample_count]; /* in units of 1/128 */
};
CHECK_OFFSET(s_unit_animation_periodic_layer, sound_time_seconds, 0xc);
CHECK_OFFSET(s_unit_animation_periodic_layer, frames, 0x14);
CHECK_OFFSET(s_unit_animation_periodic_layer, blend_weights, 0x20);
CHECK_SIZE(s_unit_animation_periodic_layer, 0x2c);

/* A blend of 13 named channels toward one of them. Each channel has two frames of the animation. */
struct s_unit_animation_channel_blend
{
	c_animation_in_graph animation;
	real rate; /* the part of the blend that a tick covers, 0 when no blend runs */
	real progress; /* the ticks since the blend started */
	real target_weight;
	short channel; /* the channel to blend to, NONE to fade all of them out */
	byte weights[k_unit_animation_blend_channel_count]; /* 128 for 1 */
	byte unknown1f;
};
CHECK_OFFSET(s_unit_animation_channel_blend, weights, 0x12);
CHECK_SIZE(s_unit_animation_channel_blend, 0x20);

struct s_unit_animation_control
{
	word : 5;
	word aim_limits_on : 1;
	word look_limits_on : 1;
	word is_playing_hit_reaction : 1;
	word : 8;
	byte countdown; /* Values 6 through 1 mark the periodic frame's display window. */
	char stance_request_delay; /* This counts requests that still return the current mode. */
	real aim_angle_limits[k_aim_limit_count];
	real look_angle_limits[k_aim_limit_count];
	byte unknown24[4];
	long attached_object_index;
	long next_mode;
	s_unit_animation_periodic_layer periodic_layer;
	s_unit_animation_channel_blend channel_blend;
	short first_eye_node_index;
	short second_eye_node_index;
	s_unit_animation_slot slots[k_unit_fade_count];
	long weapon_class;
	long weapon_type;
	c_animation_channel channels[k_unit_overlay_channel_count];
	c_animation_in_graph raised_aim_animation;
	c_animation_in_graph lowered_aim_animation;
	c_animation_in_graph primary_dual_animation;
	c_animation_in_graph secondary_dual_animation;
	c_animation_in_graph primary_grip_animation;
	c_animation_in_graph secondary_grip_animation;
	c_animation_in_graph look_animation;
	c_animation_in_graph overlays[k_unit_ride_overlay_count];
};
CHECK_OFFSET(s_unit_animation_control, aim_angle_limits, 0x4);
CHECK_OFFSET(s_unit_animation_control, look_angle_limits, 0x14);
CHECK_OFFSET(s_unit_animation_control, attached_object_index, 0x28);
CHECK_OFFSET(s_unit_animation_control, next_mode, 0x2c);
CHECK_OFFSET(s_unit_animation_control, periodic_layer, 0x30);
CHECK_OFFSET(s_unit_animation_control, channel_blend, 0x5c);
CHECK_OFFSET(s_unit_animation_control, slots, 0x80);
CHECK_OFFSET(s_unit_animation_control, weapon_class, 0x94);
CHECK_OFFSET(s_unit_animation_control, channels, 0x9c);
CHECK_OFFSET(s_unit_animation_control, raised_aim_animation, 0xfc);
CHECK_OFFSET(s_unit_animation_control, overlays, 0x118);
CHECK_SIZE(s_unit_animation_control, 0x124);

#define ANIMATED_UNIT_GET(index) (((s_animated_unit_header *)g_object_headers->data)[(index) & 0xffff].unit)
#define UNIT_ANIMATION_STATE(unit) ((s_animation_state *)((byte *)(unit) + (unit)->animation_state_offset))
#define UNIT_ANIMATION_CONTROL(unit) ((s_unit_animation_control *)((byte *)(unit) + (unit)->control_offset))
#define ANIMATION_GRAPH_OF(index) ((s_graph_tag *)g_tag_instances[(index) & 0xffff].bytes)

void unit_animation_channel_blend_set_by_name(long unit_index, long name, real weight, real seconds);

/* Requires a periodic animation and either a sound layer weight of at least 0.0001 or a countdown of 1 to
   6 ticks. At zero weight those ticks show frame 17 if it exists. */
bool __fastcall unit_animation_periodic_layer_active(long unit_index);

/* Returns the time of the base animation in seconds, or 0 without one. duration, which may be null, gets
   its length. */
real __fastcall unit_animation_get_elapsed_time(long unit_index, real *duration);

/* Returns the time in seconds of the base animation's first primary event, or -1 if it has none. */
real __fastcall unit_animation_get_event_time(long unit_index);

/* Tells whether a flinch is playing on the control's third channel. That channel also plays an overlay of
   the unit at other times, which does not count. */
bool __fastcall unit_is_playing_hit_reaction(long unit_index);

/* Moves the base animation to a time in seconds from its start, or back from its end with from_end.
   Returns false if no animation plays. */
bool __fastcall unit_animation_seek(long unit_index, real time, bool from_end);

/* Tells where the base animation is relative to its primary event (with primary) or its secondary one: 2
   before the event, 1 from its frame on, 0 if there is no animation or no such event. */
long __fastcall unit_animation_get_event_phase(long unit_index, bool primary);

long __fastcall unit_animation_mode_from_stance(long unit_index, bool alternate, bool no_request);

/* Tells whether the unit's graph has an animation for a mode and set with the unit's weapon. */
bool __fastcall unit_animation_has_action(long unit_index, long mode, long set);

byte __fastcall unit_animation_has_overlay(long unit_index, long mode, long set);
byte __fastcall unit_animation_supports_weapon(long unit_index, long mode, long weapon_class, long weapon_type);

/* Gets the matrix of the root node at the start of the animation for a mode and set. any_weapon looks it
   up for the default weapon class instead of the unit's. Returns false if the graph has no such
   animation. */
bool __fastcall unit_animation_get_start_matrix(
	long unit_index, long mode, long set, long lookup_flags, transform4x3f *matrix, bool any_weapon);

/* Tries an overlay if the base lookup fails. */
bool __fastcall unit_animation_get_timing(
	long unit_index, long mode, long set, short *event_ticks, real *event_distance, short *duration_ticks,
	real *total_distance);

#endif
