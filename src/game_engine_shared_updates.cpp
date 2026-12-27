// @flags /O2 /arch:SSE /Gr
/* The updates that the host of a Slayer or Oddball match sends about the state of the match. These game types have
   nothing of their own to send, so the methods pass on the settings that all types share, such as the teams, the
   round and its clock (c_game_engine in game_engine_defaults.cpp). The casts to c_game_engine_interface select
   the virtual methods in game_engine_interface.h. The last two methods receive the address of the
   settings as a long. */

#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "game_engine_globals_update.h"
#include "multiplayer_mode_classes.h"

// Fills an update with the default settings. build_mode_update later compares them with the match.
// @retail 0x2bcdd0
void c_game_engine_shared_updates::initialize_mode_state(long state_size, s_engine_settings *update)
{
	memset(update, 0, sizeof(s_engine_settings));
	((c_game_engine_interface *)this)->initialize_shared_settings(update);
}

// Copies the requested settings that changed into the update and leaves just their flags in *flags.
// @retail 0x2bce00
void c_game_engine_shared_updates::build_mode_update(dword *flags, long state_size, long update)
{
	long decoded_peer_bits = 0;  // The virtual method sets bits through an unsigned pointer.
	dword shared_flags = *flags & k_match_update_mask;

	if (shared_flags)
		((c_game_engine_interface *)this)->build_shared_settings(shared_flags, (dword *)&decoded_peer_bits,
			(s_engine_settings *)update);
	*flags = decoded_peer_bits;
}

// Applies the selected shared match settings on the client and returns true if the update succeeds.
// With no shared fields selected, it returns true without calling apply_shared_settings.
// Receiving the game_finished field starts the finish countdown even when its value is false.
// @retail 0x2bce40
bool c_game_engine_shared_updates::apply_mode_update(dword flags, long state_size, long update)
{
	dword shared_flags = flags & k_match_update_mask;
	bool result = true;

	if (shared_flags)
		result = ((c_game_engine_interface *)this)->apply_shared_settings(shared_flags, (s_engine_settings *)update) != 0;
	return result;
}
