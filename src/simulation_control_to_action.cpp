// @flags /O2 /arch:SSE /Gr
// The simulation rebuilds one tick of a remote player's input from a control packet.
// Actions the packet omits keep the defaults from player_action_initialize.

#include "simulation_control.h"
#include "player_action.h"
#include "base_definitions.h"
#include "simulation_control_to_action.h"
#include "player_lifecycle.h"

// Sets the player's action to its defaults before the packet supplies the inputs it carries.
// The pragmas keep the initialization call separate to match the original's code.
#pragma inline_depth(0)
static __forceinline void player_action_reset_before_unpack(s_player_action *action)
{
	player_action_initialize(action);
}
#pragma inline_depth(8)

// Rebuilds a player's action from the control packet, keeping the defaults for inputs the packet omits.
// @retail 0x825e0
void simulation_control_to_player_action(const s_simulation_control_packet *input, s_player_action *action)
{
	player_action_reset_before_unpack(action);
	action->facing_yaw_bits = input->facing_yaw_bits;
	action->facing_pitch_bits = input->facing_pitch_bits;
	action->throttle_i_bits = input->throttle_i_bits;
	action->throttle_j_bits = input->throttle_j_bits;

	// The four packet buttons expand into the action button word.
	if (input->low_buttons & k_packet_crouch)
		action->buttons |= k_control_crouch;
	else
		action->buttons &= ~k_control_crouch;
	if (input->low_buttons & k_packet_jump)
		action->buttons |= k_control_jump;
	else
		action->buttons &= ~k_control_jump;
	if (input->low_buttons & k_packet_boost)
		action->buttons |= k_control_boost;
	else
		action->buttons &= ~k_control_boost;
	if (input->low_buttons & k_packet_lower_weapon)
		action->buttons |= k_control_lower_weapon;
	else
		action->buttons &= ~k_control_lower_weapon;
	action->desired_weapons.bits = input->weapons.bits;
	action->desired_zoom_level = input->zoom_level;

	// A hand can have two active triggers but only one dry fire.
	if (input->trigger_flags[_packet_main_primary])
		action->buttons |= k_main_replicated_primary;
	else
		action->buttons &= ~k_main_replicated_primary;
	if (input->trigger_flags[_packet_main_secondary])
		action->buttons |= k_main_replicated_secondary;
	else
		action->buttons &= ~k_main_replicated_secondary;
	if (input->trigger_flags[_packet_offhand_primary])
		action->buttons |= k_offhand_replicated_primary;
	else
		action->buttons &= ~k_offhand_replicated_primary;
	if (input->trigger_flags[_packet_offhand_secondary])
		action->buttons |= k_offhand_replicated_secondary;
	else
		action->buttons &= ~k_offhand_replicated_secondary;

	// Resolve the shared target before applying each hand's dry fire. The action's fields from
	// target_object_index through targeting_weights have the layout of an s_object_aim_target.
	simulation_aim_target_to_object(&input->aim_target, (s_object_aim_target *)&action->target_object_index);
	if (input->dry_fire[_control_main_hand])
		action->buttons |= k_main_dry_fire;
	else
		action->buttons &= ~k_main_dry_fire;
	if (input->dry_fire[_control_offhand])
		action->buttons |= k_offhand_dry_fire;
	else
		action->buttons &= ~k_offhand_dry_fire;
	action->shows_on_motion_sensor = input->shows_on_motion_sensor;
}
