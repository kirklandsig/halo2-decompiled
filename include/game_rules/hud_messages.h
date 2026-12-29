/* The campaign modifiers, listed as skulls in docs/README.md: what each one changes and which ones are on.
   A script turns one on by requesting its one-time HUD message. */

#ifndef HUD_MESSAGES_H
#define HUD_MESSAGES_H

#include "globals.h"

/* What a script can switch on (g_campaign_modifiers_active). No code switches a modifier off again.
   It takes effect only in campaign games. */
enum e_campaign_modifier
{
	_campaign_modifier_camouflage_for_players = 0, /* the light button can hide every player */
	_campaign_modifier_grenade_on_lethal_hit, /* a hit on a lethal region sets off a grenade */
	_campaign_modifier_hidden_enemies, /* enemies of the player team wear camouflage */
	_campaign_modifier_force_substitution, /* squads always place their substitute characters */
	_campaign_modifier_half_ammunition,
	_campaign_modifier_rare_sounds, /* a sound variation's skip chance of at least 50% becomes 100% minus that chance */
	_campaign_modifier_no_hud, /* also hides first person weapons */
	_campaign_modifier_no_hard_reactions, /* nonfatal hits cause at most a soft flinch */
	_campaign_modifier_shields_by_melee, /* player shields stop recharging. An armed player's ordinary melee
	                                       kill adds one full shield, up to three */
	_campaign_modifier_grenades_without_pause, /* AI keeps its grenades and skips the wait between throw attempts */
	_campaign_modifier_triple_impulse, /* triples the lifted and thrown impulses and leaves the direct one unchanged */
	_campaign_modifier_no_cooperative_respawn,
	_campaign_modifier_double_vitality, /* characters start with twice the body and shield */
	_campaign_modifier_double_enemy_fire_rate,
	_campaign_modifier_same_noise, /* the hearing test uses k_full_volume (sound type 2 in actor_props.cpp)
	                                  in place of a unit's usual sound volume */

	k_campaign_modifier_message_count
};

/* One flag per e_campaign_modifier followed by one unused slot. The last modifier has no text
   but still triggers the flash and any configured sound. */
extern bool g_campaign_modifiers_active[k_campaign_modifier_message_count + 1];

/* Return true if the current game is a campaign and the requested modifier is enabled.
   Return false for an invalid modifier index. */
inline bool campaign_modifier_is_active(long modifier_index)
{
	if (modifier_index >= 0 && modifier_index < k_campaign_modifier_message_count &&
		g_current_game->game_mode == _game_mode_campaign_level)
		return g_campaign_modifiers_active[modifier_index];
	return false;
}

/* Enable a campaign modifier and show its one-time notification.
   Clear all local message queues, send any text to the first active local player and fade in from white.
   Play the configured sound if present. Ignore invalid indices and repeat requests. */
void __fastcall campaign_modifier_enable(long modifier_index);

#endif
