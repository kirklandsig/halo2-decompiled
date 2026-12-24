// @flags /O2 /arch:SSE /Gr
/* The time that a player's two timed power-ups have left, in ticks. Effect 0 is active camouflage. */

#include "base_definitions.h"
#include "globals.h"

struct s_effect_player
{
    byte unknown00[0x2c];
    long unit_index;
    byte unknown30[0x198 - 0x30];
    short effect_timers[2];
    byte unknown19c[0x21c - 0x19c];
};

struct s_effect_unit
{
    byte unknown00[0x134];
    dword state_flags;
};

struct s_effect_object_header
{
    byte unknown00[8];
    s_effect_unit *object;
};

static inline s_effect_player *effect_player_get(long player_index)
{
    return (s_effect_player *)g_player_records->data + (player_index & 0xffff);
}

static inline s_effect_unit *effect_unit_get(long object_index)
{
    return ((s_effect_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

void player_powerup_effect_begin(long player_index, short effect);
void player_extend_timed_effect(long player_index, short effect);

// Returns false without adding time if effect 0 is requested while unit flag bit 3 indicates camouflage.
// Otherwise adds ticks in all modes and starts an idle effect. Outside multiplayer, a running camouflage
// timer also restores the unit's camouflage flags.
// @retail 0x152000
bool player_powerup_add_time(long player_index, short effect, short ticks)
{
	short const *ticks_reference = &ticks;
	s_effect_player *player = effect_player_get(player_index);
	if (effect == 0)
	{
		s_effect_unit *unit = (s_effect_unit *)effect_unit_get(player->unit_index);
		if ((bool)((unit->state_flags >> 3) & 1))
			return false;
	}
	short *timer = &player->effect_timers[effect];
	if (*timer == 0)
		player_powerup_effect_begin(player_index, effect);
	else if (g_current_game_options->state != 2)
		player_extend_timed_effect(player_index, effect);
	*timer += *ticks_reference;
	return true;
}

// Starts a timed power-up if it is not running, and makes it last at least the given number of ticks.
// @retail 0x1520a0
void player_powerup_ensure_time(long player_index, short effect, short ticks)
{
	s_effect_player *player = effect_player_get(player_index);
	if (player->effect_timers[effect] == 0)
		player_powerup_effect_begin(player_index, effect);
	player->effect_timers[effect] = player->effect_timers[effect] > ticks ? player->effect_timers[effect] : ticks;
}
