/* The animation data of a unit, as src/unit_animation_access.cpp reads it. A unit holds two blocks of it: the
   animation state (animation_state.h), which plays the base animation, and the animation control, whose
   channels and layers add other animations to the base one. The unit stores the offset of each block from its
   own start. */

#ifndef UNIT_ANIMATION_ACCESS_H
#define UNIT_ANIMATION_ACCESS_H

#include "base_definitions.h"
#include "animation_graph_lookups.h"
#include "animation_playback_sampling.h"
#include <stddef.h>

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
typedef char assert_animated_unit_state[(offsetof(s_animated_unit, animation_state_offset) == 0x12a) ? 1 : -1];
typedef char assert_animated_unit_stance[(offsetof(s_animated_unit, stance_name) == 0x14c) ? 1 : -1];
typedef char assert_animated_unit_size[(sizeof(s_animated_unit) == 0x340) ? 1 : -1];

struct s_animated_unit_header
{
	byte unknown00[8];
	s_animated_unit *unit;
};

/* A sound adds the first frame of triggered_animation and up to twelve frames of periodic_animation
   to the pose. At zero weight, countdown values 6 through 1 briefly show frame 17 of periodic_animation
   if it exists. */
struct s_unit_animation_periodic_layer
{
	c_animation_in_graph triggered_animation;
	c_animation_in_graph periodic_animation;
	long trigger; /* the tag index of the sound; the weight rises while this is set and falls while it is NONE */
	byte unknown0c[4];
	real weight;
	byte unknown14[0x20 - 0x14];
	signed char blend_weights[12]; /* Each signed weight is in units of 1/128. */
};
typedef char assert_unit_animation_periodic_layer_size[(sizeof(s_unit_animation_periodic_layer) == 0x2c) ? 1 : -1];

/* A blend of 13 named channels toward one of them. Each channel has two frames of the animation. */
struct s_unit_animation_channel_blend
{
	c_animation_in_graph animation;
	real rate; /* the part of the blend that a tick covers, 0 when no blend runs */
	real progress; /* the ticks since the blend started */
	real target_weight;
	short channel; /* the channel to blend to, NONE to fade all of them out */
	byte weights[13]; /* 128 for 1 */
	byte unknown1f;
};
typedef char assert_unit_animation_channel_blend_size[(sizeof(s_unit_animation_channel_blend) == 0x20) ? 1 : -1];

enum
{
	k_unit_animation_blend_channel_count = 13
};

struct s_unit_animation_control
{
	word : 7;
	word is_playing_hit_reaction : 1;
	word : 8;
	byte countdown; /* Values 6 through 1 mark the periodic frame's display window. */
	char stance_request_delay; /* This counts requests that still return the current mode. */
	byte unknown04[0x30 - 4];
	s_unit_animation_periodic_layer periodic_layer;
	s_unit_animation_channel_blend channel_blend;
	byte unknown7c[0x9c - 0x7c];
	c_animation_channel channels[3];
};
typedef char assert_unit_animation_control_periodic[(offsetof(s_unit_animation_control, periodic_layer) == 0x30) ? 1 : -1];
typedef char assert_unit_animation_control_blend[(offsetof(s_unit_animation_control, channel_blend) == 0x5c) ? 1 : -1];
typedef char assert_unit_animation_control_channels[(offsetof(s_unit_animation_control, channels) == 0x9c) ? 1 : -1];
typedef char assert_unit_animation_control_size[(sizeof(s_unit_animation_control) == 0xfc) ? 1 : -1];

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
bool __fastcall unit_animation_control_channel_playing(long unit_index);

/* Moves the base animation to a time in seconds from its start, or back from its end with from_end.
   Returns false if no animation plays. */
bool __fastcall unit_animation_seek(long unit_index, real time, bool from_end);

/* Tells where the base animation is relative to its primary event (with first) or its secondary one: 2
   before the event, 1 from its frame on, 0 if there is no animation or no such event. */
long __fastcall unit_animation_get_event_phase(long unit_index, bool first);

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
	long unit_index, long mode, long set, short *event_ticks, real *distance, short *duration_ticks,
	real *event_distance);

#endif
