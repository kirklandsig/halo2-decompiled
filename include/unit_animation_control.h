/* What a unit's body does beyond its physics: starts and ends its base animation and the overlays for its
   actions, weapons and flinches, moves them on each tick, and lays aiming, looking and the grip of its
   hands over the pose. */

#ifndef UNIT_ANIMATION_CONTROL_H
#define UNIT_ANIMATION_CONTROL_H

#include "base_definitions.h"

// Each layer has its own fade. Raising a weapon runs its lowering counter backwards.
enum
{
	_fade_weapon_grip,
	_fade_parent_hold,
	_fade_weapon_lowering,
	_fade_look,
	_fade_aim,
	k_unit_fade_count
};

// animation_blend_counter.cpp advances one counter for each layer.
struct s_unit_animation_slot
{
	byte elapsed_ticks;
	byte count;
	byte curve_type;
	byte flags;
};

// Movement selects these sets. Animation control uses them to choose overlays and handle the final frame.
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

// The unit definition controls which layers are updated.
enum
{
	_unit_first_eye_node = 0x80001a2,
	_unit_second_eye_node = 0x90001a3,
	_unit_destroy_without_death_animation_bit = 1,
	_unit_skip_aim_update_bit = 10,
	_unit_skip_control_update_bit = 11
};

// aim_overlay_get_angle_limits writes yaw first, then pitch, in radians.
enum
{
	_aim_limit_right,
	_aim_limit_left,
	_aim_limit_down,
	_aim_limit_up,
	k_aim_limit_count
};

// Bits in the animation control word.
enum
{
	_unit_death_pose_bit = 2,
	_aim_limits_bit = 5,
	_look_limits_bit = 6
};

// Action channel selection. What status a channel has: animation_playback_sampling.h.
enum
{
	_action_channel_secondary = 3
};

#define k_action_blend_seconds 0.267f
#define k_weapon_blend_seconds 0.06675f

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

/* Tells whether the unit has a base animation that is neither frozen nor finished. */
bool __fastcall unit_animation_base_is_unfinished(long unit_index);

/* Tells whether an action overlay or the base animation of the unit has the given name. */
bool __fastcall unit_animation_is_playing_name(long unit_index, long name);

// During opening and closing the primary event transfers control of the gun.
bool __fastcall unit_animation_allows_gunner(long unit_index);

/* Starts to fade from the second aiming pose to the first, in which an actor may fire, over a time in
   seconds. */
void __fastcall unit_animation_raise_weapon(long unit_index, real seconds);

/* Starts to fade from the first aiming pose to the second, in which an actor does not fire. */
void __fastcall unit_animation_lower_weapon(long unit_index, real seconds);

/* Tells whether the unit is fully in its first aiming pose, in which an actor may fire. */
long __fastcall unit_animation_is_weapon_raised(long unit_index);

/* Tells whether the unit is fully in its second aiming pose, in which an actor does not fire. */
long __fastcall unit_animation_is_weapon_lowered(long unit_index);

/* Resets the unit's animation control: clears its overlays, fades and weapon names and finds its eye
   nodes. */
void __stdcall unit_animation_reset(long unit_index);

/* Puts the unit back on the animation graph of its model after another graph was used. */
void __fastcall unit_animation_restore_model_graph(long unit_index);

/* Passes flags to s_animation_state::animation_set. */
bool __stdcall unit_animation_base_change(
	long unit_index, long mode, long weapon_class, long weapon_type, long set, real blend, bool force,
	long flags);

/* Stops the first matching action overlay or requests the default set if the base animation matches.
   Returns whether a name matched, even if the change to the default set fails. */
bool __fastcall unit_animation_stop_name(long unit_index, long name);

/* Tries an overlay first, then keeps or starts the named base animation. */
bool __stdcall unit_animation_play_name(
	long unit_index, long name, real blend, c_animation_channel **output, long mode);

/* Changes the mode and set of the unit's base animation and keeps its weapon. */
bool __fastcall unit_animation_set_mode(long unit_index, real blend, long flags, long mode, long set);

/* Returns the set of the unit's base animation, or NONE while it plays nothing. */
long __fastcall unit_animation_get_name(long unit_index);

// The default offhand type returns the unit to its original weapon class.
bool __fastcall unit_animation_set_weapon(long unit_index, long weapon_type, long weapon_class, bool primary);

/* Plays a scripted animation from the requested graph as a base animation or overlay.
   For a nonlooping base animation, hold_last_pose keeps the last pose instead of releasing the unit when
   the animation ends. */
bool __fastcall unit_animation_play_from_graph(
	long animation_graph_index, long unit_index, long animation_name, bool loop, bool hold_last_pose);

/* Checks whether a new action must wait. */
bool __stdcall unit_animation_blocks_new_action(long unit_index);

/* Adds both action channels, a flinch or default overlay, dual weapon poses, sound, ride acceleration,
   aim, look and grips to the base pose, in that order. */
void __stdcall unit_adjust_node_orientations(
	long unit_index, dword const *node_mask, long node_count, real_quaternion_transform *transforms);

/* Fades the hold of the unit's limbs on its vehicle and its weapon in over 0.267 seconds or out over a
   quarter of that, and pulls the limbs to both. A unit with two weapons does not reach for one with its
   other hand. */
void __stdcall unit_adjust_node_matrices(long unit_index, long node_count, transform4x3f *nodes);

/* Makes the unit say an entry of its dialogue, or the fallback one if entry_index is NONE. extra, which
   may be null, says what the line is about (an s_vocalization_context). */
bool __fastcall unit_dialogue_submit_fallback_then_entry(
	short fallback_index, short entry_index, long unit_index, long priority, void const *extra);

bool __fastcall unit_dialogue_request_entry(
	short entry_index, short fallback_index, long unit_index, long priority, void const *extra);

/* Selects a fallback cry for injury or death. */
bool __fastcall unit_dialogue_react_to_damage(
	long unit_index, bool killed_outright, real recent_body_damage, real recent_shield_damage, long definition_index, bool was_lethal);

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

// The first two words request a mode and set. Two bytes in the last word
// allow an interruption and ask for the alternate stance.
enum
{
	k_animation_request_words = 3,
	k_animation_may_interrupt_byte = 8,
	k_animation_alternate_stance_byte = 9
};

// Advance the channels and fades and select the next animation.
bool __stdcall unit_animation_advance_channels(long unit_index, long *animation_request);

/* Plays a flinch or death. unit_play_damage_reaction supplies side (0 to 3) and the variant. */
bool __fastcall unit_animation_play_hit_reaction(
	long unit_index, long type, short side, short variant, bool *played_indexed_animation,
	short *side_out, short *variant_out);

#endif
