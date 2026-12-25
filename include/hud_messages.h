/* Scripts and gameplay code share the flags set by one-time campaign messages. */

#ifndef HUD_MESSAGES_H
#define HUD_MESSAGES_H

#include "globals.h"

/* What a script can switch on for the rest of a campaign (g_campaign_modifiers_active). */
enum e_campaign_modifier
{
	_campaign_modifier_camouflage_for_players = 0, /* the light button hides every player, not only character 1 */
	_campaign_modifier_grenade_on_lethal_hit, /* a hit on a lethal region sets off a grenade */
	_campaign_modifier_hidden_enemies, /* the enemies of team 1 wear camouflage */
	_campaign_modifier_force_substitution, /* squads always place their substitute characters */
	_campaign_modifier_half_ammunition,
	_campaign_modifier_rare_sounds, /* rare variations of a sound come as often as common ones do otherwise */
	_campaign_modifier_no_hud, /* nor are the first person weapons drawn */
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

/* By e_campaign_modifier; the last one is not used. The first request enables a modifier even if there is no text to
   display. */
extern bool g_campaign_modifiers_active[16];

/* Outside the campaign the query always returns false. */
inline bool campaign_modifier_is_active(long modifier_index)
{
	if (modifier_index >= 0 && modifier_index < k_campaign_modifier_message_count && g_current_game->game_type == 1)
		return g_campaign_modifiers_active[modifier_index];
	return false;
}

/* Turns on a campaign modifier. The first request clears all local queues, sends the message to the first
   active local player and lets the screen fade in from white. */
void __fastcall hud_message_show_once(long message_index);

#endif
