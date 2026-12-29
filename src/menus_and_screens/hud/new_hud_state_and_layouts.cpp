// @flags /O1 /Oi /arch:SSE /Gr
/* The HUD of each local player: what it keeps from tick to tick, and the layouts it draws.
   It keeps the opacity and its fades, the shield level shown, the lead indicator (whether the player leads the
   score), the warning icons and the warning sounds. Start at new_hud_update at the end of the file, which advances
   all of them by one tick.
   A layout is a tag that lists widgets: the images, texts and screen effects shown for a weapon, the unit, its seat
   or the score. Start at new_hud_status_is_loaded and new_hud_status_draw. Both go through the layouts of a status,
   a snapshot of one player's unit, weapons and score. It is an s_hud_player_status, which they take as bytes.
   Conditions decide which widgets appear. Each widget also selects four numbers, such as the shield level or the
   loaded rounds. The draw code copies them together as a color4f, and shaders and texts ask for them by name.
   Smaller functions serve other files: the player colors for the shaders, the score and message texts, the layout
   size for a view, whether a view has a HUD, and the weapon and target parts of a status. */

#include "object_kinds.h"
#include "hud_status.h"
#include "hud_widgets.h"
#include "view_context_storage.h"
#include "object_tag_definitions.h"
#include "player_datum.h"
#include "unit_record.h"
#include "model_tag.h"
#include "weapon_definition.h"
#include "hud_messages.h"

#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include "player_team_colors.h"
#include "user_interface_text_parser.h"
#include "interface_draw_inputs.h"
#include "game_loop.h"
#include <string.h>
#include <math.h>
#include <xmmintrin.h>

#include "new_hud_state_and_layouts.h"
#include "hs_game_evaluators.h"
#include "game_state_memory.h"
#include "cutscene_state.h"
#include "local_player_lookup.h"
#include "game_engine_shared_rules.h"
#include "new_hud_bitmap_and_sound.h"
#include "object_queries.h"
#include "weapon_target_lock.h"
#include "game_allegiances.h"
#include "new_hud_player_style.h"
#include "user_interface_hud_functions.h"
#include "color_packing.h"
#include "name_buffer.h"
#include "camera_modes.h"
#include "shader_pass_parameters.h"
#include "game_time_conversion.h"
#include "new_hud_warning_pulses.h"
#include "localized_string_tables.h"
#include "weapons.h"
#include "weapon_status.h"
#include "new_hud_widget_layout.h"
#include "new_hud_overlay_loading.h"
#include "new_hud_bitmap_loading.h"
#include "new_hud_overlay_drawing.h"
#include "new_hud_bitmap_drawing.h"
#include "new_hud_text_drawing.h"
#include "hud_player_status.h"
#include "player_lifecycle.h"
#include "object_drawing_state.h"
#include "render_targets.h"
#include "value_limits.h"

/* The timing of the warning icons, in seconds. k_warning_icon_fades_per_second is one over the fade. */
#define k_warning_icon_fade_seconds 0.66f
#define k_warning_icon_fades_per_second 1.5151515f
#define k_ammunition_warning_repeat_seconds 5.0f

/* A new ammunition warning requests this many flashes. A reminder requests one.
   An icon that is still flashing keeps the larger count. */
enum { k_new_ammunition_warning_flashes = 3 };

/* A shield above zero but below the first threshold sets the low shield sound flag.
   An empty shield has its own sound flag. Below the second threshold _hud_input_game_seconds_if_shield_low
   gives the game time instead of zero. */
#define k_low_shield_sound_fraction 0.25f
#define k_low_shield_blink_fraction 0.2f

/* How far the lead indicator moves in a second, between 0 (tied or behind) and 1 (leading). */
#define k_hud_lead_per_second 2.0f

/* The HUD holds the old shield level for this many seconds from the start of the hold.
   A further drop during the hold does not extend it. */
#define k_shield_drop_hold_seconds 0.5f

/* The last drop counts as over once shield_fade_time exceeds this many seconds.
   The draw code dims the lost part of the shield over the same time, but only while the level shown is above the
   current one. shield_fade_time leaves zero only when the two levels are made equal, so the lost part normally
   vanishes at the end of the hold without dimming. */
#define k_shield_fade_out_seconds 1.0f

/* The aim assist rates a unit's aim at its target from 0 to 1. This is the full strength. */
#define k_full_aim_strength 1.0f

/* The conditions that can trigger the HUD's warning sounds. Each s_interface_sound_entry in the HUD globals tag
   lists the bits that trigger it. A match marks the entry active even if no sound starts. */
enum e_hud_warning_sound_flags
{
	k_hud_sound_shield_recharging_flag = 1 << 0,
	k_hud_sound_shield_falling_flag = 1 << 1,
	k_hud_sound_shield_low_flag = 1 << 2,
	k_hud_sound_shield_empty_flag = 1 << 3,
	k_hud_sound_locking_on_flag = 1 << 8,
	k_hud_sound_target_locked_flag = 1 << 9
};

/* The numbers and colors for the shaders and texts of the HUD, and each local player's HUD opacity. */
s_interface_draw_inputs g_interface_draw_inputs;

/* The last complete status of each local player, drawn while a newer one waits for images or characters. */
s_hud_player_status g_new_hud_drawn_statuses[k_hud_user_count];

// Sets the opacity of the HUD of a local player.
// @retail 0x139296
void new_hud_set_opacity(long user_index, real opacity)
{
	if (user_index >= 0 && user_index < k_hud_user_count)
	{
		g_interface_draw_inputs.hud_opacity[user_index] = opacity;
	}
}

// Gets the opacity of the HUD of a local player, or 1 if the index is not valid.
// @retail 0x1392a9
real new_hud_get_opacity(long user_index)
{
	if (user_index >= 0 && user_index < k_hud_user_count)
	{
		return g_interface_draw_inputs.hud_opacity[user_index];
	}
	return 1.0f;
}

// Subtracts amount from the shield level shown to a local player as excess shield drains in multiplayer.
// Does nothing for a player on another machine. The damage code measures the excess from one full shield, so amount
// can be negative for a player whose limit is lower.
// @retail 0x13a6e8
void new_hud_lower_shown_shield(long player_index, real amount)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long user_index = player->user_index;
	if (user_index != NONE)
	{
		// The player's entry in users. The byte calculation stands to match the original's code.
		s_new_hud_user *state = (s_new_hud_user *)(user_index * sizeof(s_new_hud_user) + (byte *)g_new_hud_state);
		state->shown_shield = state->shown_shield - amount;
	}
}

// Clears the status last drawn for a local player, which leaves no old layouts to draw while new ones load.
// @retail 0x13ac42
void new_hud_clear_drawn_status(long user_index)
{
	memset(&g_new_hud_drawn_statuses[user_index], 0, sizeof(s_hud_player_status));
	g_new_hud_drawn_statuses[user_index].unit_layout_index = NONE;
	g_new_hud_drawn_statuses[user_index].seat_layout_index = NONE;
	g_new_hud_drawn_statuses[user_index].vehicle_weapon_layout_index = NONE;
	g_new_hud_drawn_statuses[user_index].primary_weapon_layout_index = NONE;
	g_new_hud_drawn_statuses[user_index].secondary_weapon_layout_index = NONE;
	g_new_hud_drawn_statuses[user_index].stowed_weapon_layout_index = NONE;
	g_new_hud_drawn_statuses[user_index].score_layout_index = NONE;
}

// Clears the HUD status last drawn for every local player.
// @retail 0x13ac30
void new_hud_clear_all_drawn_statuses(void)
{
	for (long user_index = 0; user_index < k_hud_user_count; user_index++)
	{
		new_hud_clear_drawn_status(user_index);
	}
}

