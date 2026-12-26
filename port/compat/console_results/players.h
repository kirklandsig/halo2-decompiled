/* Give the movement and facing tests one player and one unit. The facing test records the direction
   handed to the unit in port_facing. */

static s_record_pool port_players;
static byte port_player[0x21c], port_unit[0x400], port_header[12];
static s_record_pool port_objects;
static vector3f port_facing;
s_record_pool *g_player_records = &port_players;
s_record_pool *g_object_headers = &port_objects;
