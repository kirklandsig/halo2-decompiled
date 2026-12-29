/* Controls a unit's animations, pose and speech. A clip is a single animation from an
   animation graph, the tag that lists them. The base animation moves the whole unit.
   Overlays play on top of it and add actions and hit reactions. The graph looks up both by mode
   (a stance or seat), weapon class, weapon type and set (an action such as idle).
   unit_animation_advance_channels drives playback each tick. Separate functions turn the eyes,
   advance speech, choose injury and death cries and handle interruptions. */

#ifndef UNIT_ANIMATION_CONTROL_H
#define UNIT_ANIMATION_CONTROL_H

#include "base_definitions.h"

/* A fade gives a layer of the pose more or less weight over time. Each of these has its own.
   Raising a weapon runs its lowering counter backward. */
enum
{
	_fade_weapon_grip,
	_fade_parent_hold,
	_fade_weapon_lowering,
	_fade_look,
	_fade_aim,
	k_unit_fade_count
};

/* The acceleration of a ride moves the rider's pose through one overlay for each axis. */
enum { k_unit_ride_overlay_count = 3 };

/* The first set suppresses fall dialogue. The second applies when a biped rides a living biped.
   Movement selects the other six sets. Animation control uses these names to choose overlays and
   handle the final frame. The numbers 6 through 9 are the direction codes that
   biped_choose_movement_animation in bipeds.cpp turns into the last four sets.
   Nothing in the game's code produces those codes, so which way each one leads is unknown. */
enum
{
	_animation_suppress_fall_dialogue = 0xe0000c3,
	_animation_on_live_biped = 0x1000003c,
	_animation_move_up = 0x800001c,
	_animation_move_down = 0xa00001d,
	_animation_move_direction_6 = 0xd000035,
	_animation_move_direction_7 = 0xc000034,
	_animation_move_direction_8 = 0xd000032,
	_animation_move_direction_9 = 0xc000033
};

/* The first two names identify the eye nodes in the model. The unit definition flags below control
   destruction on death and which layers are updated. */
enum
{
	_unit_first_eye_node = 0x80001a2,
	_unit_second_eye_node = 0x90001a3,
	// A failed death request or the end of a grounded death permits deletion. The host removes replicated copies.
	_unit_destroy_on_death_bit = 1,
	_unit_skip_aim_update_bit = 10,
	_unit_skip_control_update_bit = 11
};

/* Order of the angle limits of an aiming screen, a grid of animation frames for steps of yaw and pitch.
   aim_overlay_get_angle_limits writes them in radians, to the right and down as negative angles. */
enum
{
	_aim_limit_right,
	_aim_limit_left,
	_aim_limit_down,
	_aim_limit_up,
	k_aim_limit_count
};

/* Bits in the first word of s_unit_animation_control (unit_animation_access.h). */
enum
{
	_unit_death_pose_bit = 2,
	_aim_limits_bit = 5,
	_look_limits_bit = 6
};

/* Which weapon unit_animation_play_name plays an action overlay for. The last choice uses the second action
   channel, so that each hand can play an action of its own. The others use the first. */
enum
{
	_action_channel_default = 0, /* the current weapon class and type */
	_action_use_offhand_weapon = 1,
	_action_use_primary_weapon = 2, /* the first of two weapons, by its own class. With one weapon, the same as 0. */
	_action_channel_secondary = 3 /* the offhand weapon */
};

/* The request that unit_animation_advance_channels takes, three longs. The first two ask for a mode and set
   (0 or NONE leaves either unspecified). Two bytes in the last long allow a return to idle and tell
   the stance lookup whether the unit is crouched. */
enum
{
	k_animation_request_mode_word = 0,
	k_animation_request_set_word = 1,
	k_animation_request_words = 3,
	k_animation_allow_idle_byte = 8,
	k_animation_crouched_byte = 9
};

/* The usual time to blend from one pose to the next. */
#define k_action_blend_seconds 0.267f
/* A quarter of that, for a weapon's own actions such as chambering and for letting go of a ride or weapon. */
#define k_animation_quarter_blend_seconds 0.06675f

/* The timer of one fade. The unit keeps one for each of the _fade_ values above.
   It has the layout of s_animation_blend_counter but no constructor. s_blend_counter reads the ticks and curve
   as signed bytes. */
struct s_unit_animation_fade
{
	byte progress_ticks; /* current position, from zero to duration_ticks */
	byte duration_ticks; /* duration rounded to 1 to 127 ticks, minus one. Zero disables the fade. */
	byte curve_type; /* e_animation_blend_curve, quintic for weapon lowering and smoothstep for the other fades */
	byte blend_flags; /* direction and whether the fade has finished */
};

struct s_sound_permutation_choice;
struct transform4x3f;
class c_animation_channel;
struct real_quaternion_transform;

/* Returns the length of a spoken line in ticks. permutation_choice names the recording of the sound
   to measure. Without a sound, an injury cry (priority 12) takes half a second and any other line 1.5. */
