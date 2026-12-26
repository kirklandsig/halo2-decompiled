/* A unit changes stance, plays actions and reacts to hits on its base animation and overlays.
   Each tick also advances its grip, aim, gaze and spoken line. */

#ifndef UNIT_ANIMATION_CONTROL_H
#define UNIT_ANIMATION_CONTROL_H

#include "base_definitions.h"

/* Each layer has its own fade. Raising a weapon runs its lowering counter backwards. */
enum
{
	_fade_weapon_grip,
	_fade_parent_hold,
	_fade_weapon_lowering,
	_fade_look,
	_fade_aim,
	k_unit_fade_count
};

/* Movement selects these sets. Animation control uses them to choose overlays and handle the final frame. */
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

/* The unit definition controls which layers are updated. */
enum
{
	_unit_first_eye_node = 0x80001a2,
	_unit_second_eye_node = 0x90001a3,
	_unit_destroy_without_death_animation_bit = 1,
	_unit_skip_aim_update_bit = 10,
	_unit_skip_control_update_bit = 11
};

/* aim_overlay_get_angle_limits writes yaw first, then pitch, in radians. */
enum
{
	_aim_limit_right,
	_aim_limit_left,
	_aim_limit_down,
	_aim_limit_up,
	k_aim_limit_count
};

/* Bits in the animation control word. */
enum
{
	_unit_death_pose_bit = 2,
	_aim_limits_bit = 5,
	_look_limits_bit = 6
};

/* Only this selection plays the offhand weapon on the second action channel. */
enum
{
	_action_channel_secondary = 3
};

/* The first two longs request a mode and set (0 or NONE leaves either unspecified).
   Two bytes in the last long allow a return to idle and tell the stance lookup whether the unit is crouched. */
enum
{
	k_animation_request_words = 3,
	k_animation_allow_idle_byte = 8,
	k_animation_crouched_byte = 9
};

#define k_action_blend_seconds 0.267f
#define k_weapon_blend_seconds 0.06675f

/* The unit keeps one counter per fade, without the constructor of s_animation_blend_counter.
   s_blend_counter reads the ticks and curve as signed bytes. */
struct s_unit_animation_slot
{
	byte progress_ticks; /* current position, from zero to duration_ticks */
	byte duration_ticks; /* duration rounded to 1 to 127 ticks, minus one. Zero disables the fade. */
	byte curve_type; /* quintic for weapon lowering, cubic for the other fades */
	byte blend_flags; /* direction and whether the fade has finished */
};

struct s_sound_permutation_choice;
struct transform4x3f;
class c_animation_channel;
struct real_quaternion_transform;

/* Returns the length of a spoken line in ticks. A line without a sound takes half a second with priority
   12 and 1.5 seconds with any other. */
short __fastcall dialogue_sound_get_duration_ticks(
	long definition_index, s_sound_permutation_choice const *reference, short priority);

/* Moves the root of a unit into the frame of the object that its scripted animation is attached to, if
   any. */
void __stdcall unit_adjust_root_matrix(long unit_index, transform4x3f *matrix);

/* Empties the two channels that play the unit's action overlays. */
void __fastcall unit_animation_stop_overlays(long unit_index);

/* Requires a base clip and an unfrozen state. If a transition exists, test whether it is still
   running. Otherwise test the base channel. */
bool __fastcall unit_animation_base_is_unfinished(long unit_index);

/* Tells whether an action overlay or the base animation of the unit has the given name. */
bool __fastcall unit_animation_is_playing_name(long unit_index, long name);

/* During opening, allow control only before the primary event. During closing, allow it only
   once the event is reached. Without the event both deny control. NONE allows control. */
bool __fastcall unit_animation_allows_gunner(long unit_index);

/* Fade to the aiming pose that permits fire over the given seconds. Ignore unit index NONE. */
void __fastcall unit_animation_raise_weapon(long unit_index, real seconds);

/* Fade to the pose that prevents fire over the given seconds. Ignore unit index NONE. */
void __fastcall unit_animation_lower_weapon(long unit_index, real seconds);

/* A fully raised weapon or a disabled fade counts as raised. */
long __fastcall unit_animation_is_weapon_raised(long unit_index);

/* Tells whether the unit is fully in its second aiming pose, in which an actor does not fire. */
long __fastcall unit_animation_is_weapon_lowered(long unit_index);

/* Clear overlays, fades and weapon names and find the eye nodes. */
void __stdcall unit_animation_reset(long unit_index);

/* Clear the stance delay. If the model uses a different graph, switch back to it and reset the control. */
void __fastcall unit_animation_restore_model_graph(long unit_index);

/* Pass flags to animation_set. Without a transition, keep progress for the same set and reverse
   it for its mirror. Requesting both the current mode and current set succeeds without starting
   a clip. force refreshes channels and overlays and requests at least blend seconds of blending
   when allowed, even without a change. */