// Updates the HUD warning sounds for the player's shield and the primary weapon's target lock.
// The warnings can start only for a living player with shields, outside cutscenes and once the HUD has stored
// a shield level. A sound that does not loop can finish after these conditions cease to hold.
// In multiplayer a falling shield gives no warning while its level is still 1 or more.
// @retail 0x13a720
void new_hud_update_warning_sounds(long user_index, s_hud_player_status const *status)
{
	s_new_hud_user *user = &g_new_hud_state->users[user_index];
	dword flags = 0;
	if (!(status->low_vitality_flags & k_hud_vitality_body_depleted_flag) && !(0.0f >= status->body_vitality) &&
		!cutscene_is_playing())
	{
		dword status_flags = 0;
		if (user->shown_shield != k_no_shown_shield && game_engine_player_has_shields(player_get_index(user_index)))
		{
			if (status->vitality_flags & k_hud_vitality_shield_recharging_flag)
				status_flags |= k_hud_sound_shield_recharging_flag;
			else
				status_flags &= ~k_hud_sound_shield_recharging_flag;
			if (user->shown_shield > status->shield_vitality)
				status_flags |= k_hud_sound_shield_falling_flag;
			else
				status_flags &= ~k_hud_sound_shield_falling_flag;
			if (status->shield_vitality < k_low_shield_sound_fraction && status->shield_vitality > 0.0f)
				status_flags |= k_hud_sound_shield_low_flag;
			else
				status_flags &= ~k_hud_sound_shield_low_flag;
			if (status->shield_vitality == 0.0f)
				status_flags |= k_hud_sound_shield_empty_flag;
			else
				status_flags &= ~k_hud_sound_shield_empty_flag;
			if (status->primary_weapon.is_locking_on)
				status_flags |= k_hud_sound_locking_on_flag;
			else
				status_flags &= ~k_hud_sound_locking_on_flag;
			if (status->primary_weapon.has_target_lock)
				status_flags |= k_hud_sound_target_locked_flag;
			else
				status_flags &= ~k_hud_sound_target_locked_flag;
		}
		flags = status_flags;
		if (g_current_game->game_mode == _game_mode_multiplayer && status->shield_vitality >= 1.0f)
			flags &= ~k_hud_sound_shield_falling_flag;
	}
	// The sound code updates only the low word of the active mask.
	new_hud_apply_sound_flags(user_index, flags, &g_hud_tag_settings->sounds,
		user->warning_sound_indices, (word *)&user->active_sound_mask);
}

// Sets the HUD flags for the object that the unit aims at.
// A unit that is not hostile gets its flag at any aim strength. The other flags need full strength for the primary
// weapon. Two of them are copied from the target marker on the model. The last says that a charged shot can track the
// target. For it, the status must hold a charged weapon with a HUD layout in either hand.
// @retail 0x13b164
void new_hud_status_set_target_flags(long unit_index, s_hud_player_status *status)
{
	s_unit_record *unit = UNIT_RECORD_AT(unit_index);
	s_unit_aim_target *aim = &unit->aim_target;
	status->target_flags = 0;
	if (aim->target_object_index != NONE)
	{
		s_object_common_datum *target = (s_object_common_datum *)object_try_get(aim->target_object_index, NONE);
		if (target)
		{
			s_object_definition *definition =
				(s_object_definition *)g_tag_instances[target->definition_index & k_tag_index_mask].bytes;
			if (((1 << target->object_type) & k_object_unit_mask) &&
				!game_is_team_hostile(unit->team, ((s_unit_record *)target)->team))
				status->target_flags |= k_hud_target_not_hostile_flag;
			long model_index = definition->model_tag_index;
			if (model_index != NONE && aim->target_marker_index != NONE &&
				aim->primary_aim_strength >= k_full_aim_strength)
			{
				s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
				if (aim->target_marker_index < model->target_count)
				{
					s_model_target *marker = &model->targets[aim->target_marker_index];
					if (marker->lock_on_flags & k_model_target_first_hud_mark_flag)
						status->target_flags |= k_hud_target_first_mark_flag;
					if (marker->lock_on_flags & k_model_target_second_hud_mark_flag)
						status->target_flags |= k_hud_target_second_mark_flag;
				}
			}
		}
		// Tracking uses the object and marker indices at the start of the aim record.
		if (((status->primary_weapon_layout_index != NONE && status->primary_weapon.is_charged) ||
			(status->secondary_weapon_layout_index != NONE && status->secondary_weapon.is_charged)) &&
			weapon_charged_shot_can_track((s_weapon_target_reference *)aim) &&
			aim->primary_aim_strength >= k_full_aim_strength)
			status->target_flags |= k_hud_target_trackable_flag;
	}
}

// Fills values with the four numbers the widget selects. selectors holds four values of e_hud_widget_input.
// Unknown selectors and weapon inputs without a weapon give zero. The two clocks with a condition give the game time
// in seconds while it holds and zero otherwise.
// @retail 0x13ad48
void new_hud_widget_get_inputs(long user_index, byte const *selectors, real *values, byte const *status_data,
	s_hud_weapon_record const *weapon)
{
	s_hud_player_status const *status = (s_hud_player_status const *)status_data;
	for (long i = 0; i < k_hud_widget_input_count; i++)
	{
		real value = 0.0f;
		switch (selectors[i])
		{
		case _hud_input_zero:
			value = 0.0f;
			break;
		case _hud_input_one:
			value = 1.0f;
			break;
		case _hud_input_game_seconds:
			value = g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick;
			break;
		case _hud_input_opacity:
			value = new_hud_get_opacity(user_index);
			break;
		// These values come from the player's status even when the widget has no weapon.
		case _hud_input_shield:
			value = status->shield_vitality;
			break;
		case _hud_input_body:
			value = status->body_vitality;
			break;
		case _hud_input_full_primary_aim:
			value = status->primary_aim_strength >= k_full_aim_strength ? 1.0f : 0.0f;
			break;
		case _hud_input_no_selected_grenades:
			value = status->selected_grenade_count == 0 ? 1.0f : 0.0f;
			break;
		case _hud_input_first_grenade_count:
			value = status->first_grenade_count;
			break;
		case _hud_input_second_grenade_count:
			value = status->second_grenade_count;
			break;
		case _hud_input_game_seconds_if_shield_low:
			value = status->shield_vitality < k_low_shield_blink_fraction ?
				g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick : 0.0f;
			break;
		case _hud_input_camouflage_left:
			value = 1.0f - status->camouflage_spent_fraction;
			break;
		case _hud_input_zero_32:
			value = 0.0f;
			break;
		case _hud_input_zero_33:
			value = 0.0f;
			break;
		// Weapon inputs fall back to zero when the weapon is absent.
		case _hud_input_loaded_rounds:
			value = weapon ? weapon->loaded_round_count : 0.0f;
			break;
		case _hud_input_heat:
			value = weapon ? weapon->heat : 0.0f;
			break;
		case _hud_input_battery_percent:
			value = weapon ? 100.0f - weapon->battery_used_fraction * 100.0f : 0.0f;
			break;
		case _hud_input_reserve_rounds:
			value = weapon ? weapon->reserve_round_count : 0.0f;
			break;
		case _hud_input_barrel_cycle:
			value = weapon ? weapon->barrel_cycle_fraction : 0.0f;
			break;
		case _hud_input_is_overheated:
			value = weapon && weapon->is_overheated ? 1.0f : 0.0f;
			break;
		case _hud_input_loaded_fraction:
			value = weapon && weapon->magazine_capacity ? (real)weapon->loaded_round_count / weapon->magazine_capacity :
				0.0f;
			break;
		case _hud_input_game_seconds_if_overheated:
			value = (weapon ? weapon->is_overheated : false) ?
				g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick : 0.0f;
			break;
		case _hud_input_battery_fraction:
			value = weapon ? 1.0f - weapon->battery_used_fraction : 0.0f;
			break;
		case _hud_input_target_fraction:
			value = weapon ? weapon->target_fraction : 0.0f;
			break;
		// Scores come from the status, but the lead is the value currently shown on screen.
		case _hud_input_score_fraction:
			value = status->score_fraction;
			break;
		case _hud_input_rival_score_fraction:
			value = status->rival_score_fraction;
			break;
		case _hud_input_shown_lead:
			value = g_new_hud_state->users[user_index].shown_lead;
			break;
		case _hud_input_charge_fraction:
			value = status->charge_fraction;
			break;
		}
		values[i] = value;
	}
}

