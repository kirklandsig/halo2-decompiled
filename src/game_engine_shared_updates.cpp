#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "engine_peer.h"
#include "multiplayer_mode_classes.h"

// @flags /O2 /arch:SSE /Gr

/* ---- slots 44..46 of the retail tables: wrappers around slots 41..43 of the
   engine's vtable, as the peer view sees it ---- */

// @retail 0x2bcdd0
void c_game_engine_shared_updates::v14(long, s_stats *stats)
{
	memset(stats, 0, sizeof(s_stats));
	((c_engine_peer *)this)->p41(stats);
}

// @retail 0x2bce00
void c_game_engine_shared_updates::v15(dword *value, long, long c)
{
	long decoded_peer_bits = 0;
	dword m = *value & 0x1f;

	if (m)
		((c_engine_peer *)this)->p42(m, &decoded_peer_bits, c);
	*value = decoded_peer_bits;
}

// @retail 0x2bce40
bool c_game_engine_shared_updates::v16(dword a, long, long c)
{
	dword m = a & 0x1f;
	bool result = true;

	if (m)
		result = ((c_engine_peer *)this)->p43(m, c) != 0;
	return result;
}