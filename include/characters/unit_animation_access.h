/* The two animation blocks of a unit and questions about them. A unit plays its base pose on the animation state.
   Its animation control adds actions, weapon poses, flinches, speech and movement from a vehicle.
   The unit's graph is the tag that lists its animations. It finds one by a mode, such as crouched or flying,
   a weapon class, a weapon type and a set, which names the action. All four are string IDs.
   For base animations, _string_id_current uses the stored name or its default if missing.
   _string_id_default selects the default mode, the default weapon class or _string_id_any for the weapon type.
   The graph can replace the weapon class for that type unless the class is dual. */

#ifndef UNIT_ANIMATION_ACCESS_H
#define UNIT_ANIMATION_ACCESS_H

#include "base_definitions.h"
#include "unit_animation_control.h"
#include "animation_graph_lookups.h"
#include "animation_playback_sampling.h"
#include "layout_checks.h"

/* Overlay channels and limits for the channel blend and sound layer.
   Overlays play on top of the base animation. The first two channels play actions, the last a flinch
   or the default overlay. */
enum
{
	_unit_overlay_action = 0,
	_unit_overlay_offhand = 1,
	_unit_overlay_flinch_or_default = 2,
	k_unit_overlay_channel_count = 3,
	k_unit_animation_blend_channel_count = 13,
	k_lipsync_sample_count = 12,
	k_periodic_frame_countdown_limit = 7
};

/* The part of a unit that its animation uses. Both animation blocks start at byte offsets from the start of
   the unit. */
struct s_animated_unit
{
	long definition_index;
	byte unknown004[0xb3 - 4];
	byte awake_countdown; /* ticks a new unit must stay awake before timing queries can succeed */
	byte unknown0b4[0x12a - 0xb4];
	short animation_state_offset; /* NONE without an animation state */
	byte unknown12c[0x14c - 0x12c];
	long stance_name; /* a string id that unit_animation_mode_from_stance turns into a mode */
	byte unknown150[0x33e - 0x150];
	short control_offset;
};
CHECK_OFFSET(s_animated_unit, animation_state_offset, 0x12a);
CHECK_OFFSET(s_animated_unit, stance_name, 0x14c);
CHECK_SIZE(s_animated_unit, 0x340);

/* Entry in g_object_headers for an animated unit. */
struct s_animated_unit_header
{
	byte unknown00[8];
	s_animated_unit *unit;
};

/* The sound layer moves a unit's lips with its speech. A sound adds the first frame of triggered_animation and
   up to twelve frames of periodic_animation to the pose. At zero weight, periodic_frame_countdown values 6 through 1
   briefly show frame 17 of periodic_animation if it exists. In unit_animation_layer_sampling.cpp,
   s_sound_animation_view splits out the index and tag, and s_sound_animation_sample_tables starts at frames
   and reads both arrays as char. */
struct s_unit_animation_periodic_layer
{
	c_animation_in_graph triggered_animation;
	c_animation_in_graph periodic_animation;
	long sound_tag_index; /* NONE lets the sound layer fade away */
	real sound_time_seconds;
	real layer_weight; /* 0 to 1 for the whole layer */
	signed char frames[k_lipsync_sample_count]; /* frames chosen by the strongest sound curves */
	signed char blend_weights[k_lipsync_sample_count]; /* in units of 1/128 */
};
CHECK_OFFSET(s_unit_animation_periodic_layer, sound_time_seconds, 0xc);
CHECK_OFFSET(s_unit_animation_periodic_layer, frames, 0x14);
CHECK_OFFSET(s_unit_animation_periodic_layer, blend_weights, 0x20);
CHECK_SIZE(s_unit_animation_periodic_layer, 0x2c);