/* Selects a layout's weapon by its e_hud_weapon_role and builds four masks of the conditions that hold now, for the
   unit, the target, the weapon and the game. Unit, seat and score layouts get a null weapon pointer.
   Three weapon conditions depend on the limits of a single widget and stay clear here. */
// @retail 0x13a050
void new_hud_build_condition_masks(byte const *status_data, long user_index, long weapon_role,
	s_hud_weapon_record const **weapon_out,
	word *unit_conditions_out, word *target_conditions_out, word *weapon_conditions_out, word *game_conditions_out)
{
	s_hud_player_status const *status = (s_hud_player_status const *)status_data;
	s_hud_weapon_record const *weapon;
	switch (weapon_role)
	{
	case _hud_weapon_primary:
		weapon = &status->primary_weapon;
		break;
	case _hud_weapon_secondary:
		weapon = &status->secondary_weapon;
		break;
	case _hud_weapon_stowed:
		weapon = &status->stowed_weapon;
		break;
	case _hud_weapon_vehicle:
		weapon = &status->vehicle_weapon;
		break;
	default:
		weapon = NULL;
		break;
	}

	/* Sets or clears the bits of mask. */
#define SET_CONDITION(bits, mask, condition) if (condition) { bits |= mask; } else { bits &= ~mask; }
	/* The unit: its grenades, weapons, zoom and equipment. */
	word unit_conditions = k_hud_unit_always_flag;
	SET_CONDITION(unit_conditions, k_hud_unit_no_grenade_type_flag, status->selected_grenade_type == NONE);
	SET_CONDITION(unit_conditions, k_hud_unit_first_grenade_type_flag, status->selected_grenade_type == 0);
	SET_CONDITION(unit_conditions, k_hud_unit_second_grenade_type_flag, status->selected_grenade_type == 1);
	SET_CONDITION(unit_conditions, k_hud_unit_holds_one_weapon_flag, status->holds_one_weapon);
	SET_CONDITION(unit_conditions, k_hud_unit_holds_two_weapons_flag, status->holds_two_weapons);
	SET_CONDITION(unit_conditions, k_hud_unit_not_zoomed_flag, status->magnification_step == NONE);
	SET_CONDITION(unit_conditions, k_hud_unit_first_zoom_step_flag, status->magnification_step == 0);
	SET_CONDITION(unit_conditions, k_hud_unit_second_zoom_step_flag, status->magnification_step == 1);
	/* The original does this twice. */
	SET_CONDITION(unit_conditions, k_hud_unit_second_zoom_step_flag, status->magnification_step == 1);
	SET_CONDITION(unit_conditions, k_hud_unit_seat_disallows_weapons_flag, status->seat_disallows_weapons);
	SET_CONDITION(unit_conditions, k_hud_unit_zoomed_with_nonzooming_weapon_flag, status->zoomed_with_nonzooming_weapon);
	SET_CONDITION(unit_conditions, k_hud_unit_has_motion_sensor_flag, status->has_motion_sensor);
	SET_CONDITION(unit_conditions, k_hud_unit_has_shields_flag, status->has_shields);
	SET_CONDITION(unit_conditions, k_hud_unit_alternate_style_flag, new_hud_is_alternate_style(user_index));

	/* What the unit aims at. The cast to char in the first test stands to match the original's code. */
	dword flags = status->target_flags;
	word target_conditions = 0;
	SET_CONDITION(target_conditions, k_hud_aims_at_not_hostile_flag, (char)flags & k_hud_target_not_hostile_flag);
	SET_CONDITION(target_conditions, k_hud_aims_at_trackable_flag, flags & k_hud_target_trackable_flag);
	SET_CONDITION(target_conditions, k_hud_aims_at_first_mark_flag, flags & k_hud_target_first_mark_flag);
	SET_CONDITION(target_conditions, k_hud_aims_at_second_mark_flag, flags & k_hud_target_second_mark_flag);
	SET_CONDITION(target_conditions, k_hud_aims_at_unused_flag, flags & k_hud_target_unused_flag);

	/* The weapon of the layout. new_hud_widget_conditions_met adds the three bits that depend on a widget's limits. */
	word weapon_conditions = 0;
	SET_CONDITION(weapon_conditions, k_hud_weapon_is_primary_flag, weapon_role == _hud_weapon_primary);
	SET_CONDITION(weapon_conditions, k_hud_weapon_is_secondary_flag, weapon_role == _hud_weapon_secondary);
	SET_CONDITION(weapon_conditions, k_hud_weapon_is_stowed_flag, weapon_role == _hud_weapon_stowed);
	SET_CONDITION(weapon_conditions, k_hud_weapon_overheated_flag, weapon ? weapon->is_overheated : false);
	weapon_conditions &= ~k_hud_weapon_depleted_flag;
	if (weapon)
	{
		if (weapon->magazine_capacity && !weapon->loaded_round_count && weapon->reserve_capacity &&
			!weapon->reserve_round_count)
		{
			weapon_conditions |= k_hud_weapon_depleted_flag;
		}
		if (weapon->battery_used_fraction >= 1.0f)
		{
			weapon_conditions |= k_hud_weapon_depleted_flag;
		}
	}
	SET_CONDITION(weapon_conditions, k_hud_weapon_can_lock_on_flag, weapon ? weapon->can_lock_on : false);
	SET_CONDITION(weapon_conditions, k_hud_weapon_locking_on_flag, weapon ? weapon->is_locking_on : false);
	SET_CONDITION(weapon_conditions, k_hud_weapon_target_locked_flag, weapon ? weapon->has_target_lock : false);

	/* The game: its kind, and what the score display shows. */
	bool multiplayer = g_current_game->game_mode == _game_mode_multiplayer;
	word game_conditions = status->game_mode == _hud_game_mode_campaign ? k_hud_game_campaign_flag : 0;
	SET_CONDITION(game_conditions, k_hud_game_cooperative_flag, status->game_mode == _hud_game_mode_cooperative);
	SET_CONDITION(game_conditions, k_hud_game_free_for_all_flag, multiplayer && !status->teams);
	SET_CONDITION(game_conditions, k_hud_game_teams_flag, multiplayer && status->teams);
	SET_CONDITION(game_conditions, k_hud_game_leading_flag, status->leading);
	SET_CONDITION(game_conditions, k_hud_game_not_leading_flag, !status->leading);
	SET_CONDITION(game_conditions, k_hud_game_has_timer_flag, status->timer);
	SET_CONDITION(game_conditions, k_hud_game_no_timer_flag, !status->timer);
	SET_CONDITION(game_conditions, k_hud_game_has_rival_flag, status->has_rival);
	SET_CONDITION(game_conditions, k_hud_game_no_rival_flag, !status->has_rival);
	SET_CONDITION(game_conditions, k_hud_game_shows_charge_flag, status->show_charge);
	SET_CONDITION(game_conditions, k_hud_game_has_talker_flag, status->has_talker);
#undef SET_CONDITION

	*weapon_out = weapon;
	*unit_conditions_out = unit_conditions;
	*target_conditions_out = target_conditions;
	*weapon_conditions_out = weapon_conditions;
	*game_conditions_out = game_conditions;
}

