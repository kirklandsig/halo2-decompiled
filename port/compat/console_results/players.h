/* port/compat/console_results/players.h: one player and its unit, for direction_of_a_player.cpp and
   player_movement.cpp. */

static s_record_pool port_players;
static byte port_player[0x21c], port_unit[0x400], port_header[12];
static s_record_pool port_objects;
static vector3f port_facing;
s_record_pool *g_player_records = &port_players;
s_record_pool *g_object_headers = &port_objects;
