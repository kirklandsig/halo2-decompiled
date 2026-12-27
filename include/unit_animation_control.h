/* Controls a unit's animations, pose and speech. The unit changes stance, plays actions and reacts to
   hits on its base animation and overlays. Each tick advances its grip, aim, gaze and spoken line.
   The dialogue functions request lines, choose injury and death cries and handle interruptions.
   The base animation moves the whole unit and overlays play on top of it. A graph in the game's data
   looks both up by mode (a stance or a seat), weapon class, weapon type and set (what the unit does,
   such as idle). unit_animation_advance_channels drives playback each tick. */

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
	// A unit can be destroyed if no death animation starts or when a grounded death ends.
	// Replicated client copies wait for the host to remove them.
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

/* Bits in the animation control word. */
enum
{
	_unit_death_pose_bit = 2,
	_aim_limits_bit = 5,
	_look_limits_bit = 6
};

/* The overlay weapon choice of unit_animation_play_name that plays the offhand weapon on the second action channel. */
enum
{
	_action_channel_secondary = 3
};

/* The request that unit_animation_advance_channels takes. The first two longs ask for a mode and set
   (0 or NONE leaves either unspecified). Two bytes in the last long allow a return to idle and tell
   the stance lookup whether the unit is crouched. */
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

/* Tells whether the unit's base animation allows gunner control. An opening clip allows control
   only before its primary event. A closing clip allows it only once that event is reached.
   Without the event both deny control. These restrictions end when the clip is about to finish
   or has finished. A unit index of NONE allows control. */
bool __fastcall unit_animation_allows_gunner(long unit_index);

/* Fade to the aiming pose that permits fire over the given seconds. Ignore unit index NONE. */
void __fastcall unit_animation_raise_weapon(long unit_index, real seconds);

/* Fade to the pose that prevents fire over the given seconds. A time that rounds to one tick or less
   leaves the weapon raised instead. Ignore unit index NONE. */
void __fastcall unit_animation_lower_weapon(long unit_index, real seconds);

/* Tells whether the unit is fully in its first aiming pose, in which an actor may fire. Without a fade the
   weapon counts as raised. */
long __fastcall unit_animation_is_weapon_raised(long unit_index);

/* Tells whether the unit is fully in its second aiming pose, in which an actor does not fire. */
long __fastcall unit_animation_is_weapon_lowered(long unit_index);

/* Reset the unit's animation control: clear overlays, fades and weapon names and find the eye nodes. */
void __stdcall unit_animation_reset(long unit_index);

/* Put the unit back on the animation graph of its model and reset the control if another graph was in use.
   Always clears the stance delay. */
void __fastcall unit_animation_restore_model_graph(long unit_index);

/* Requests a base animation and returns true if a clip starts, the names alone count as success,
   or both mode and set are _string_id_current. In the last case the unit skips the lookup and
   keeps its weapons. Passing the actual names of the current mode and set makes another lookup.
   A missing clip or a wait for a transition normally gives false. The flags passed to
   s_animation_state::animation_set can allow the names alone to count.
   Without a transition, the same set keeps its progress and its mirror reverses it.
   force refreshes channels and overlays and requests at least blend seconds of blending
   when allowed, even without a change. */
bool __stdcall unit_animation_base_change(
	long unit_index, long mode, long weapon_class, long weapon_type, long set, real blend, bool force,
	long flags);

/* Returns true if the name matches an action overlay or the requested set of a base clip.
   The graph can supply a different set. Stops the first matching overlay.
   If only the base matches, requests the default set. A failed request still counts as a match. */
bool __fastcall unit_animation_stop_name(long unit_index, long name);

/* Returns true if the named overlay starts, the current base request already has that name,
   or the base change succeeds. Tries the overlay first. A matching base request needs a clip,
   but the graph can supply a different set. On success, output can receive the channel.
   For an overlay, overlay_weapon_choice selects the current weapon (0), the primary of a pair (2)
   or the offhand (1 or 3). Only 3 uses the second overlay channel. blend is in seconds. */
