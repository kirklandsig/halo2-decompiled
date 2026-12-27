// @flags /O2 /arch:SSE /Gr
// Sets the time left on a player's timed power-ups. Pickups add ticks and the multiplayer rules
// can guarantee a minimum time left.

#include "globals.h"
#include "game_loop.h"
#include "player_datum.h"
#include "player_powerup_time.h"
#include "unit_record.h"
#include "unit_player_and_surface_entities.h"
#include "game_engine_shared_rules.h"

// Returns the player record that holds the power-up timers.
// The lookup advances an s_player_datum pointer to match the original's code.
static inline s_player_datum *effect_player_get(long player_index)
{
	return (s_player_datum *)g_player_records->data + (player_index & k_player_slot_mask);
}

// Returns the unit record for the player's power-up check.
// Passing the index to the helper keeps the unit read ahead of the object pool lookup.
static inline s_unit_record *effect_unit_get(long object_index)
{
	return UNIT_RECORD_AT(object_index);
}

// Adds ticks to a player's power-up and returns true if it adds them. Starts the effect if needed.
// Returns false without adding time if the unit already has active camouflage and tries to pick up more.
// Outside multiplayer, a pickup can restore fading camouflage while the player's timer is still running.
// @retail 0x152000
bool player_powerup_add_time(long player_index, short effect, short ticks)
{
	// Taking the address keeps the tick count on the stack for the original compiler.
	short const *ticks_reference = &ticks;
	s_player_datum *player = effect_player_get(player_index);
	if (effect == s_player_datum::k_active_camouflage_effect)
	{
		s_unit_record *unit = effect_unit_get(player->unit_index);
		if ((bool)((unit->state_flags >> (long)_unit_camouflage_active_bit) & 1))
			return false;
	}
	short *timer = &player->effect_timers[effect];
	if (*timer == 0)
		player_powerup_effect_begin(player_index, effect);
	else if (g_current_game->game_type != _game_state_multiplayer)
		player_extend_timed_effect(player_index, effect);
	*timer += *ticks_reference;
	return true;
}

// Starts a timed power-up if needed and makes it last at least the given number of ticks.
// @retail 0x1520a0
void player_powerup_ensure_time(long player_index, short effect, short ticks)
{
	s_player_datum *player = effect_player_get(player_index);
	if (player->effect_timers[effect] == 0)
		player_powerup_effect_begin(player_index, effect);
	player->effect_timers[effect] = player->effect_timers[effect] > ticks ? player->effect_timers[effect] : ticks;
}