short __fastcall dialogue_sound_get_duration_ticks(
	long sound_tag_index, s_sound_permutation_choice const *permutation_choice, short priority);

/* Places the unit's root relative to the object its scripted animation follows.
   Applies that object's first node transform if the object still exists. */
void __stdcall unit_adjust_root_matrix(long unit_index, transform4x3f *matrix);

/* Empties the two channels that play the unit's action overlays. */
void __fastcall unit_animation_stop_overlays(long unit_index);

/* Tells whether the unit has an unfrozen base animation that still runs. While a transition leads into it,
   the transition counts instead. */
bool __fastcall unit_animation_base_is_unfinished(long unit_index);

/* Returns true if the name matches either action overlay's set or the requested base set.
   Only a match on the base set requires a base clip. The graph can supply a different set. */
bool __fastcall unit_animation_is_playing_name(long unit_index, long name);

/* Returns true if the gunner may take control. Opening allows control only before the primary event.
   Closing allows it only from that event on. Without the event both deny control until the clip
   nears its end. A missing clip, a clip at or near its end or unit index NONE allows control. */
bool __fastcall unit_animation_allows_gunner(long unit_index);

/* Raises the weapon so an actor may fire. The requested fade time is in seconds,
   rounded to ticks and capped at 127 ticks. A new fade starts one tick along.
   Changing direction or duration rescales progress. One tick or less after rounding
   counts as raised. Ignores unit index NONE. */
void __fastcall unit_animation_raise_weapon(long unit_index, real seconds);

/* Lowers the weapon to prevent an actor from firing. The requested fade time is in seconds,
   rounded to ticks and capped at 127 ticks. A new fade starts one tick along.
   Changing direction or duration rescales progress. One tick or less after rounding
   leaves the weapon raised. Ignores unit index NONE. */
void __fastcall unit_animation_lower_weapon(long unit_index, real seconds);

/* Returns 1 if the fade is disabled or has finished raising the weapon, otherwise 0.
   An actor needs 1 to fire. No aiming clip is required. */
long __fastcall unit_animation_is_weapon_raised(long unit_index);

/* Returns 1 if the fade has finished lowering the weapon, otherwise 0.
   A lowered weapon prevents an actor from firing even without an aiming clip. */
long __fastcall unit_animation_is_weapon_lowered(long unit_index);

/* Reset the unit's animation control: clear overlays, fades and weapon names and find the eye nodes. */
void __stdcall unit_animation_reset(long unit_index);

/* Tries to put the unit back on its model's own animation graph after a script used another one.
   Also clears the stance delay. If the graphs differ, resets animation control even on failure. */
void __fastcall unit_animation_restore_model_graph(long unit_index);

/* Requests a base animation. Returns true if a clip starts or flags allow the names alone.
   A missing clip or a wait for a transition otherwise returns false.
   Passing _string_id_current for both mode and set skips lookup, keeps the weapons and returns true.
   Passing the actual current mode and set names requests a restart of the clip.
   Without a transition or channel reset, the same set keeps its progress and its mirror reverses it.
   Reversal takes precedence. On success, force refreshes channels and overlays and requests
   at least blend seconds of blending when allowed. flags takes the k_animation_set_* flags of
   animation_state.h. */
bool __stdcall unit_animation_base_change(
	long unit_index, long mode, long weapon_class, long weapon_type, long set, real blend, bool force,
	long flags);

/* Stops the first action overlay with this set name or, if only the base clip was requested by it, asks for
   the default set instead. Returns true if either matched, even if the default set fails to start.
   The base match compares the requested set, although the graph can supply a different one. */
bool __fastcall unit_animation_stop_name(long unit_index, long name);

/* Plays the set with this name, as an action overlay if the graph has one, otherwise as the base
   animation. Returns true if the overlay starts, the current base request already has that name
   or the base change succeeds. A matching base request needs a clip, but the graph can supply
   a different set. On success, output can receive the channel. overlay_weapon_choice is
   _action_channel_default or one of the choices listed with it. blend is in seconds. */
bool __stdcall unit_animation_play_name(
	long unit_index, long name, real blend, c_animation_channel **output, long overlay_weapon_choice);

/* Requests a base mode and set with the current weapon and returns true if unit_animation_base_change
   accepts the request. That function also defines the meaning of blend and flags. */
bool __fastcall unit_animation_set_mode(long unit_index, real blend, long flags, long mode, long set);

/* Returns the requested base set even when the graph supplies idle instead.
   Returns NONE without a base clip, even if an action overlay is playing. */
long __fastcall unit_animation_get_name(long unit_index);

/* Requests animations for the primary weapon if primary is true or the offhand weapon otherwise.
   Normally returns true even if the graph lookup fails and no clip starts.
   Dropping the offhand with _string_id_default requests the saved class, which the graph may replace.
   An offhand request that changes the class to dual returns false because the unit tries to refresh
   the offhand channel it just cleared. A dead unit returns true without a change. */
bool __fastcall unit_animation_set_weapon(long unit_index, long weapon_type, long weapon_class, bool primary);

