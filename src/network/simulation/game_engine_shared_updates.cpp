// @flags /O2 /arch:SSE /Gr
/* The updates that the host of a Slayer or Oddball match sends about the state of the match. These game types have
   nothing of their own to send, so the methods pass on the state that all types share, such as the teams, the
   round and its clock (c_game_engine in game_engine_defaults.cpp). The casts to c_game_engine_interface select
   the virtual methods in game_engine_interface.h. The last two methods receive the address of the
   update as a long. */

#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "game_engine_globals_update.h"
#include "multiplayer_mode_classes.h"

// Fills an update with the starting state. build_mode_update compares this copy with the live match.
// @retail 0x2bcdd0
void c_game_engine_shared_updates::initialize_mode_state(long state_size, s_match_state_update *update)
{
	memset(update, 0, sizeof(s_match_state_update));
	((c_game_engine_interface *)this)->initialize_shared_state(update);
}

// Copies the requested fields that changed into the update and leaves only their bits in *flags.
// The team fields change as a group.
// @retail 0x2bce00
void c_game_engine_shared_updates::build_mode_update(dword *flags, long state_size, long update_address)
{
	long decoded_peer_bits = 0;  // The virtual method sets one bit per changed group through an unsigned pointer.
	dword shared_flags = *flags & k_match_update_mask;

	if (shared_flags)
		((c_game_engine_interface *)this)->build_shared_update(shared_flags, (dword *)&decoded_peer_bits,
			(s_match_state_update *)update_address);
	*flags = decoded_peer_bits;
}

// Applies the shared update on the client. Returns true if it is accepted.
// With no shared fields selected, it returns true without calling apply_shared_update.
// Receiving game_finished starts the countdown to the end of the match unless it has already started,
// even when the value is false.
// @retail 0x2bce40
bool c_game_engine_shared_updates::apply_mode_update(dword flags, long state_size, long update_address)
{
	dword shared_flags = flags & k_match_update_mask;
	bool result = true;

	if (shared_flags)
		result = ((c_game_engine_interface *)this)->apply_shared_update(shared_flags, (s_match_state_update *)update_address) != 0;
	return result;
}