// Resets the HUD for a new map: fully opaque, with no warning sounds and no shield level shown yet.
// @retail 0x139152
void new_hud_initialize_for_new_map(void)
{
	s_new_hud_globals *globals = g_new_hud_state;

	memset(globals, 0, sizeof(s_new_hud_globals));
	globals->opacity = 1.0f;
	globals->target_opacity = 1.0f;
	globals->opacity_step = 0.0f;
	globals->player_index = NONE;
	globals->level_range_index = NONE;
	globals->is_visible = true;
	/* Both flags start true. The game never reads either one. */
	globals->unused_flag_1d4 = true;
	globals->unused_flag_1d3 = true;
	for (long i = 0; i < k_hud_user_count; i++)
	{
		/* Filling with 0xff sets each index to NONE. */
		memset(globals->users[i].warning_sound_indices, 0xff, sizeof(globals->users[i].warning_sound_indices));
		globals->users[i].shown_shield = k_no_shown_shield;
		globals->users[i].shield_fade_time = k_no_shield_fade;
		globals->users[i].shield_update_time = NONE;
	}
	memset(&globals->appearance, 0, sizeof(globals->appearance));
	new_hud_function_context_initialize();
	new_hud_clear_all_drawn_statuses();
}

// Packs the four colors of a player appearance for the HUD shaders and stores the appearance. The shaders
// read the colors from g_new_hud_function_context, which stands in for an object when they draw the HUD.
// @retail 0x1392f8
void new_hud_set_player_colors(s_player_appearance const *appearance)
{
	/* The original keeps this parameter on the stack; taking the address does that here. */
	s_player_appearance const *const *appearance_reference = &appearance;
	color3f colors[k_appearance_color_count];

	player_get_appearance_colors(NONE, false, appearance, colors);
	for (long i = 0; i < k_appearance_color_count; i++)
	{
		g_new_hud_function_context.tints[i] = pack_color3f(&colors[i]);
	}
	g_new_hud_function_context.tint_count = k_appearance_color_count;
	g_new_hud_state->appearance = **appearance_reference;
}

// Selects the player whose appearance supplies the HUD shader colors. NONE clears the player index but
// keeps the stored appearance and colors.
// @retail 0x1392c5
void new_hud_set_colored_player(long player_index)
{
	g_new_hud_state->player_index = player_index;
	if (player_index != NONE)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		// The player stores the appearance as a block of bytes.
		new_hud_set_player_colors((s_player_appearance const *)player->appearance);
	}
}

/* Reserves the HUD's part of the game state and clears the draw inputs and the statuses last drawn. */
// @retail 0x139130
void new_hud_allocate_state(void)
{
	g_new_hud_state = (s_new_hud_globals *)game_state_reserve_block("new hud", NULL, sizeof(s_new_hud_globals));
	memset(&g_interface_draw_inputs, 0, sizeof(g_interface_draw_inputs));
	new_hud_clear_all_drawn_statuses();
}

// Copies the local or rival score, variant name or clock from the status being loaded or drawn. text_token is the
// character that stands for it in a text. A missing status or any other character gives an empty string.
// @retail 0x13934d
void new_hud_get_score_text(long text_token, s_name_buffer *buffer)
{
	byte *status = (byte *)g_new_hud_state->current_status;
	if (status)
	{
		// The strings are reached by their byte offsets to match the original's code.
		wchar_t const *name;
		switch (text_token)
		{
		case _text_token_scoreboard_player_score:
			name = (wchar_t const *)(status + offsetof(s_hud_player_status, score_text));
			break;
		case _text_token_scoreboard_other_score:
			name = (wchar_t const *)(status + offsetof(s_hud_player_status, rival_text));
			break;
		case _text_token_scoreboard_variant_name:
			name = (wchar_t const *)(status + offsetof(s_hud_player_status, variant_name));
			break;
		case _text_token_scoreboard_time_left:
			name = (wchar_t const *)(status + offsetof(s_hud_player_status, timer_text));
			break;
		default:
			name = NULL;
			break;
		}
		if (name)
		{
			name_buffer_set(buffer, name);
			return;
		}
	}
	buffer->name[0] = 0;
}

// Tells whether the current view allows the HUD. It must be switched on, with no campaign modifier taking it
// away, and the view must be first-person, following or the spectator's. The scoreboard can still hide it.
// @retail 0x13939b
bool new_hud_is_shown()
{
	long user_index = g_render_view_storage.view_context.local_user;
	if ((camera_get_view_type(user_index) != _camera_view_other || camera_is_spectator(user_index)) &&
		camera_get_view_type(user_index) != _camera_view_scripted &&
		g_new_hud_state->is_visible && !campaign_modifier_is_active(_campaign_modifier_no_hud))
		return true;
	return false;
}

// Gets the layout size (e_hud_layout_size) for the viewport and widget anchor (e_hud_anchor).
// If render_is_widescreen() is true, bottom-right widgets use the quarter layout on a half screen.
// @retail 0x13a690
long new_hud_get_layout_size(long anchor)
{
	long result = _hud_layout_full_screen;
	short top = g_render_view_storage.camera.top;
	short bottom = g_render_view_storage.camera.bottom;

	if ((short)(g_render_view_storage.camera.right - g_render_view_storage.camera.left) < k_screen_width ||
		(short)(bottom - top) < k_screen_height)
	{
		if ((short)(g_render_view_storage.camera.right - g_render_view_storage.camera.left) < k_screen_width &&
			(short)(bottom - top) < k_screen_height)
			result = _hud_layout_quarter_screen;
		else
		{
			result = _hud_layout_half_screen;
			if (render_is_widescreen() && anchor == _hud_anchor_bottom_right)
				result = _hud_layout_quarter_screen;
		}
	}

	return result;
}

// Returns how much of a warning icon is left during its fade: its opacity or, with for_row_scale, the part of its
// full width that it takes in the row of icons. Both are 1 while no fade runs. The opacity falls to 0 in the first
// half of the fade and the space closes in the second half.
// @retail 0x200891
real new_hud_icon_pulse_fraction(s_interface_pulse const *pulse, bool for_row_scale)
{
	(void)&for_row_scale; /* keeps the parameter on the stack, as in the original */
	real fraction;
	if (!pulse->fade_ticks)
		fraction = 1.0f;
	else
		fraction = (real)pulse->fade_ticks * g_game_time_globals->seconds_per_tick * k_warning_icon_fades_per_second;
	if (for_row_scale)
		return PIN(fraction * 2.0, 0.0f, 1.0f);
	return PIN((fraction - 0.5f) * 2.0, 0.0f, 1.0f);
}

// Gives the space that a warning icon takes in the row of icons, as the part of a full icon. When enabled, it
// shrinks in the second half of the icon's fade. Otherwise it stays 1.
// @retail 0x2008fc
real new_hud_icon_pulse_scale(s_interface_pulse const *pulse, bool enabled)
{
	(void)&enabled; /* keeps the parameter on the stack, as in the original */
	real result;
	if (enabled)
		result = new_hud_icon_pulse_fraction(pulse, true);
	else
		result = 1.0f;
	return result;
}

