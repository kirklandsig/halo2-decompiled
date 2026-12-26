/* A script turns on a campaign modifier by requesting its one-time HUD message. */

#ifndef HUD_MESSAGES_H
#define HUD_MESSAGES_H

#include "globals.h"

/* What a script can switch on for the rest of a campaign (g_campaign_modifiers_active). */
enum e_campaign_modifier
{
	_campaign_modifier_camouflage_for_players = 0, /* the light button can hide every player */
	_campaign_modifier_grenade_on_lethal_hit, /* a hit on a lethal region sets off a grenade */
	_campaign_modifier_hidden_enemies, /* enemies of the player team wear camouflage */
	_campaign_modifier_force_substitution, /* squads always place their substitute characters */
	_campaign_modifier_half_ammunition,
	_campaign_modifier_rare_sounds, /* rare variations of a sound come as often as common ones do otherwise */
	_campaign_modifier_no_hud, /* also hides first person weapons */
	_campaign_modifier_no_hard_reactions, /* hits stagger nobody */
	_campaign_modifier_shields_by_melee, /* shields do not recharge, but a melee kill gives a full one */
	_campaign_modifier_grenades_without_pause, /* characters keep their grenades and throw them at once again */
	_campaign_modifier_triple_impulse, /* damage throws things three times as hard */
	_campaign_modifier_no_cooperative_respawn,
	_campaign_modifier_double_vitality, /* characters start with twice the body and shield */
	_campaign_modifier_double_enemy_fire_rate,
	_campaign_modifier_same_noise, /* characters hear every unit as if it made noise of kind 2 */

	k_campaign_modifier_message_count
};

/* One flag per e_campaign_modifier followed by one unused slot. The last modifier has no text
   but still triggers the flash and any configured sound. */
extern bool g_campaign_modifiers_active[k_campaign_modifier_message_count + 1];

/* Return false outside the campaign or for an invalid modifier index. */
inline bool campaign_modifier_is_active(long modifier_index)
{
	if (modifier_index >= 0 && modifier_index < k_campaign_modifier_message_count &&
		g_current_game->game_type == _game_state_campaign)
		return g_campaign_modifiers_active[modifier_index];
	return false;
}

/* Ignore invalid indices and repeat requests. The first request enables the modifier, clears
   all local queues, sends any text to the first active local player and fades in from white. */
void __fastcall hud_message_show_once(long message_index);

#endif