/* The unit blends toward one of 13 named channels. Each occupies two frames of the same animation. */
struct s_unit_animation_channel_blend
{
	c_animation_in_graph animation;
	real rate; /* the part of the blend that a tick covers, 0 when no blend runs */
	real progress; /* the ticks since the blend started */
	real target_weight;
	short channel; /* the channel to blend to, NONE to fade all of them out, 255 after they are cleared at once */
	byte weights[k_unit_animation_blend_channel_count]; /* 128 for 1 */
	byte unknown1f;
};
CHECK_OFFSET(s_unit_animation_channel_blend, weights, 0x12);
CHECK_SIZE(s_unit_animation_channel_blend, 0x20);

/* Each unit keeps one control block alongside its base animation. Aim is relative to the unit's
   facing and look is relative to aim. Both limits run right, left, down and up in radians.
   Each entry of fades times one fade. The view in unit_animation_control.cpp stores the delay as an unsigned
   byte and the limits as longs. The reset in unit_animation_layers.cpp groups the cached poses
   into an array. The view in unit_script_functions.cpp covers the flags and attached_object_index. */
struct s_unit_animation_control
{
	word playing_impulse : 1;
	word has_ride_overlays : 1;
	word holds_death_pose : 1;
	word : 2;
	word aim_limits_on : 1;
	word look_limits_on : 1;
	word is_playing_hit_reaction : 1;
	word releases_on_end : 1;
	word : 7;
	byte periodic_frame_countdown; /* held at 255 during fade-out, then counts down and restarts at 30 to 254 ticks */
	char stance_request_delay; /* This counts requests that still return the current mode. */
	real aim_angle_limits[k_aim_limit_count];
	real look_angle_limits[k_aim_limit_count];
	byte unknown24[4];
	long attached_object_index; /* object the scripted animation follows, or NONE */
	long next_mode; /* NONE leaves the requested mode alone */
	s_unit_animation_periodic_layer periodic_layer;
	s_unit_animation_channel_blend channel_blend;
	short first_eye_node_index; /* either eye can be NONE if its node is missing */
	short second_eye_node_index;
	s_unit_animation_fade fades[k_unit_fade_count];
	long saved_primary_weapon_class; /* original class of the first weapon when holding two, otherwise NONE */
	long offhand_weapon_type; /* type of the offhand weapon, otherwise NONE */
	c_animation_channel channels[k_unit_overlay_channel_count];
	c_animation_in_graph raised_aim_animation;
	c_animation_in_graph lowered_aim_animation;
	c_animation_in_graph primary_dual_animation;
	c_animation_in_graph secondary_dual_animation;
	c_animation_in_graph primary_grip_animation;
	c_animation_in_graph secondary_grip_animation;
	c_animation_in_graph look_animation;
	c_animation_in_graph ride_overlays[k_unit_ride_overlay_count]; /* one for each axis of the ride's acceleration */
};
CHECK_OFFSET(s_unit_animation_control, aim_angle_limits, 0x4);
CHECK_OFFSET(s_unit_animation_control, look_angle_limits, 0x14);
CHECK_OFFSET(s_unit_animation_control, attached_object_index, 0x28);
CHECK_OFFSET(s_unit_animation_control, next_mode, 0x2c);
CHECK_OFFSET(s_unit_animation_control, periodic_layer, 0x30);
CHECK_OFFSET(s_unit_animation_control, channel_blend, 0x5c);
CHECK_OFFSET(s_unit_animation_control, fades, 0x80);
CHECK_OFFSET(s_unit_animation_control, saved_primary_weapon_class, 0x94);
CHECK_OFFSET(s_unit_animation_control, channels, 0x9c);
CHECK_OFFSET(s_unit_animation_control, raised_aim_animation, 0xfc);
CHECK_OFFSET(s_unit_animation_control, ride_overlays, 0x118);
CHECK_SIZE(s_unit_animation_control, 0x124);

/* The unit at an object index, its two animation blocks, and the graph at a tag index. */
#define ANIMATED_UNIT_GET(index) \
	(((s_animated_unit_header *)g_object_headers->data)[(index) & k_record_pool_index_mask].unit)