/* Returns the local player's HUD state, which holds the warning icon timers. */
PRIVATE __forceinline s_new_hud_user *pulse_user(long user_index)
{
	return &g_new_hud_state->users[user_index];
}

// Advances a player's warning icons by one tick. Each icon runs through its flashes and then fades out.
// An icon that flashes again during its fade comes back two ticks of the fade at a time. The last flash ends in a
// fresh fade, even if the icon has not come back fully. new_hud_flash_warning_icon sets the length of the first flash,
// which can end together with another icon's. The later ones run their full length.
// @retail 0x2003dc
void new_hud_warning_icons_update(long user_index)
{
	s_new_hud_user *user = pulse_user(user_index);
	/* As in the original, the cursor stands on fade_ticks of an s_interface_pulse, with flash_ticks in front of it
	   and flashes_left behind it. */
	enum { _to_flash_ticks = -1, _to_flashes_left = 1 };
	for (long i = 0; i < k_hud_warning_icon_count; i++)
	{
		char *fade_ticks = (char *)user + offsetof(s_new_hud_user,
			pulses[0].fade_ticks) + i * sizeof(s_interface_pulse);
		if (fade_ticks[_to_flash_ticks] > 0)
		{
			if (--fade_ticks[_to_flash_ticks] == 0)
			{
				if (--fade_ticks[_to_flashes_left] > 0)
					fade_ticks[_to_flash_ticks] = (char)game_time_seconds_to_ticks(k_warning_icon_flash_seconds);
				else
					fade_ticks[0] = (char)game_time_seconds_to_ticks(k_warning_icon_fade_seconds);
			}
			else if (fade_ticks[0])
			{
				fade_ticks[0] += 2;
				if ((real)fade_ticks[0] * g_game_time_globals->seconds_per_tick > k_warning_icon_fade_seconds)
					fade_ticks[0] = 0;
			}
		}
		else if (fade_ticks[0] > 0)
			fade_ticks[0]--;
	}
}

// Starts a fade of the whole HUD to the target opacity. Zero seconds sets it at once.
// Any other duration rounds to whole game ticks, with a minimum of one tick.
// @retail 0x13b306
void __stdcall new_hud_fade_start(real target_opacity, real seconds)
{
	if (seconds == 0.0f)
	{
		s_new_hud_globals *globals = g_new_hud_state;
		globals->opacity = target_opacity;
		globals->target_opacity = target_opacity;
		globals->opacity_step = 0.0f;
	}
	else
	{
		long ticks = game_time_seconds_to_ticks(seconds);
		if (ticks <= 1)
			ticks = 1;
		s_new_hud_globals *globals = g_new_hud_state;
		globals->target_opacity = target_opacity;
		globals->opacity_step = (target_opacity - globals->opacity) / ticks;
	}
}

/* Moves the opacity of the whole HUD one tick towards its target and stops it there. */
// @retail 0x13b285
void new_hud_fade_update()
{
	s_new_hud_globals *globals = g_new_hud_state;
	if (globals->target_opacity > globals->opacity)
	{
		globals->opacity += (real)fabs(globals->opacity_step);
		if (globals->opacity > globals->target_opacity)
		{
			globals->opacity = globals->target_opacity;
			globals->opacity_step = 0.0f;
		}
	}
	else if (globals->opacity > globals->target_opacity)
	{
		globals->opacity -= (real)fabs(globals->opacity_step);
		if (globals->target_opacity > globals->opacity)
		{
			globals->opacity = globals->target_opacity;
			globals->opacity_step = 0.0f;
		}
	}
}

// Returns true if at least one required condition holds and no excluded condition holds.
// With a weapon, the widget's limits determine three of its condition bits before the test.
// @retail 0x13ac87
bool new_hud_widget_conditions_met(s_condition_masks const *masks, word unit_conditions, word target_conditions,
	word game_conditions, s_hud_weapon_record const *weapon, word weapon_conditions)
{
	if (weapon)
	{
		if (masks->battery_used_limit > weapon->battery_used_fraction)
		{
			weapon_conditions |= k_hud_weapon_battery_used_below_limit_flag;
		}
		else
		{
			weapon_conditions &= ~k_hud_weapon_battery_used_below_limit_flag;
		}
		if (weapon->loaded_round_count < masks->loaded_round_limit)
		{
			weapon_conditions |= k_hud_weapon_loaded_below_limit_flag;
		}
		else
		{
			weapon_conditions &= ~k_hud_weapon_loaded_below_limit_flag;
		}
		if (weapon->reserve_round_count < masks->reserve_round_limit)
		{
			weapon_conditions |= k_hud_weapon_reserve_below_limit_flag;
		}
		else
		{
			weapon_conditions &= ~k_hud_weapon_reserve_below_limit_flag;
		}
	}

	if ((masks->required[_hud_conditions_unit] & unit_conditions) ||
		(masks->required[_hud_conditions_target] & target_conditions) ||
		(masks->required[_hud_conditions_weapon] & weapon_conditions) ||
		(masks->required[_hud_conditions_game] & game_conditions))
	{
		if (!(masks->excluded[_hud_conditions_unit] & unit_conditions) &&
			!(masks->excluded[_hud_conditions_target] & target_conditions) &&
			!(masks->excluded[_hud_conditions_weapon] & weapon_conditions) &&
			!(masks->excluded[_hud_conditions_game] & game_conditions))
		{
			return true;
		}
	}
	return false;
}

/* Returns the percentage of the battery the weapon has used, rounded toward zero. */
static __forceinline long hud_weapon_battery_used_percent(s_hud_weapon_record const *weapon)
{
	return real_truncate(weapon->battery_used_fraction * 100.0f);
}

// Gets the warning icon (e_hud_warning_icon) that suits the ammunition of a weapon, or NONE for a weapon without a
// layout. With no reserve capacity, a low or empty battery takes precedence over the reserve warnings.
// An empty reserve has its own icon, even during a reload. The reload icon stands for a reserve that is not low, or
// for a low one while the weapon is reloading or chambering a round. The caller must know that a warning is due: a
// full weapon gets an icon too.
// @retail 0x13b083
long new_hud_get_ammunition_warning(long layout_index, s_hud_weapon_record const *weapon)
{
	long result = NONE;
	if (layout_index != NONE)
	{
		s_new_hud_layout_definition *layout =
			(s_new_hud_layout_definition *)g_tag_instances[layout_index & k_tag_index_mask].bytes;
		if (weapon->reserve_capacity == 0 && 100 - PIN(hud_weapon_battery_used_percent(weapon), 0, 100) == 0)
		{
			result = _hud_warning_empty_battery;
		}
		else if (weapon->reserve_capacity == 0 &&
			layout->low_battery_percent >= (1.0f - weapon->battery_used_fraction) * 100.0f)
		{
			result = _hud_warning_low_battery;
		}
		else if (weapon->reserve_round_count == 0)
		{
			result = _hud_warning_no_reserve;
		}
		else if (weapon->reserve_round_count > layout->low_reserve_threshold || weapon->is_magazine_busy)
		{
			result = _hud_warning_reload;
		}
		else
			result = _hud_warning_low_reserve;
	}
	return result;
}

