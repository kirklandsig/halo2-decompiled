// @flags /O2 /arch:SSE /Gr

#include "globals.h"
#include "player_datum.h"
#include "player_timed_effects.h"
#include "unit_active_camouflage.h"

#define k_camouflage_expiry_rate 1.0f

// Counts down both power-ups and starts a fade only when camouflage expires.
// The caller runs this once per tick while the player has a unit.
// effect always equals timer_index. It is written this way to match the original's code.
// @retail 0x1521d0
void player_update_timed_effects(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long effect = 0;

	for (long timer_index = 0; timer_index < s_player_datum::k_timed_effect_count; timer_index++)
	{
		if (player->effect_timers[timer_index] > 0)
		{
			player->effect_timers[timer_index]--;
			if (player->effect_timers[timer_index] == 0 && effect == s_player_datum::k_active_camouflage_effect)
			{
				unit_end_active_camouflage(PLAYER_DATUM_AT(player_index)->unit_index, k_camouflage_expiry_rate);
			}
		}
		effect++;
	}
}
