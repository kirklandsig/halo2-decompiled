// @flags /O2 /arch:SSE /Gr
/* How the slayer and ball games send the state of the match to the other machines. They have nothing of
   their own to add, so these functions only pass the call on to the ones that all engines share (p41 to p43
   in engine_peer.h). */

#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "engine_peer.h"
#include "multiplayer_mode_classes.h"

// Fills an update with the state at the start of a game.
// @retail 0x2bcdd0
void c_game_engine_shared_updates::v14(long, s_stats *stats)
{
	memset(stats, 0, sizeof(s_stats));
	((c_engine_peer *)this)->p41(stats);
}

// Copies the parts of the state that value asks for into the update c, and leaves in value the parts that
// were different. Only the bits 0 to 4 have a meaning: teams, round state, end of the game, round number,
// round clock.
// @retail 0x2bce00
void c_game_engine_shared_updates::v15(dword *value, long, long c)
{
	long decoded_peer_bits = 0;
	dword m = *value & 0x1f;

	if (m)
		((c_engine_peer *)this)->p42(m, &decoded_peer_bits, c);
	*value = decoded_peer_bits;
}

// On a client, applies the parts of update c selected by the low five bits of a.
// Returns true if no parts are selected or the engine accepts the update.
// @retail 0x2bce40
bool c_game_engine_shared_updates::v16(dword a, long, long c)
{
	dword m = a & 0x1f;
	bool result = true;

	if (m)
		result = ((c_engine_peer *)this)->p43(m, c) != 0;
	return result;
}