// Flashes a warning icon while a weapon has few loaded rounds or, without a magazine, a low battery: three times at
// the start and then once every five seconds. Meanwhile a held trigger can ask for a flash on every tick and restart
// the five seconds. With a magazine, that takes an empty reserve, or a low one while the magazine is idle.
// A separate test requests a flash for a low or empty battery if the weapon has no reserve capacity.
// The three records arrive as bytes: s_hud_weapon_record,
// s_ammunition_warning_state and s_hud_player_status.
// @retail 0x13aa27
void new_hud_update_ammunition_warning(long user_index, byte const *weapon_status_data, byte *warning_state_data,
	long layout_index, byte const *status_data)
{
	s_hud_weapon_record const *weapon = (s_hud_weapon_record const *)weapon_status_data;
	s_ammunition_warning_state *warning = (s_ammunition_warning_state *)warning_state_data;
	/* Nothing reads the status here. The original keeps it on the stack; taking the address does that. */
	byte const *const *status_reference = &status_data;

	/* Changing weapons clears the previous warning but leaves the icon timers alone. */
	if (weapon->object_index != warning->weapon_index)
	{
		warning->warning_kind = _ammunition_warning_none;
		warning->weapon_index = weapon->object_index;
	}
	if (layout_index != NONE)
	{
		s_new_hud_layout_definition *layout =
			(s_new_hud_layout_definition *)g_tag_instances[layout_index & k_tag_index_mask].bytes;
		byte previous_kind = warning->warning_kind;
		byte current_kind = _ammunition_warning_none;
		if (weapon->magazine_capacity == 0)
		{
			if (layout->low_battery_percent >= (1.0f - weapon->battery_used_fraction) * 100.0f)
				current_kind = _ammunition_warning_battery;
		}
		else if (weapon->loaded_round_count <= layout->low_magazine_threshold)
		{
			current_kind = _ammunition_warning_rounds;
		}

		/* A warning that begins now. */
		if (current_kind != previous_kind && current_kind != _ammunition_warning_none)
		{
			long starting_icon = new_hud_get_ammunition_warning(layout_index, weapon);
			if (starting_icon != NONE)
				new_hud_flash_warning_icon(user_index, starting_icon, k_new_ammunition_warning_flashes, NONE);
			warning->repeat_ticks = (byte)game_time_seconds_to_ticks(k_ammunition_warning_repeat_seconds);
		}
		if (current_kind != _ammunition_warning_none)
		{
			/* Remind the player after a while. */
			if (--warning->repeat_ticks == 0)
			{
				long repeated_icon = new_hud_get_ammunition_warning(layout_index, weapon);
				warning->repeat_ticks = (byte)game_time_seconds_to_ticks(k_ammunition_warning_repeat_seconds);
				if (repeated_icon != NONE)
					new_hud_flash_warning_icon(user_index, repeated_icon, 1, NONE);
			}

			/* A held trigger brings the reminder forward. An icon that already flashes does not start again. */
			if (weapon->magazine_capacity != 0 && weapon->is_trigger_pressed)
			{
				if (weapon->reserve_round_count == 0)
				{
					new_hud_flash_warning_icon(user_index, _hud_warning_no_reserve, 1, NONE);
					warning->repeat_ticks = (byte)game_time_seconds_to_ticks(k_ammunition_warning_repeat_seconds);
				}
				else if (weapon->reserve_round_count <= layout->low_reserve_threshold && !weapon->is_magazine_busy)
				{
					new_hud_flash_warning_icon(user_index, _hud_warning_low_reserve, 1, NONE);
					warning->repeat_ticks = (byte)game_time_seconds_to_ticks(k_ammunition_warning_repeat_seconds);
				}
			}
			if (weapon->reserve_capacity == 0 && weapon->is_trigger_pressed)
			{
				if (100 - PIN(hud_weapon_battery_used_percent(weapon), 0, 100) == 0)
				{
					new_hud_flash_warning_icon(user_index, _hud_warning_empty_battery, 1, NONE);
					warning->repeat_ticks = (byte)game_time_seconds_to_ticks(k_ammunition_warning_repeat_seconds);
				}
				else if (layout->low_battery_percent >= (1.0f - weapon->battery_used_fraction) * 100.0f)
				{
					new_hud_flash_warning_icon(user_index, _hud_warning_low_battery, 1, NONE);
					warning->repeat_ticks = (byte)game_time_seconds_to_ticks(k_ammunition_warning_repeat_seconds);
				}
			}
		}
		warning->warning_kind = current_kind;
	}
}

/* Copies a localized HUD message into a buffer of k_hud_message_text_length UTF-16 code units.
   Missing settings, strings or language data give an empty string. */
// @retail 0x13925f
void hud_get_message_text(long string_handle, word *buffer)
{
	s_hud_globals_definition *definition = g_hud_tag_settings;

	buffer[0] = 0;
	if (definition && definition->string_list != NONE)
	{
		localized_text_copy(definition->string_list, string_handle, buffer);
	}
}

// Fills a weapon record of the HUD with the weapon's first magazine, battery, heat, trigger and lock state
// and writes the layout tag index or NONE to layout_index_out.
// @retail 0x13afa9
void new_hud_status_set_weapon(long weapon_index, long *layout_index_out, s_hud_weapon_record *record)
{
	s_object_common_datum *weapon = OBJECT_DATUM_AT(weapon_index);
	s_weapon_status status;
	weapon_get_status(weapon_index, &status);
	record->is_overheated = status.is_overheated;
	// The casts to int stand to match the original's code.
	record->loaded_round_count = status.magazines[(int)_first_magazine].loaded_round_count;
	record->magazine_capacity = status.magazines[(int)_first_magazine].magazine_capacity;
	record->reserve_round_count = status.magazines[(int)_first_magazine].reserve_round_count;
	record->reserve_capacity = status.magazines[(int)_first_magazine].reserve_capacity;
	record->is_magazine_busy = status.magazines[(int)_first_magazine].active;
	record->is_trigger_pressed = status.is_trigger_pressed;
	record->is_charged = status.is_charged;
	record->can_lock_on = status.can_lock_on;
	record->is_locking_on = status.is_locking_on;
	record->heat = status.heat;
	record->battery_used_fraction = status.battery_used_fraction;
	record->barrel_cycle_fraction = status.barrel_cycle_fraction;
	record->object_index = weapon_index;
	record->has_target_lock = status.has_target_lock;
	record->valid = true;
	record->target_fraction = status.target_fraction;
	record->target_position = status.target_position;
	*layout_index_out =
		((s_weapon_definition *)g_tag_instances[weapon->definition_index & k_tag_index_mask].bytes)->hud_layout_index;
}

