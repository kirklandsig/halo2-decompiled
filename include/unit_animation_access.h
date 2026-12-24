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

/* a unit, with the fields that the animation queries read */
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

/* The layer that a playing sound drives. While it is faded in, the first frame of triggered_animation and up
   to twelve frames of periodic_animation are added to the pose. While it is not, one frame of
   periodic_animation shows for a moment each time the control's countdown runs out. */
struct s_unit_animation_periodic_layer
{
	c_animation_in_graph triggered_animation;
	c_animation_in_graph periodic_animation;
	long trigger; /* the tag index of the sound; the weight rises while this is set and falls while it is NONE */
	byte unknown0c[4];
	real weight;
	byte unknown14[0x20 - 0x14];
	signed char blend_weights[12]; /* the weights of the twelve frames, 128 for 1 */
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

/* the animation control, with the fields that the animation queries use */
struct s_unit_animation_control
{
	word : 7;
	word is_playing_hit_reaction : 1;
	word : 8;
	byte countdown; /* ticks until the periodic animation shows again */
	char stance_request_delay; /* calls until unit_animation_mode_from_stance gives a new mode */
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

#endif