bool __stdcall unit_animation_base_change(
	long unit_index, long mode, long weapon_class, long weapon_type, long set, real blend, bool force,
	long flags);

/* Stops the first matching action overlay or requests the default set if the base animation matches.
   Returns whether a name matched, even if the change to the default set fails. */
bool __fastcall unit_animation_stop_name(long unit_index, long name);

/* Try an overlay, then keep or start the named base animation. On success output can receive the channel.
   Mode 0 uses the current weapon, 2 the primary of a pair, and 1 and 3 the offhand. Only 3 uses the second
   overlay channel. blend is in seconds. */
bool __stdcall unit_animation_play_name(
	long unit_index, long name, real blend, c_animation_channel **output, long mode);

/* Change the base mode and set with the current weapon. blend and flags follow unit_animation_base_change. */
bool __fastcall unit_animation_set_mode(long unit_index, real blend, long flags, long mode, long set);

/* Returns the set of the unit's base animation, or NONE while it plays nothing. */
long __fastcall unit_animation_get_name(long unit_index);

/* The default offhand type restores the original weapon class. Switching to two weapons can
   return false after changing class because the unit tries to refresh the offhand channel it
   just cleared. A dead unit returns true without a change. */
bool __fastcall unit_animation_set_weapon(long unit_index, long weapon_type, long weapon_class, bool primary);

/* Plays a scripted animation from the requested graph as a base animation or overlay.
   For a nonlooping base animation, hold_last_pose keeps the last pose instead of releasing the unit when
   the animation ends. */
bool __fastcall unit_animation_play_from_graph(
	long animation_graph_index, long unit_index, long animation_name, bool loop, bool hold_last_pose);

/* Action overlays can override the base animation and seat restrictions. Depending on the set,
   a player may interrupt at event 4 or when both weapon timers have expired. */
bool __stdcall unit_animation_blocks_new_action(long unit_index);

/* Adds both action channels, a flinch or default overlay, dual weapon poses, sound, ride acceleration,
   aim, look and grips to the base pose, in that order. */
void __stdcall unit_adjust_node_orientations(
	long unit_index, dword const *node_mask, long node_count, real_quaternion_transform *transforms);

/* Fades the hold of the unit's limbs on its vehicle and its weapon in over 0.267 seconds or out over a
   quarter of that, and pulls the limbs to both. A unit with two weapons does not reach for one with its
   other hand. */
void __stdcall unit_adjust_node_matrices(long unit_index, long node_count, transform4x3f *nodes);

/* Use the fallback only when entry_index is NONE. Return false if the line is missing or cannot
   interrupt the current line. context can point to an s_vocalization_context or be NULL. */
bool __fastcall unit_dialogue_submit_fallback_then_entry(
	short fallback_index, short entry_index, long unit_index, long priority, void const *context);

/* Same interruption and fallback rules, with the requested entry first. */
bool __fastcall unit_dialogue_request_entry(
	short entry_index, short fallback_index, long unit_index, long priority, void const *context);

/* Return whether the unit started a cry. Death cries bypass the delays between injury cries. */
bool __fastcall unit_dialogue_react_to_damage(
	long unit_index, bool killed_outright, real recent_body_damage, real recent_shield_damage,
	long definition_index, bool was_lethal);

/* Makes a sound that already plays on the unit its current spoken line, with priority 14, so that the unit
   acts it out and no lesser line starts over it. */
void __stdcall unit_dialogue_adopt_sound(long unit_index, long sound_tag_index, long playing_sound_index);

/* Turns the unit's two eye nodes toward the point it was told to look at, or toward the camera of the
   first local player if the unit's eyes follow the player. node_mask, which may be null, holds a bit
   for each node to compute. */
void __fastcall unit_eyes_look_at_target(
	long unit_index, dword const *node_mask, long node_count, transform4x3f *nodes);

/* Starts a pending sound on the first tick and notifies listeners after the delay or at line end,
   whichever comes first. */
void __fastcall unit_dialogue_spoken_line_advance(long unit_index);

/* Advance one tick. Only an explicit set makes the allow_idle byte count. It permits a return
   to idle during a turn, opening, closing or squad spawn. Return true while a channel, fade or
   layer reports activity. */
bool __stdcall unit_animation_advance_channels(long unit_index, long *animation_request);

/* type selects a reaction from 0 to 7 (see damage_report.h). Indexed reactions try side 0 to 3
   and variant 0 to 10, with substitutes for missing clips. A base change alone can succeed.
   Only an indexed animation sets played_indexed_animation true and reports its side and variant. */
bool __fastcall unit_animation_play_hit_reaction(
	long unit_index, long type, short side, short variant, bool *played_indexed_animation,
	short *side_out, short *variant_out);

/* Enables tracking of the first active local player's camera if both eye nodes exist. Otherwise clears
   the request. An explicit eye target takes precedence over the camera. */
void unit_eyes_set_follow_player(long unit_index, bool follow_player);

#endif