#define UNIT_ANIMATION_STATE(unit) ((s_animation_state *)((byte *)(unit) + (unit)->animation_state_offset))
#define UNIT_ANIMATION_CONTROL(unit) ((s_unit_animation_control *)((byte *)(unit) + (unit)->control_offset))
#define ANIMATION_GRAPH_OF(index) ((s_graph_tag *)g_tag_instances[(index) & k_animation_graph_index_mask].bytes)

/* Blends to the named channel over seconds. The default name and unknown names fade out every channel. */
void unit_animation_channel_blend_set_by_name(long unit_index, long name, real weight, real seconds);

/* Tells whether the sound layer, which moves the lips with speech, is active. It needs a periodic animation and
   either a layer weight of at least 0.0001 or a countdown of 1 to 6 ticks. At zero weight those ticks show
   frame 17 if it exists. */
bool __fastcall unit_animation_periodic_layer_active(long unit_index);

/* Returns the base animation's position and optionally its full duration in seconds.
   Both are zero without a clip. */
real __fastcall unit_animation_get_elapsed_time(long unit_index, real *duration);

/* Returns the time in seconds of the base animation's first primary event, which marks a moment such as a blow,
   or -1 if it has none. */
real __fastcall unit_animation_get_event_time(long unit_index);

/* Tells whether a flinch is playing on the control's third channel. That channel also plays an overlay of
   the unit at other times, which does not count. */
bool __fastcall unit_is_playing_hit_reaction(long unit_index);

/* Moves the base animation to a time in seconds from its start, or back from its end with from_end.
   Clamps to the clip and updates the remaining events without reporting any. Returns false
   if there is no base clip. */
bool __fastcall unit_animation_seek(long unit_index, real time, bool from_end);

/* Tells whether the base animation has reached its primary or secondary event, by the nearest whole frame. Returns
   _before_animation_event, _animation_event_reached from the event frame onward, or _animation_event_absent
   without a clip or event. */
long __fastcall unit_animation_get_event_phase(long unit_index, bool primary);

/* Chooses the animation mode for the unit's stance. Unknown stances keep the current mode. crouched selects a
   crouch for the default and after-script stances. After the first change, four requests for a different mode
   preload it while returning the current one. Vertical movement and no_request skip this delay. */
long __fastcall unit_animation_mode_from_stance(long unit_index, bool crouched, bool no_request);

/* Tells whether the unit's graph has an animation for a mode and set with the unit's weapon. */
bool __fastcall unit_animation_has_action(long unit_index, long mode, long set);

/* Tells whether the unit's graph has an overlay for a mode and set with the unit's weapon. For the current mode,
   a unit without an active stance uses the default mode. */
byte __fastcall unit_animation_has_overlay(long unit_index, long mode, long set);

/* Tells whether the unit can hold a weapon in a mode, which takes an idle animation for the weapon's class and
   type. */
byte __fastcall unit_animation_supports_weapon(long unit_index, long mode, long weapon_class, long weapon_type);

/* Gets the matrix of the root node at the first frame of the animation for a mode and set. The search uses the
   default weapon type. It uses the unit's weapon class unless use_default_weapon_class selects the default
   class. lookup_flags are the k_animation_set_* flags. Returns false if the lookup finds no clip. */
bool __fastcall unit_animation_get_start_matrix(
	long unit_index, long mode, long set, long lookup_flags, transform4x3f *matrix, bool use_default_weapon_class);

/* Gets the ticks to the primary event and to the end of the requested base clip or, failing that, of an overlay
   in the current stance. Both tick outputs are required. The optional distances sum one movement value per
   frame, which can mix axes and turns. Without a primary event, event_ticks is NONE and event_distance is
   zero. A missing clip or an unfinished awake countdown returns false and leaves the outputs alone. */
bool __fastcall unit_animation_get_timing(
	long unit_index, long mode, long set, short *event_ticks, real *event_distance, short *duration_ticks,
	real *total_distance);

#endif
