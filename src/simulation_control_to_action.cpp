// @flags /O2 /arch:SSE /Gr
// The simulation rebuilds one tick of a remote player's input from a control packet.
// Actions the packet omits keep the defaults from player_action_initialize.

#include "simulation_control.h"
#include "player_action.h"
#include "base_definitions.h"
#include "simulation_control_to_action.h"
#include "player_lifecycle.h"

struct s_weapon_activity_result;
struct s_player_action;
struct s_aim_target_result;
struct s_object_relevance_source;
void simulation_aim_target_to_object(const s_aim_target_result *source, s_object_relevance_source *result);

// The pragmas keep the initialization call separate to match the original's code.
#pragma inline_depth(0)
static __forceinline void player_action_reset_before_unpack(s_player_action *action)
{
 player_action_initialize(action);
}
#pragma inline_depth(8)

// The packet carries four button flags and two triggers per hand. The action keeps its default
// target unless at least one aim weight is positive and the entity maps to a local object.
// @retail 0x825e0
void simulation_control_to_player_action(const s_weapon_activity_result *input, s_player_action *action)
{
 player_action_reset_before_unpack(action);
 action->facing_yaw_bits = input->facing_yaw_bits;
 action->facing_pitch_bits = input->facing_pitch_bits;
 action->throttle_i_bits = input->throttle_i_bits;
 action->throttle_j_bits = input->throttle_j_bits;
 if (input->low_buttons & 1) action->buttons |= 1; else action->buttons &= ~1;
 if (input->low_buttons & 2) action->buttons |= 2; else action->buttons &= ~2;
 if (input->low_buttons & 4) action->buttons |= 0x800; else action->buttons &= ~0x800;
 if (input->low_buttons & 8) action->buttons |= 0x4000; else action->buttons &= ~0x4000;
 action->desired_weapons.bits = input->weapons.bits;
 action->zoom_bits = input->zoom_bits;
 if (input->trigger_flags[0]) action->buttons |= 0x40000; else action->buttons &= ~0x40000;
 if (input->trigger_flags[1]) action->buttons |= 0x80000; else action->buttons &= ~0x80000;
 if (input->trigger_flags[2]) action->buttons |= 0x800000; else action->buttons &= ~0x800000;
 if (input->trigger_flags[3]) action->buttons |= 0x1000000; else action->buttons &= ~0x1000000;
 simulation_aim_target_to_object(&input->relevance, (s_object_relevance_source *)&action->target_object_index);
 // Bits 30 and 31 report dry fires for the two hands. The next flag records motion sensor activity.
 if (input->dry_fire[0]) action->buttons |= 0x40000000; else action->buttons &= ~0x40000000;
 if (input->dry_fire[1]) action->buttons |= 0x80000000; else action->buttons &= ~0x80000000;
 action->motion_sensor_active = input->motion_sensor_active;
}
