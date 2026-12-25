// @flags /O2 /arch:SSE /Gr

// The countdown of a player's timed power-ups, which src/player_powerup_time.cpp starts.

#include "base_definitions.h"
#include "globals.h"
#include "player_timed_effects.h"
#include "unit_active_camouflage.h"

// The fields of a player record that are used here. effect_timers are in ticks and 0 when the effect is off;
// the first is the active camouflage.
struct s_timer_player
{
    byte unknown00[0x2c];
    long unit_index;
    byte unknown30[0x198 - 0x30];
    short effect_timers[2];
    byte unknown19c[0x21c - 0x19c];
};

static inline s_timer_player *timer_player_get(long player_index)
{
	return (s_timer_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_timer_player));
}

// Counts down the two timed effects of a player by one tick and ends the camouflage when its time is up.
// effect always equals timer_index; it is written this way to match the original's code.
// @retail 0x1521d0
void player_update_timed_effects(long player_index)
{
	s_timer_player *player = timer_player_get(player_index);
	long effect = 0;

	for (long timer_index = 0; timer_index < 2; timer_index++)
	{
		if (player->effect_timers[timer_index] > 0)
		{
			player->effect_timers[timer_index]--;
			if (player->effect_timers[timer_index] == 0 && effect == 0)
			{
				unit_end_active_camouflage(timer_player_get(player_index)->unit_index, 1.0f);
			}
		}
		effect++;
	}
}