// Requests the images and characters that a layout's widgets need and returns true if all of them are ready.
// Only widgets whose conditions hold count. Characters are looked up in the font set at the time, which can differ from
// the widget's own. The check passes if that font is not available.
// @retail 0x13a3c6
bool new_hud_layout_is_loaded(long layout_index, long user_index, byte const *status_data, long weapon_role)
{
	s_hud_player_status const *status = (s_hud_player_status const *)status_data;
	/* The original keeps this flag on the stack and reads it again at the end. */
	bool success;
	bool *const &kept = &success;
	*kept = true;
	s_new_hud_layout_definition const *layout =
		(s_new_hud_layout_definition const *)g_tag_instances[layout_index & k_tag_index_mask].bytes;
	word unit_conditions = 0;
	word target_conditions = 0;
	word weapon_conditions = 0;
	word game_conditions = 0;
	s_hud_weapon_record const *weapon;
	new_hud_build_condition_masks(status_data, user_index, weapon_role, &weapon, &unit_conditions, &target_conditions,
		&weapon_conditions, &game_conditions);
	// Each kind of widget has a loop that steps through the tag's bytes, as in the original. An overlay or a bitmap
	// needs no inputs to load, but the original gets them all the same.
	if (layout->overlay_widget_count > 0)
	{
		long widget_offset = 0;
		long remaining_count = layout->overlay_widget_count;
		do
		{
			s_new_hud_overlay_widget const *widget =
				(s_new_hud_overlay_widget const *)(layout->overlay_widgets + widget_offset);
			if (new_hud_widget_conditions_met(&widget->conditions, unit_conditions, target_conditions,
				game_conditions, weapon, weapon_conditions))
			{
				real input_values[k_hud_widget_input_count];
				new_hud_widget_get_inputs(user_index, widget->input_selectors, input_values, status_data, weapon);
				if (!new_hud_overlay_is_ready(widget, user_index))
				{
					success = false;
				}
			}
			widget_offset += sizeof(s_new_hud_overlay_widget);
		}
		while (--remaining_count);
	}
	// Bitmap requests continue even while an overlay loads.
	if (layout->bitmap_widget_count > 0)
	{
		long widget_offset = 0;
		long remaining_count = layout->bitmap_widget_count;
		do
		{
			s_new_hud_bitmap_widget const *widget =
				(s_new_hud_bitmap_widget const *)(layout->bitmap_widgets + widget_offset);
			if (new_hud_widget_conditions_met(&widget->conditions, unit_conditions, target_conditions,
				game_conditions, weapon, weapon_conditions))
			{
				real input_values[k_hud_widget_input_count];
				new_hud_widget_get_inputs(user_index, widget->input_selectors, input_values, status_data, weapon);
				if (!new_hud_bitmap_is_ready(user_index, status_data, widget))
				{
					success = false;
				}
			}
			widget_offset += sizeof(s_new_hud_bitmap_widget);
		}
		while (--remaining_count);
	}
	// The formatted text determines which characters the font needs.
	if (layout->text_widget_count > 0)
	{
		long widget_offset = 0;
		long remaining_count = layout->text_widget_count;
		do
		{
			s_text_widget const *widget = (s_text_widget const *)(layout->text_widgets + widget_offset);
			if (new_hud_widget_conditions_met(&widget->conditions, unit_conditions, target_conditions,
				game_conditions, weapon, weapon_conditions))
			{
				real input_values[k_hud_widget_input_count];
				new_hud_widget_get_inputs(user_index, widget->input_selectors, input_values, status_data, weapon);
				if (!new_hud_text_is_ready(widget, user_index, status,
					(color4f const *)input_values))
				{
					success = false;
				}
			}
			widget_offset += sizeof(s_text_widget);
		}
		while (--remaining_count);
	}
	return success;
}

// Draws the widgets of a layout whose conditions hold: first the overlays, then the bitmaps, then the texts.
// Each one gets the four numbers it selects. The functions that draw them can still leave one out, for example a text
// whose characters are not loaded yet.
// @retail 0x13a532
void new_hud_layout_draw(long layout_index, long user_index, byte const *status_data, long weapon_role)
{
	s_new_hud_layout_definition const *layout =
		(s_new_hud_layout_definition const *)g_tag_instances[layout_index & k_tag_index_mask].bytes;
	word unit_conditions = 0;
	word target_conditions = 0;
	word weapon_conditions = 0;
	word game_conditions = 0;
	s_hud_weapon_record const *weapon;
	new_hud_build_condition_masks(status_data, user_index, weapon_role, &weapon, &unit_conditions, &target_conditions,
		&weapon_conditions, &game_conditions);
	// Overlay effects cover the player's view behind the other widgets.
	if (layout->overlay_widget_count > 0)
	{
		long widget_offset = 0;
		long remaining_count = layout->overlay_widget_count;
		do
		{
			s_new_hud_overlay_widget const *widget =
				(s_new_hud_overlay_widget const *)(layout->overlay_widgets + widget_offset);
			if (new_hud_widget_conditions_met(&widget->conditions, unit_conditions, target_conditions,
				game_conditions, weapon, weapon_conditions))
			{
				real input_values[k_hud_widget_input_count];
				new_hud_widget_get_inputs(user_index, widget->input_selectors, input_values, status_data, weapon);
				new_hud_draw_overlay_widget(widget, user_index, (color4f const *)input_values);
			}
			widget_offset += sizeof(s_new_hud_overlay_widget);
		}
		while (--remaining_count);
	}
	// Bitmaps can take their colors from the player or rival.
	if (layout->bitmap_widget_count > 0)
	{
		long widget_offset = 0;
		long remaining_count = layout->bitmap_widget_count;
		do
		{
			s_new_hud_bitmap_widget const *widget =
				(s_new_hud_bitmap_widget const *)(layout->bitmap_widgets + widget_offset);
			if (new_hud_widget_conditions_met(&widget->conditions, unit_conditions, target_conditions,
				game_conditions, weapon, weapon_conditions))
			{
				real input_values[k_hud_widget_input_count];
				new_hud_widget_get_inputs(user_index, widget->input_selectors, input_values, status_data, weapon);
				new_hud_draw_bitmap_widget(user_index, (s_hud_player_status const *)status_data, widget,
					(color4f const *)input_values);
			}
			widget_offset += sizeof(s_new_hud_bitmap_widget);
		}
		while (--remaining_count);
	}
	// Numbers, names and messages appear over the images.
	if (layout->text_widget_count > 0)
	{
		long widget_offset = 0;
		long remaining_count = layout->text_widget_count;
		do
		{
			s_text_widget const *widget = (s_text_widget const *)(layout->text_widgets + widget_offset);
			if (new_hud_widget_conditions_met(&widget->conditions, unit_conditions, target_conditions,
				game_conditions, weapon, weapon_conditions))
			{
				real input_values[k_hud_widget_input_count];
				new_hud_widget_get_inputs(user_index, widget->input_selectors, input_values, status_data, weapon);
				// This function takes both records as bytes and the inputs as plain numbers.
				new_hud_draw_text_widget(user_index, status_data, (byte const *)widget, input_values);
			}
			widget_offset += sizeof(s_text_widget);
		}
		while (--remaining_count);
	}
}

// Requests the images and characters for all layouts of a status and returns true if they are ready.
// Makes the status current, because the score texts are read from it. The original checks the stowed weapon's layout
// twice.
// @retail 0x1393f3
bool new_hud_status_is_loaded(long user_index, byte *status_data)
{
	s_hud_player_status *status = (s_hud_player_status *)status_data;
	bool is_loaded = true;
	g_new_hud_state->current_status = status;
	// Each weapon requests its own layout even if another is loading.
	if (status->stowed_weapon_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->stowed_weapon_layout_index, user_index, status_data, _hud_weapon_stowed))
		{
			is_loaded = false;
		}
	}
	if (status->vehicle_weapon_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->vehicle_weapon_layout_index, user_index, status_data,
			_hud_weapon_vehicle))
		{
			is_loaded = false;
		}
	}
	if (status->primary_weapon_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->primary_weapon_layout_index, user_index, status_data,
			_hud_weapon_primary))
		{
			is_loaded = false;
		}
	}
	if (status->secondary_weapon_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->secondary_weapon_layout_index, user_index, status_data,
			_hud_weapon_secondary))
		{
			is_loaded = false;
		}
	}
	if (status->stowed_weapon_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->stowed_weapon_layout_index, user_index, status_data, _hud_weapon_stowed))
		{
			is_loaded = false;
		}
	}
	// Weapon inputs read as zero for score, unit and seat layouts.
	if (status->score_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->score_layout_index, user_index, status_data, _hud_weapon_none))
		{
			is_loaded = false;
		}
	}
	if (status->unit_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->unit_layout_index, user_index, status_data, _hud_weapon_none))
		{
			is_loaded = false;
		}
	}
	if (status->seat_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->seat_layout_index, user_index, status_data, _hud_weapon_none))
		{
			is_loaded = false;
		}
	}
	return is_loaded;
}

