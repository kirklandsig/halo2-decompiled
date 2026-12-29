/* Give the movement and facing tests one player and one unit. The facing test records the direction
   handed to the unit in port_facing. */

static s_record_pool port_players;
static s_record_pool port_objects;
static vector3f port_facing;
s_record_pool *g_player_records = &port_players;
s_record_pool *g_object_headers = &port_objects;

/* Link the player and object pools to one player and one unit. A unit_index of 0 gives the player this
   unit, and NONE leaves the player without one. Both records start zeroed. Later calls preserve
   their other fields. */
static void port_make_player(long unit_index)
{
	static s_player_datum player;
	static s_unit_record unit;
	static s_object_header_datum header;
	static_assert(sizeof(unit) >= sizeof(s_unit_record), "player_apply_unit_controls writes the unit's state flags");

	port_players.data = (byte *)&player;
	port_objects.data = (byte *)&header;
	header.object = &unit;
	player.unit_index = unit_index;
}
