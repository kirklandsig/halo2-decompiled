// @flags /O2 /arch:SSE /Gr
/* Slayer and Oddball send only the shared match settings through the methods in game_engine_interface.h. */

#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "multiplayer_mode_classes.h"

// Fills an update with the state at the start of a game.
// @retail 0x2bcdd0
void c_game_engine_shared_updates::initialize_mode_state(long, s_stats *stats)
{
	memset(stats, 0, sizeof(s_stats));
	((c_game_engine_interface *)this)->initialize_shared_settings(stats);
}

// Copies the parts of the state that value asks for into the update c, and leaves in value the parts that
// were different. Only the bits 0 to 4 have a meaning: teams, round state, end of the game, round number,
// round clock.
// @retail 0x2bce00
void c_game_engine_shared_updates::build_mode_update(dword *value, long, long c)
{
	long decoded_peer_bits = 0;
	dword m = *value & 0x1f;

	if (m)
		((c_game_engine_interface *)this)->build_shared_settings(m, &decoded_peer_bits, c);
	*value = decoded_peer_bits;
}

// On a client, applies the parts of update c selected by the low five bits of a.
// Returns true if no parts are selected or the engine accepts the update.
// @retail 0x2bce40
bool c_game_engine_shared_updates::apply_mode_update(dword a, long, long c)
{
	dword m = a & 0x1f;
	bool result = true;

	if (m)
		result = ((c_game_engine_interface *)this)->apply_shared_settings(m, c) != 0;
	return result;
}