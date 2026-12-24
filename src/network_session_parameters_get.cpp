// @flags /O2 /Gr
#include "base_definitions.h"
#include "network_session_records.h"

// @retail 0x5b040
byte c_network_game_session::get_value_49c4()
{
	byte result = 0;

	if (state > 2 && state <= 8)
	{
		result = is_end_requested;
	}

	return result;
}

// @retail 0x5b060
long c_network_game_session::get_value_49c8()
{
	long result = NONE;

	if (state > 2 && state <= 8)
	{
		result = matchmaking_list_index;
	}

	return result;
}

// @retail 0x5b0b0
long c_network_game_session::get_value_5e20()
{
	long result = NONE;

	if (state > 2 && state <= 8)
	{
		result = voice_relay_index;
	}

	return result;
}

// @retail 0x5b0d0
bool c_network_game_session::get_values_4d08(long *a, long *b, byte **c)
{
	bool result = false;

	if (state > 2 && state <= 8)
	{
		if (map_id != NONE && scenario_path_start)
		{
			*a = campaign_id;
			*b = map_id;
			*c = &scenario_path_start;
			result = true;
		}
	}

	return result;
}

/* an 8-byte struct result is not kept by the stand-in caller (the call is
   dropped and the function folded away), so the pair is returned as an __int64 */
// @retail 0x5b120
__int64 c_network_game_session::get_values_4da0()
{
	__int64 values = NONE;

	if (state > 2 && state <= 8)
		values = value4da0_pair;

	return values;
}