/* Names the fields of a player update, the message that carries a player's multiplayer state from the host to the
   clients. An update holds only the fields that the host selects. Each has a presence bit, in this order. */

#ifndef PLAYER_UPDATE_FIELDS_H
#define PLAYER_UPDATE_FIELDS_H

/* The places of the presence bits. */
enum
{
	k_player_death_marker_field,  /* the marker where the player died: its place and how many ticks it lasts */
	k_player_speed_multiplier_field,
	k_player_marker_activity_field,  /* what the marker over the player's head shows for a moment, such as a hit */
	k_player_teleporter_warning_field,  /* a warning to a player who blocks a teleporter */
	k_player_connection_statistics_field,  /* Delay, packet rate, receive bandwidth, loss and optional samples. */
	k_player_lives_field,
	k_player_betrayer_field,  /* the slot of the teammate recorded for killing the player or helping to, or NONE */
	k_player_respawn_seconds_field,
	k_player_vehicle_ban_field,  /* a player thrown out of a vehicle cannot enter one for two seconds */
	k_player_connected_field,
	k_player_respawn_hold_field,  /* a dead player waits for a place under the living player or team balance limit */
	k_player_update_field_count
};

/* The same fields as a mask, which tells the host what to send and the client what came. */
enum
{
	k_player_update_death_marker_flag = 1 << k_player_death_marker_field,
	k_player_update_speed_multiplier_flag = 1 << k_player_speed_multiplier_field,
	k_player_update_marker_activity_flag = 1 << k_player_marker_activity_field,
	k_player_update_teleporter_warning_flag = 1 << k_player_teleporter_warning_field,
	k_player_update_connection_statistics_flag = 1 << k_player_connection_statistics_field,
	k_player_update_lives_flag = 1 << k_player_lives_field,
	k_player_update_betrayer_flag = 1 << k_player_betrayer_field,
	k_player_update_respawn_seconds_flag = 1 << k_player_respawn_seconds_field,
	k_player_update_vehicle_ban_flag = 1 << k_player_vehicle_ban_field,
	k_player_update_connected_flag = 1 << k_player_connected_field,
	k_player_update_respawn_hold_flag = 1 << k_player_respawn_hold_field,
	k_all_player_updates = (1 << k_player_update_field_count) - 1
};

#endif