/* Plays the named clip of a graph for a script and returns true if it starts, as an action overlay
   or as the base animation, whichever its type calls for. The unit changes to that graph.
   For a nonlooping base clip, hold_last_pose requests a freeze on the last frame
   instead of releasing the unit when the clip ends.
   A failed graph change can end the previous scripted animation. */
bool __fastcall unit_animation_play_from_graph(
	long animation_graph_index, long unit_index, long animation_name, bool loop, bool hold_last_pose);

/* Returns true if a new action must wait for the animation that plays. The first action overlay can
   override the decision for the base animation or a seat change. Some sets let a player interrupt on
   the base animation's interrupt event (_animation_event_interrupt). Others require a player holding
   a primary weapon with neither weapon timer running. */
bool __stdcall unit_animation_blocks_new_action(long unit_index);

/* Adds both action channels, a flinch or default overlay, dual weapon poses, a fallback overlay
   driven by sound, ride acceleration, aim, look and grips to the base pose, in that order.
   The periodic animation supplies lip poses selected by the sound. The sound fallback
   applies only when that animation is absent. */
void __stdcall unit_adjust_node_orientations(
	long unit_index, dword const *node_mask, long node_count, real_quaternion_transform *transforms);

/* Pulls the unit's limbs toward its ride and weapon. Each hold fades in over 0.267 seconds
   and out over a quarter of that, rounded to ticks. Reversing rescales progress.
   With two weapons, the pull toward the primary weapon fades out.
   The remaining weight still pulls the limbs toward it during the fade. */
void __stdcall unit_adjust_node_matrices(long unit_index, long node_count, transform4x3f *nodes);

/* Requests a spoken line and returns true if the unit accepts it for playback.
   The fallback is an index in the global dialogue table. It comes first in the list of arguments
   but counts only when entry_index is NONE. Returns false if the line is missing or cannot
   interrupt the current one. context can point to an s_vocalization_context or be NULL. */
bool __fastcall unit_dialogue_submit_fallback_then_entry(
	short fallback_index, short entry_index, long unit_index, long priority, void const *context);

/* Requests a spoken line and returns true if the unit accepts it. Uses fallback_index only when
   entry_index is NONE. This exchanges the first two arguments of unit_dialogue_submit_fallback_then_entry. */
bool __fastcall unit_dialogue_request_entry(
	short entry_index, short fallback_index, long unit_index, long priority, void const *context);

/* Selects an injury or death cry and returns true if the unit accepts it for playback.
   Death cries bypass the delays between injury cries. */
bool __fastcall unit_dialogue_react_to_damage(
	long unit_index, bool killed_outright, real recent_body_damage, real recent_shield_damage,
	long damage_definition_index, bool was_lethal);

/* Makes a sound that already plays on a living unit its current spoken line, with priority 14, so that
   no lesser line starts over it. The unit does not gesture, look at anyone or pause for it. */
void __stdcall unit_dialogue_adopt_sound(long unit_index, long sound_tag_index, long playing_sound_index);

/* Turns each available eye toward the requested point, which takes precedence over following
   the first active local player's camera. Requires eye tracking, animation control, a base clip
   and a head marker to limit yaw and pitch. node_mask may be null or select nodes by bit. */
void __fastcall unit_eyes_look_at_target(
	long unit_index, dword const *node_mask, long node_count, transform4x3f *nodes);

/* Advances speech and injury cry timers one tick. The first tick tries to start a pending sound.
   Notifies listeners when the delay expires or the pause after the sound ends, whichever comes first. */
void __fastcall unit_dialogue_spoken_line_advance(long unit_index);

/* Advances animations one tick and returns true if a channel, fade, sound layer or blend reports activity.
   Applies the request where allowed. See k_animation_request_words for its layout.
   For sets other than zero or NONE, including _string_id_current, allow_idle lets a turn,
   opening, closing or squad spawn return to idle. First-channel smash and grenade overlays
   and certain melee overlays allow idle regardless. A grounded death can delete the unit when it ends. */
bool __stdcall unit_animation_advance_channels(long unit_index, long *animation_request);

/* Plays the flinch or death animation for a hit. Returns true if an indexed clip starts or the unit
   accepts the base set, which can suffice even if no clip starts. type is a reaction from 0 to 7
   (see damage_report.h). An indexed reaction selects a clip by hit side (0 to 3) and variant
   (0 to 10), with substitutes for missing clips.
   The caller must supply played_indexed_animation. It receives true only if an indexed clip
   starts. The optional side_out and variant_out receive the values found by the lookup,
   even if that clip fails to start. */
bool __fastcall unit_animation_play_hit_reaction(
	long unit_index, long type, short side, short variant, bool *played_indexed_animation,
	short *side_out, short *variant_out);

/* Sets whether the unit's eyes follow the camera of the first active local player. That needs both eye nodes,
   and without them the request is cleared. An explicit eye target takes precedence over the camera. */
void unit_eyes_set_follow_player(long unit_index, bool follow_player);

#endif