// Makes this status current and draws all its layouts for the weapons, score display, unit and seat. The original
// draws the layout of the stowed weapon twice.
// @retail 0x1394b9
void new_hud_status_draw(long user_index, byte *status_data)
{
	s_hud_player_status *status = (s_hud_player_status *)status_data;
	g_new_hud_state->current_status = status;
	if (status->stowed_weapon_layout_index != NONE)
	{
		new_hud_layout_draw(status->stowed_weapon_layout_index, user_index, status_data, _hud_weapon_stowed);
	}
	if (status->vehicle_weapon_layout_index != NONE)
	{
		new_hud_layout_draw(status->vehicle_weapon_layout_index, user_index, status_data, _hud_weapon_vehicle);
	}
	if (status->primary_weapon_layout_index != NONE)
	{
		new_hud_layout_draw(status->primary_weapon_layout_index, user_index, status_data, _hud_weapon_primary);
	}
	if (status->secondary_weapon_layout_index != NONE)
	{
		new_hud_layout_draw(status->secondary_weapon_layout_index, user_index, status_data, _hud_weapon_secondary);
	}
	if (status->stowed_weapon_layout_index != NONE)
	{
		new_hud_layout_draw(status->stowed_weapon_layout_index, user_index, status_data, _hud_weapon_stowed);
	}
	if (status->score_layout_index != NONE)
	{
		new_hud_layout_draw(status->score_layout_index, user_index, status_data, _hud_weapon_none);
	}
	if (status->unit_layout_index != NONE)
	{
		new_hud_layout_draw(status->unit_layout_index, user_index, status_data, _hud_weapon_none);
	}
	if (status->seat_layout_index != NONE)
	{
		new_hud_layout_draw(status->seat_layout_index, user_index, status_data, _hud_weapon_none);
	}
}

/* Returns the local player's unit index, or NONE if the player is inactive or has no unit. */
__forceinline long local_player_find_unit(long local_player_index)
{
	long unit_index;
	if (local_player_is_active(local_player_index))
	{
		long player_index = player_get_index(local_player_index);
		unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
	}
	else
		unit_index = NONE;
	return unit_index;
}

// Advances the warnings, sounds, displayed shield level and score lead of one player by one tick.
// The HUD holds the old shield level for half a second. The hold starts at the drop if shield_fade_time is negative
// or exceeds one second. Otherwise it starts at the last shield update. Further drops during the hold do not
// extend it. A rise above the level shown ends it at once.
// While the score is shown, the lead indicator takes half a second to move between 0 and 1.
// @retail 0x13a838
void __stdcall new_hud_update_local_player(long user_index)
{
	/* The original keeps this parameter on the stack; taking the address does that here. */
	long const *user_index_reference = &user_index;
	/* The player's entry in users. The byte calculation stands to match the original's code. */
	s_new_hud_user *user_state = (s_new_hud_user *)((byte *)g_new_hud_state + user_index * sizeof(s_new_hud_user));
	/* The status stands in an array of bytes, because updates_score_lead below is read as a byte of it. */
	byte local_status[sizeof(s_hud_player_status)];
	s_hud_player_status *status = (s_hud_player_status *)local_status;
	new_hud_warning_icons_update(user_index);
	hud_player_status_build(status, user_index);
	new_hud_update_warning_sounds(user_index, status);

	/* Move the score lead indicator. The byte is read without its field to match the original's code. */
	if (local_status[offsetof(s_hud_player_status, updates_score_lead)])
	{
		real target_lead = status->leading ? 1.0f : 0.0f;
		real *shown_lead = &user_state->shown_lead;
		if (*shown_lead != target_lead)
		{
			real step = k_hud_lead_per_second / g_game_time_globals->ticks_per_second;
			if (target_lead > *shown_lead)
			{
				real next_lead = *shown_lead + step;
				*shown_lead = next_lead > 1.0f ? 1.0f : next_lead;
			}
			else
			{
				real next_lead = *shown_lead - step;
				*shown_lead = next_lead > 0.0f ? next_lead : 0.0f;
			}
		}
	}

	/* The shield level shown. shield_fade_time is zero during the hold, then counts seconds from the start of
	   the hold. A rise above the level shown sets it to a negative value. */
	long unit_index = local_player_find_unit(user_index);
	if (unit_index != NONE)
	{
		s_object_common_datum const *unit = OBJECT_DATUM_AT(unit_index);
		if (user_state->shown_shield > unit->shield_vitality)
		{
			// Without a recent drop the hold starts now. If a hold has ended but its drop does not count as over yet,
			// the new hold starts at the last update. During a hold shield_update_time keeps the tick it started.
			if (user_state->shield_fade_time < 0.0f || user_state->shield_fade_time > k_shield_fade_out_seconds)
				user_state->shield_update_time = g_game_time_globals->game_time;
			long last_update_time = user_state->shield_update_time;
			if (k_shield_drop_hold_seconds >
				(g_game_time_globals->game_time - last_update_time) * g_game_time_globals->seconds_per_tick)
				user_state->shield_fade_time = 0.0f;
			else
			{
				user_state->shown_shield = unit->shield_vitality;
				user_state->shield_fade_time +=
					(g_game_time_globals->game_time - last_update_time) * g_game_time_globals->seconds_per_tick;
				user_state->shield_update_time = g_game_time_globals->game_time;
			}
		}
		else
		{
			if (unit->shield_vitality > user_state->shown_shield)
			{
				user_state->shown_shield = unit->shield_vitality;
				user_state->shield_fade_time = k_no_shield_fade;
			}
			else
			{
				user_state->shown_shield = unit->shield_vitality;
				if (user_state->shield_fade_time > 0.0f)
					user_state->shield_fade_time += (g_game_time_globals->game_time - user_state->shield_update_time) *
						g_game_time_globals->seconds_per_tick;
			}
			user_state->shield_update_time = g_game_time_globals->game_time;
		}
	}

	/* Warn of the ammunition of each hand's weapon. */
	long layout_index = status->primary_weapon_layout_index;
	if (layout_index != NONE)
		new_hud_update_ammunition_warning(user_index, (byte const *)&status->primary_weapon,
			(byte *)&user_state->primary_warning, layout_index, (byte const *)status);
	layout_index = status->secondary_weapon_layout_index;
	if (layout_index != NONE)
		new_hud_update_ammunition_warning(user_index, (byte const *)&status->secondary_weapon,
			(byte *)&user_state->secondary_warning, layout_index, (byte const *)status);
}

// Advances the HUD of every local player by one tick, and the fade that they share. A slot without a player lets go
// of its warning sounds: loops are asked to stop and other sounds finish on their own.
// @retail 0x1391ed
void new_hud_update(void)
{
	word active_mask = 0;
	new_hud_fade_update();
	for (long active_index = first_user_with_a_player(); active_index != NONE;
		active_index = next_user_with_a_player(active_index))
	{
		active_mask |= 1 << active_index;
		new_hud_update_local_player(active_index);
	}
	for (long user_index = 0; user_index < k_hud_user_count; user_index++)
	{
		if (!(active_mask & (1 << user_index)))
		{
			s_new_hud_user *user = &g_new_hud_state->users[user_index];
			// The sound code updates only the low word of the active mask.
			new_hud_apply_sound_flags(user_index, 0, &g_hud_tag_settings->sounds,
				user->warning_sound_indices, (word *)&user->active_sound_mask);
		}
	}
}