bool __stdcall unit_animation_play_name(
	long unit_index, long name, real blend, c_animation_channel **output, long overlay_weapon_choice);

/* Requests a base mode and set with the current weapon and returns true if unit_animation_base_change
   accepts the request. That function also defines the meaning of blend and flags. */
bool __fastcall unit_animation_set_mode(long unit_index, real blend, long flags, long mode, long set);

/* Returns the requested base set even when the graph supplies idle instead.
   Returns NONE without a base clip, even if an action overlay is playing. */
long __fastcall unit_animation_get_name(long unit_index);

/* Requests animations for the new weapon and normally returns true if the base animation accepts
   the weapon names, even if no clip starts. primary selects the first weapon. Otherwise the request
   concerns the offhand weapon. The offhand type _string_id_default drops that weapon and restores
   the original weapon class. Switching to two weapons returns false despite the class change
   because the unit refreshes the offhand channel it just cleared.
   A dead unit returns true without a change. */
bool __fastcall unit_animation_set_weapon(long unit_index, long weapon_type, long weapon_class, bool primary);

/* Returns true if the scripted animation starts on the requested graph as a base animation or overlay.
   For a nonlooping base animation, hold_last_pose keeps the last pose instead of releasing the unit when
   the animation ends. A failed graph change can end the previous scripted animation. */
bool __fastcall unit_animation_play_from_graph(
	long animation_graph_index, long unit_index, long animation_name, bool loop, bool hold_last_pose);

/* Returns true if a new action must wait. The first action overlay can override the decision
   for the base animation or a change of seat. Some sets let a player interrupt when the base
   animation reports its interrupt event (event type 4). Others require a primary weapon in hand
   and no time left on the state timer of either weapon. */
bool __stdcall unit_animation_blocks_new_action(long unit_index);

/* Adds both action channels, a flinch or default overlay, dual weapon poses, a fallback overlay
   driven by sound, ride acceleration, aim, look and grips to the base pose, in that order.
   The periodic animation supplies lip poses selected by the sound. The sound fallback
   applies only when that animation is absent. */
void __stdcall unit_adjust_node_orientations(
	long unit_index, dword const *node_mask, long node_count, real_quaternion_transform *transforms);

/* Pulls the unit's limbs toward its vehicle and weapon as each hold fades in or out.
   Each hold fades in over 0.267 seconds and out over a quarter of that.
   With two weapons, the reach toward the primary weapon fades out. The remaining weight
   still pulls the limbs toward it during the fade. */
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
	long definition_index, bool was_lethal);

/* Makes a sound that already plays on a living unit its current spoken line, with priority 14, so that
   the unit acts it out and no lesser line starts over it. */
void __stdcall unit_dialogue_adopt_sound(long unit_index, long sound_tag_index, long playing_sound_index);

/* Turns each available eye toward the requested point or, if the unit follows the player,
   toward the first active local player's camera. An explicit point takes precedence.
   node_mask, which may be null, holds a bit for each node to compute. */
void __fastcall unit_eyes_look_at_target(
	long unit_index, dword const *node_mask, long node_count, transform4x3f *nodes);

/* Advances the line that the unit speaks by one tick. The first tick starts a pending sound. Listeners hear
   of the line after its delay or at its end, whichever comes first. */
void __fastcall unit_dialogue_spoken_line_advance(long unit_index);

/* Advances the unit's animations one tick and returns true if a channel, fade or layer reports activity.
   Changes to the requested mode and set where allowed. The layout of animation_request is described
   at k_animation_request_words. The allow_idle byte counts when the set is neither zero nor NONE,
   including when it is _string_id_current. It permits a return to idle during a turn, opening,
   closing or squad spawn. The end of a death on the ground can delete the unit. */
bool __stdcall unit_animation_advance_channels(long unit_index, long *animation_request);

/* Returns true if a hit starts an indexed flinch or death clip or the unit accepts the base set.
   Accepting the set can suffice even if no clip starts. type is a reaction from 0 to 7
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
