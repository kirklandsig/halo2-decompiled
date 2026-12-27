/* A player update sends only the fields selected by the host. */

#ifndef PLAYER_UPDATE_FIELDS_H
#define PLAYER_UPDATE_FIELDS_H

// The player update has one presence bit per field, in this order.
// Speed is a multiplier. Waypoint gives the marker's action.
// Teleporter tells whether the player has a warning for blocking a teleporter.
enum
{
	k_player_death_marker_field,
	k_player_speed_multiplier_field,
	k_player_waypoint_action_field,
	k_player_teleporter_warning_field,
	k_player_connection_statistics_field,  /* Network delay, packet rates, loss and optional samples. */
	k_player_lives_field,
	k_player_betrayer_field,
	k_player_respawn_seconds_field,
	k_player_vehicle_ban_field,
	k_player_connected_field,
	k_player_respawn_hold_field,
	k_player_update_field_count
};

enum
{
	k_player_update_death_marker_flag = 1 << k_player_death_marker_field,
	k_player_update_speed_multiplier_flag = 1 << k_player_speed_multiplier_field,
	k_player_update_waypoint_action_flag = 1 << k_player_waypoint_action_field,
	k_player_update_teleporter_warning_flag = 1 << k_player_teleporter_warning_field,
	k_player_update_connection_statistics_flag = 1 << k_player_connection_statistics_field,  /* Network delay, packet rates, loss and optional samples. */
	k_player_update_lives_flag = 1 << k_player_lives_field,
	k_player_update_betrayer_flag = 1 << k_player_betrayer_field,
	k_player_update_respawn_seconds_flag = 1 << k_player_respawn_seconds_field,
	k_player_update_vehicle_ban_flag = 1 << k_player_vehicle_ban_field,
	k_player_update_connected_flag = 1 << k_player_connected_field,
	k_player_update_respawn_hold_flag = 1 << k_player_respawn_hold_field,
	k_all_player_updates = (1 << k_player_update_field_count) - 1
};

#endif
