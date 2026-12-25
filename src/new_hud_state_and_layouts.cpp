// @flags /O1 /Oi /arch:SSE /Gr
/* The HUD's state for each local player and the layouts it draws: opacity and fading, shield and ammunition
   warnings with their sounds, and the conditions and input values that decide what each widget shows. */

#include "object_kinds.h"
#include "hud_status.h"
#include "hud_widgets.h"
#include "view_context_storage.h"
#include "object_tag_definitions.h"
#include "player_datum.h"
#include "object_datum.h"
#include "hud_messages.h"

#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include "player_team_colors.h"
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
#include "new_hud_widget_layout.h"
#include "new_hud_overlay_loading.h"
#include "new_hud_bitmap_loading.h"
#include "new_hud_overlay_drawing.h"
#include "new_hud_bitmap_drawing.h"
#include "new_hud_text_drawing.h"
#include "hud_player_status.h"
#include "player_lifecycle.h"

/* the values the interface draws with, cleared each game; the last four are the HUD opacity of each user */
struct s_shader_player_values
{
	byte unknown00[0x70];
	real user_values[4];
};

s_shader_player_values g_interface_draw_inputs;

s_hud_player_status g_new_hud_drawn_statuses[4];

// @retail 0x139296
void new_hud_set_opacity(long user_index, real value)
{
	if (user_index >= 0 && user_index < 4)
	{
		g_interface_draw_inputs.user_values[user_index] = value;
	}
}

// Gets the opacity of the HUD of a local player, or 1 if the index is not valid.
// @retail 0x1392a9
real new_hud_get_opacity(long user_index)
{
	if (user_index >= 0 && user_index < 4)
	{
		return g_interface_draw_inputs.user_values[user_index];
	}
	return 1.0f;
}

// Lowers the shield level that the HUD of a player shows by an amount. The damage code calls it while
// a shield above its maximum drains away.
// @retail 0x13a6e8
void new_hud_lower_shown_shield(long player_index, real amount)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long user_index = player->user_index;
	if (user_index != NONE)
	{
		s_new_hud_user *state = (s_new_hud_user *)(user_index * sizeof(s_new_hud_user) + (byte *)g_new_hud_state);
		state->shown_shield = state->shown_shield - amount;
	}
}

// Clears the HUD status last drawn for a local player, which is drawn again while a new one still loads.
// @retail 0x13ac42
void new_hud_clear_drawn_status(long index)
{
	memset(&g_new_hud_drawn_statuses[index], 0, sizeof(s_hud_player_status));
	g_new_hud_drawn_statuses[index].unit_layout_index = NONE;
	g_new_hud_drawn_statuses[index].seat_layout_index = NONE;
	g_new_hud_drawn_statuses[index].vehicle_weapon_layout_index = NONE;
	g_new_hud_drawn_statuses[index].primary_weapon_layout_index = NONE;
	g_new_hud_drawn_statuses[index].secondary_weapon_layout_index = NONE;
	g_new_hud_drawn_statuses[index].stowed_weapon_layout_index = NONE;
	g_new_hud_drawn_statuses[index].score_layout_index = NONE;
}

// @retail 0x13ac30
void new_hud_clear_all_drawn_statuses(void)
{
	for (long index = 0; index < 4; index++)
	{
		new_hud_clear_drawn_status(index);
	}
}

// Shield and lock sounds require a living player with shields and a known shield level outside cutscenes.
// Bits 1, 2, 4 and 8 mean recharging, falling, above zero but below a quarter, and empty. Multiplayer
// ignores falls to full or higher. Bits 0x100 and 0x200 mean acquiring and holding a target lock.
// @retail 0x13a720
void new_hud_update_warning_sounds(long user_index, s_hud_player_status const *status)
{
	s_new_hud_user *user = &((s_new_hud_globals *)g_new_hud_state)->users[user_index];
	dword flags = 0;
	if (!(status->low_vitality_flags & 4) && !(0.0f >= status->body_vitality) && !cutscene_is_playing())
	{
		dword status_flags = 0;
		if (user->shown_shield != -1.0f && game_engine_player_has_shields(player_get_index(user_index)))
		{
			if (status->vitality_flags & 0x200)
				status_flags |= 1;
			else
				status_flags &= ~1;
			if (user->shown_shield > status->shield_vitality)
				status_flags |= 2;
			else
				status_flags &= ~2;
			if (status->shield_vitality < 0.25f && status->shield_vitality > 0.0f)
				status_flags |= 4;
			else
				status_flags &= ~4;
			if (status->shield_vitality == 0.0f)
				status_flags |= 8;
			else
				status_flags &= ~8;
			if (status->primary_weapon.is_locking_on)
				status_flags |= 0x100;
			else
				status_flags &= ~0x100;
			if (status->primary_weapon.has_target_lock)
				status_flags |= 0x200;
			else
				status_flags &= ~0x200;
		}
		flags = status_flags;
		if (g_current_game->game_type == 2 && status->shield_vitality >= 1.0f)
			flags &= ~2;
	}
	new_hud_apply_sound_flags(user_index, flags, &g_hud_tag_settings->sounds,
		user->warning_sound_indices, (word *)&user->active_sound_mask);
}

struct s_unit_aim_target
{
	long object_index;
	long seat_index;
	byte unknown08[0x1c - 8];
	real value;
};

struct s_hud_unit_view
{
	long definition_index;
	byte unknown04[0xaa - 4];
	byte type;
	byte unknownab[0x138 - 0xab];
	short team;
	byte unknown13a[0x1c8 - 0x13a];
	s_unit_aim_target pair;
};

struct s_hud_object_header_view
{
	byte unknown00[8];
	s_hud_unit_view *object;
};

struct s_object;

// Bit 1 marks a nonhostile unit. At an aim value of at least 1, marker bits 4 and 8 set 0x10 and 4
// respectively. At that same threshold, bit 8 marks a trackable target if either weapon with a HUD
// layout is charging.
// @retail 0x13b164
void new_hud_status_set_target_flags(long object_index, s_hud_player_status *status)
{
	s_hud_unit_view *object = ((s_hud_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
	s_unit_aim_target *pair = &object->pair;
	status->target_flags = 0;
	if (pair->object_index != NONE)
	{
		s_hud_unit_view *other = (s_hud_unit_view *)object_try_get(pair->object_index, NONE);
		if (other)
		{
			s_object_definition *definition = (s_object_definition *)g_tag_instances[other->definition_index & 0xffff].bytes;
			if (((1 << other->type) & k_object_unit_mask) && !game_is_team_hostile(object->team, other->team))
				status->target_flags |= 1;
			long model_index = definition->model_tag_index;
			if (model_index != NONE && pair->seat_index != NONE && pair->value >= 1.0f)
			{
				byte *model = g_tag_instances[model_index & 0xffff].bytes;
				if (pair->seat_index < *(long *)(model + 0x68))
				{
					byte *seat = *(byte **)(model + 0x6c) + pair->seat_index * 0x1c;
					if (seat[0x14] & 4)
						status->target_flags |= 0x10;
					if (seat[0x14] & 8)
						status->target_flags |= 4;
				}
			}
		}
		if (((status->primary_weapon_layout_index != NONE && status->primary_weapon.is_charged) || (status->secondary_weapon_layout_index != NONE && status->secondary_weapon.is_charged)) &&
			weapon_charged_shot_can_track((s_weapon_target_reference *)pair) && pair->value >= 1.0f)
			status->target_flags |= 8;
	}
}

// Each widget selects four inputs. Selectors 0 to 3 give zero, one, game time in seconds and HUD opacity.
// Selectors 16 to 22 and 24 describe the unit, 48 to 57 the weapon and 64 to 67 the score display.
// Other selectors and missing weapons give zero.
// @retail 0x13ad48
void new_hud_widget_get_inputs(long user_index, byte const *selectors, real *values, byte const *status_data, s_hud_weapon_record const *item)
{
	s_hud_player_status const *status = (s_hud_player_status const *)status_data;
	for (long i = 0; i < 4; i++)
	{
		real value = 0.0f;
		switch (selectors[i])
		{
		case 0: value = 0.0f; break;
		case 1: value = 1.0f; break;
		case 2: value = g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick; break;
		case 3: value = new_hud_get_opacity(user_index); break;
		case 16: value = status->shield_vitality; break;
		case 17: value = status->body_vitality; break;
		case 18: value = status->primary_aim_strength >= 1.0f ? 1.0f : 0.0f; break;
		case 19: value = status->selected_grenade_count == 0 ? 1.0f : 0.0f; break;
		case 20: value = status->grenade_count_0; break;
		case 21: value = status->grenade_count_1; break;
		case 22: value = status->shield_vitality < 0.2f ? g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick : 0.0f; break;
		case 24: value = 1.0f - status->camouflage_spent_fraction; break;
		case 32: value = 0.0f; break;
		case 33: value = 0.0f; break;
		case 48: value = item ? item->loaded_round_count : 0.0f; break;
		case 49: value = item ? item->heat : 0.0f; break;
		case 50: value = item ? 100.0f - item->battery_used_fraction * 100.0f : 0.0f; break;
		case 51: value = item ? item->reserve_round_count : 0.0f; break;
		case 52: value = item ? item->barrel_cycle_fraction : 0.0f; break;
		case 53: value = item && item->is_overheated ? 1.0f : 0.0f; break;
		case 54: value = item && item->magazine_capacity ? (real)item->loaded_round_count / item->magazine_capacity : 0.0f; break;
		case 55: value = (item ? item->is_overheated : false) ? g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick : 0.0f; break;
		case 56: value = item ? 1.0f - item->battery_used_fraction : 0.0f; break;
		case 57: value = item ? item->target_fraction : 0.0f; break;
		case 64: value = status->score_fraction; break;
		case 65: value = status->rival_score_fraction; break;
		case 66: value = ((s_new_hud_globals *)g_new_hud_state)->users[user_index].shown_lead; break;
		case 67: value = status->charge_fraction; break;
		}
		values[i] = value;
	}
}

/* Picks the weapon of a HUD status by type (1 primary, 2 secondary, 3 stowed, 4 the vehicle's, else none) and
   builds the four masks that the conditions of widgets test: unit, target, weapon and game. */
// @retail 0x13a050
void new_hud_build_condition_masks(byte const *status_data, long user_index, long type, s_hud_weapon_record const **item_out,
	word *first_out, word *second_out, word *third_out, word *fourth_out)
{
	s_hud_player_status const *status = (s_hud_player_status const *)status_data;
	s_hud_weapon_record const *item;
	switch (type)
	{
	case 1: item = &status->primary_weapon; break;
	case 2: item = &status->secondary_weapon; break;
	case 3: item = &status->stowed_weapon; break;
	case 4: item = &status->vehicle_weapon; break;
	default: item = NULL; break;
	}
	word first = 1;
#define SET_CONDITION(bits, mask, condition) if (condition) { bits |= mask; } else { bits &= ~mask; }
	SET_CONDITION(first, 2, status->selected_grenade_type == NONE);
	SET_CONDITION(first, 4, status->selected_grenade_type == 0);
	SET_CONDITION(first, 8, status->selected_grenade_type == 1);
	SET_CONDITION(first, 0x10, status->has_primary_weapon);
	SET_CONDITION(first, 0x20, status->has_secondary_weapon);
	SET_CONDITION(first, 0x40, status->magnification_step == NONE);
	SET_CONDITION(first, 0x80, status->magnification_step == 0);
	SET_CONDITION(first, 0x100, status->magnification_step == 1);
	/* The original tests the zoom step against 1 twice for the same bit. */
	SET_CONDITION(first, 0x100, status->magnification_step == 1);
	SET_CONDITION(first, 0x200, status->seat_disallows_weapons);
	SET_CONDITION(first, 0x400, status->zoom_without_weapon);
	SET_CONDITION(first, 0x800, status->has_motion_sensor);
	SET_CONDITION(first, 0x1000, status->has_shields);
	SET_CONDITION(first, 0x2000, new_hud_is_alternate_style(user_index));
	dword flags = status->target_flags;
	word second = 0;
	SET_CONDITION(second, 1, (char)flags & 1);
	SET_CONDITION(second, 2, flags & 8);
	SET_CONDITION(second, 4, flags & 0x10);
	SET_CONDITION(second, 8, flags & 4);
	SET_CONDITION(second, 0x10, flags & 2);
	word third = 0;
	SET_CONDITION(third, 1, type == 1);
	SET_CONDITION(third, 2, type == 2);
	SET_CONDITION(third, 4, type == 3);
	SET_CONDITION(third, 0x40, item ? item->is_overheated : false);
	third &= ~0x80;
	if (item)
	{
		if (item->magazine_capacity && !item->loaded_round_count && item->reserve_capacity && !item->reserve_round_count)
			third |= 0x80;
		if (item->battery_used_fraction >= 1.0f)
			third |= 0x80;
	}
	SET_CONDITION(third, 0x100, item ? item->can_lock_on : false);
	SET_CONDITION(third, 0x200, item ? item->is_locking_on : false);
	SET_CONDITION(third, 0x400, item ? item->has_target_lock : false);
	bool multiplayer = g_current_game->game_type == 2;
	word fourth = status->game_mode == 0 ? 1 : 0;
	SET_CONDITION(fourth, 2, status->game_mode == 1);
	SET_CONDITION(fourth, 4, multiplayer && !status->teams);
	SET_CONDITION(fourth, 8, multiplayer && status->teams);
	SET_CONDITION(fourth, 0x10, status->leading);
	SET_CONDITION(fourth, 0x20, !status->leading);
	SET_CONDITION(fourth, 0x40, status->timer);
	SET_CONDITION(fourth, 0x80, !status->timer);
	SET_CONDITION(fourth, 0x100, status->has_rival);
	SET_CONDITION(fourth, 0x200, !status->has_rival);
	SET_CONDITION(fourth, 0x400, status->show_charge);
	SET_CONDITION(fourth, 0x800, status->has_talker);
#undef SET_CONDITION
	*item_out = item;
	*first_out = first;
	*second_out = second;
	*third_out = third;
	*fourth_out = fourth;
}

// Resets the HUD for a new map: fully opaque, with no warning sounds and no shield level shown yet.
// @retail 0x139152
void new_hud_initialize_for_new_map(void)
{
	s_new_hud_globals *globals = (s_new_hud_globals *)g_new_hud_state;

	memset(globals, 0, sizeof(s_new_hud_globals));
	globals->current = 1.0f;
	globals->target = 1.0f;
	globals->rate = 0.0f;
	globals->player_index = NONE;
	globals->quantity = NONE;
	globals->is_visible = true;
	globals->unknown1d4 = true;
	globals->unknown1d3 = true;
	for (long i = 0; i < 4; i++)
	{
		memset(globals->users[i].warning_sound_indices, 0xff, sizeof(globals->users[i].warning_sound_indices));
		globals->users[i].shown_shield = -1.0f;
		globals->users[i].shield_fade_time = -1.0f;
		globals->users[i].shield_update_time = NONE;
	}
	memset(&globals->appearance, 0, sizeof(globals->appearance));
	new_hud_function_context_initialize();
	new_hud_clear_all_drawn_statuses();
}

/* The HUD's function context (src/user_interface_hud_functions.cpp) keeps four packed colors at +0x64 and
   their count, a byte, at +0x74. render_context_initialize clears the count and new_hud_set_player_colors
   writes both. */
struct s_interface_function_context;

// Packs the four colors of a player appearance for the HUD shaders and stores the appearance.
// @retail 0x1392f8
void new_hud_set_player_colors(s_player_appearance const *appearance)
{
	/* Written this way to match the original's code. */
	s_player_appearance const *const *appearance_reference = &appearance;
	color3f colors[4];

	player_get_appearance_colors(NONE, false, appearance, colors);
	for (long i = 0; i < 4; i++)
	{
		((dword *)((byte *)&g_new_hud_function_context + 0x64))[i] = pack_color3f(&colors[i]);
	}
	byte *color_count = &(*((byte *)&g_new_hud_function_context + 0x74));
	*color_count = 4;
	((s_new_hud_globals *)g_new_hud_state)->appearance = **appearance_reference;
}

struct s_new_hud_player
{
	byte unknown00[0x84];
	s_player_appearance appearance;
};

// Selecting NONE clears the player index but keeps the stored appearance and colors.
// @retail 0x1392c5
void new_hud_set_colored_player(long player_index)
{
	((s_new_hud_globals *)g_new_hud_state)->player_index = player_index;
	if (player_index != NONE)
	{
		s_new_hud_player *player = (s_new_hud_player *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
		new_hud_set_player_colors(&player->appearance);
	}
}

/* Reserves the HUD's part of the game state and clears the draw inputs and the statuses last drawn. */
// @retail 0x139130
void new_hud_allocate_state(void)
{
	g_new_hud_state = (s_new_hud_visibility_view *)game_state_reserve_block("new hud", NULL, 0x1e4);
	memset(&g_interface_draw_inputs, 0, sizeof(g_interface_draw_inputs));
	new_hud_clear_all_drawn_statuses();
}

struct s_name_buffer
{
	wchar_t name[256];
};

// Reads the local or rival score, variant name or clock from the status being loaded or drawn.
// A missing status or unknown string handle gives an empty string.
// @retail 0x13934d
void new_hud_get_score_text(long string_handle, s_name_buffer *buffer)
{
	byte *strings = (byte *)((s_new_hud_globals *)g_new_hud_state)->current_status;
	if (strings)
	{
		wchar_t const *name;
		switch (string_handle)
		{
		case 0xe42d:
			name = (wchar_t const *)(strings + 0x1bc);
			break;
		case 0xe42e:
			name = (wchar_t const *)(strings + 0x208);
			break;
		case 0xe42f:
			name = (wchar_t const *)(strings + 0x134);
			break;
		case 0xe430:
			name = (wchar_t const *)(strings + 0x176);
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

// Tells whether the HUD is drawn in the current view: it is switched on, campaign modifier 6 is not active,
// and the view is first-person, following or the observer's.
// @retail 0x13939b
bool new_hud_is_shown()
{
	long index = g_render_view_storage.view_context.local_user;
	if ((camera_get_view_type(index) != 3 || camera_is_observer(index)) &&
		camera_get_view_type(index) != 2 &&
		((s_new_hud_globals *)g_new_hud_state)->is_visible && !campaign_modifier_is_active(6))
		return true;
	return false;
}

// Gets which layout fits the viewport: 0 for full, 1 for half and 2 for quarter screen. The mode is the
// anchor of a widget: on a wide screen, anchor 3 (bottom right) uses the quarter layout in a half screen too.
// @retail 0x13a690
long new_hud_get_layout_size(long mode)
{
	long result = 0;
	short top = g_render_view_storage.camera.top;
	short bottom = g_render_view_storage.camera.bottom;

	if ((short)(g_render_view_storage.camera.right - g_render_view_storage.camera.left) < 640 || (short)(bottom - top) < 480)
	{
		if ((short)(g_render_view_storage.camera.right - g_render_view_storage.camera.left) < 640 && (short)(bottom - top) < 480)
			result = 2;
		else
		{
			result = 1;
			if (render_is_widescreen() && mode == 3)
				result = 2;
		}
	}

	return result;
}

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// With no fade timer both values are 1. During the 0.66-second fade, opacity (for_row_scale false) drops
// from 1 to 0 in the first half. The space in the row (for_row_scale true) closes in the second half.
// @retail 0x200891
real new_hud_icon_pulse_fraction(s_interface_pulse const *pulse, bool for_row_scale)
{
	(void)&for_row_scale; /* Written this way to match the original's code. */
	real fraction;
	if (!pulse->ticks)
		fraction = 1.0f;
	else
		fraction = (real)pulse->ticks * g_game_time_globals->seconds_per_tick * 1.5151515007019043f;
	if (for_row_scale)
		return PIN(fraction * 2.0, 0.0f, 1.0f);
	return PIN((fraction - 0.5f) * 2.0, 0.0f, 1.0f);
}

// When enabled, the icon's space shrinks in the second half of its fade. Otherwise it stays full.
// @retail 0x2008fc
real new_hud_icon_pulse_scale(s_interface_pulse const *pulse, bool enabled)
{
	(void)&enabled; /* Written this way to match the original's code. */
	real result;
	if (enabled)
		result = new_hud_icon_pulse_fraction(pulse, true);
	else
		result = 1.0f;
	return result;
}

PRIVATE __forceinline s_new_hud_user *pulse_user(long index)
{
	return &((s_new_hud_globals *)g_new_hud_state)->users[index];
}

// Counts down nine warning icons per player. The first flash can sync with another icon. Further flashes
// last 0.5 seconds each. After the last flash the icon fades over 0.66 seconds. Restarting it during
// the fade reverses the countdown at twice the speed.
// @retail 0x2003dc
void new_hud_warning_icons_update(long user_index)
{
	s_new_hud_user *user = pulse_user(user_index);
	for (long i = 0; i < 9; i++)
	{
		char *ticks = (char *)user + 0x2d + i * 4;
		if (ticks[-1] > 0)
		{
			if (--ticks[-1] == 0)
			{
				if (--ticks[1] > 0)
					ticks[-1] = (char)game_time_seconds_to_ticks(0.5f);
				else
					ticks[0] = (char)game_time_seconds_to_ticks(0.66f);
			}
			else if (ticks[0])
			{
				ticks[0] += 2;
				if ((real)ticks[0] * g_game_time_globals->seconds_per_tick > 0.66f)
					ticks[0] = 0;
			}
		}
		else if (ticks[0] > 0)
			ticks[0]--;
	}
}

// Fades the opacity of the whole HUD to a value over a number of seconds, or sets it at once for 0 seconds.
// @retail 0x13b306
void __stdcall new_hud_fade_start(real target, real seconds)
{
	if (seconds == 0.0f)
	{
		s_new_hud_globals *data = (s_new_hud_globals *)g_new_hud_state;
		data->current = target;
		data->target = target;
		data->rate = 0.0f;
	}
	else
	{
		long ticks = game_time_seconds_to_ticks(seconds);
		if (ticks <= 1)
			ticks = 1;
		s_new_hud_globals *data = (s_new_hud_globals *)g_new_hud_state;
		data->target = target;
		data->rate = (target - data->current) / ticks;
	}
}

/* Moves the opacity of the whole HUD one tick towards its target and stops it there. */
// @retail 0x13b285
void new_hud_fade_update()
{
	s_new_hud_globals *data = (s_new_hud_globals *)g_new_hud_state;
	if (data->target > data->current)
	{
		data->current += (real)fabs(data->rate);
		if (data->current > data->target)
		{
			data->current = data->target;
			data->rate = 0.0f;
		}
	}
	else if (data->current > data->target)
	{
		data->current -= (real)fabs(data->rate);
		if (data->target > data->current)
		{
			data->current = data->target;
			data->rate = 0.0f;
		}
	}
}

/* the conditions of a widget: at least one required bit must be set and no excluded one; then the limits that
   the weapon shown is compared with */
// Tells whether a widget shows: at least one required condition holds and no excluded one. For a weapon,
// bits 8, 0x10 and 0x20 of the third mask tell that its battery use, loaded rounds and reserve rounds are
// below the limits.
// @retail 0x13ac87
bool new_hud_widget_conditions_met(s_condition_masks const *masks, word first, word second, word fourth, s_hud_weapon_record const *subject, word third)
{
	if (subject)
	{
		if (masks->minimum_value > subject->battery_used_fraction)
		{
			third |= 8;
		}
		else
		{
			third &= ~8;
		}
		if (subject->loaded_round_count < masks->minimum_a)
		{
			third |= 0x10;
		}
		else
		{
			third &= ~0x10;
		}
		if (subject->reserve_round_count < masks->minimum_b)
		{
			third |= 0x20;
		}
		else
		{
			third &= ~0x20;
		}
	}

	if ((masks->required[0] & first) || (masks->required[1] & second) || (masks->required[2] & third) || (masks->required[3] & fourth))
	{
		if (!(masks->excluded[0] & first) && !(masks->excluded[1] & second) && !(masks->excluded[2] & third) && !(masks->excluded[3] & fourth))
		{
			return true;
		}
	}
	return false;
}

struct s_ammunition_definition
{
	byte unknown00[0x18];
	short low_magazine_threshold;
	short low_reserve_threshold;
	real minimum_charge;
};

/* The percentage of battery used is truncated to a whole number. */
static __forceinline long weapon_charge_to_percent(s_hud_weapon_record const *state)
{
    return real_truncate(state->battery_used_fraction * 100.0f);
}

// Gets the warning icon for the ammunition of a weapon: 4 battery empty, 3 battery low, 2 no reserve rounds,
// 7 reload, 1 few reserve rounds, or -1 without a definition.
// @retail 0x13b083
long new_hud_get_ammunition_warning(long definition_index, s_hud_weapon_record const *state)
{
	long result = NONE;
	if (definition_index != NONE)
	{
		s_ammunition_definition *definition = (s_ammunition_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		if (state->reserve_capacity == 0 && 100 - PIN(weapon_charge_to_percent(state), 0, 100) == 0)
		{
			result = 4;
		}
		else if (state->reserve_capacity == 0 && definition->minimum_charge >= (1.0f - state->battery_used_fraction) * 100.0f)
		{
			result = 3;
		}
		else if (state->reserve_round_count == 0)
		{
			result = 2;
		}
		else if (state->reserve_round_count > definition->low_reserve_threshold || state->is_magazine_busy)
		{
			result = 7;
		}
		else
			result = 1;
	}
	return result;
}

// Low loaded rounds or a low battery start three flashes. A warning repeats once every five seconds.
// While the primary trigger is pressed, low or empty reserves or a low or empty battery can request
// another flash and reset the timer. The reload icon has no such repeat.
// @retail 0x13aa27
void new_hud_update_ammunition_warning(long user_index, byte const *weapon_status_data, byte *warning_state_data, long layout_index, byte const *status_data)
{
	s_hud_weapon_record const *state = (s_hud_weapon_record const *)weapon_status_data;
	s_ammunition_warning_state *record = (s_ammunition_warning_state *)warning_state_data;
	/* Written this way to match the original's code. */
	byte const *const *status_reference = &status_data;

	if (state->object_index != record->weapon_index)
	{
		record->warning_kind = 0;
		record->weapon_index = state->object_index;
	}
	if (layout_index != NONE)
	{
		s_ammunition_definition *definition = (s_ammunition_definition *)g_tag_instances[layout_index & 0xffff].bytes;
		byte previous = record->warning_kind;
		byte current_kind = 0;
		if (state->magazine_capacity == 0)
		{
			if (definition->minimum_charge >= (1.0f - state->battery_used_fraction) * 100.0f)
				current_kind = 2;
		}
		else if (state->loaded_round_count <= definition->low_magazine_threshold)
		{
			current_kind = 1;
		}
		if (current_kind != previous && current_kind != 0)
		{
			long starting_icon = new_hud_get_ammunition_warning(layout_index, state);
			if (starting_icon != NONE)
				new_hud_flash_warning_icon(user_index, starting_icon, 3, NONE);
			record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
		}
		if (current_kind != 0)
		{
			if (--record->repeat_ticks == 0)
			{
				long repeated_icon = new_hud_get_ammunition_warning(layout_index, state);
				record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				if (repeated_icon != NONE)
					new_hud_flash_warning_icon(user_index, repeated_icon, 1, NONE);
			}
			if (state->magazine_capacity != 0 && state->is_trigger_pressed)
			{
				if (state->reserve_round_count == 0)
				{
					new_hud_flash_warning_icon(user_index, 2, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
				else if (state->reserve_round_count <= definition->low_reserve_threshold && !state->is_magazine_busy)
				{
					new_hud_flash_warning_icon(user_index, 1, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
			}
			if (state->reserve_capacity == 0 && state->is_trigger_pressed)
			{
				if (100 - PIN(weapon_charge_to_percent(state), 0, 100) == 0)
				{
					new_hud_flash_warning_icon(user_index, 4, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
				else if (definition->minimum_charge >= (1.0f - state->battery_used_fraction) * 100.0f)
				{
					new_hud_flash_warning_icon(user_index, 3, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
			}
		}
		record->warning_kind = current_kind;
	}
}

/* Copies a localized HUD message into a buffer of 256 UTF-16 code units. */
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

struct s_weapon_status_magazine
{
	bool active;
	bool idle;
	short loaded_round_count;
	short magazine_capacity;
	short reserve_round_count;
	short reserve_capacity;
};

struct s_weapon_status
{
	real heat;
	real battery_used_fraction;
	bool is_overheated;
	bool is_trigger_pressed;
	byte unknown0a[2];
	real fraction;
	bool charging;
	bool target_available;
	bool target_charging;
	bool target_ready;
	real target_fraction;
	point3f target_position;
	short magazine_count;
	s_weapon_status_magazine magazines[2];
};

// Copies the first magazine, trigger and lock state into the HUD and returns the layout tag through
// definition_out.
// @retail 0x13afa9
void new_hud_status_set_weapon(long object_index, long *definition_out, s_hud_weapon_record *record)
{
	s_hud_unit_view *object = ((s_hud_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
	s_weapon_status status;
	weapon_get_status(object_index, &status);
	record->is_overheated = status.is_overheated;
	record->loaded_round_count = status.magazines[0].loaded_round_count;
	record->magazine_capacity = status.magazines[0].magazine_capacity;
	record->reserve_round_count = status.magazines[0].reserve_round_count;
	record->reserve_capacity = status.magazines[0].reserve_capacity;
	record->is_magazine_busy = status.magazines[0].active;
	record->is_trigger_pressed = status.is_trigger_pressed;
	record->is_charged = status.charging;
	record->can_lock_on = status.target_available;
	record->is_locking_on = status.target_charging;
	record->heat = status.heat;
	record->battery_used_fraction = status.battery_used_fraction;
	record->barrel_cycle_fraction = status.fraction;
	record->object_index = object_index;
	record->has_target_lock = status.target_ready;
	record->valid = true;
	record->target_fraction = status.target_fraction;
	record->target_position = status.target_position;
	*definition_out = *(long *)((byte *)g_tag_instances[(((s_object_common_datum *)object)->definition_index) & 0xffff].data + 0x2b4);
}


struct s_new_hud_layout_view
{
    byte field_0[8];
    long bitmap_widget_count;
    byte *bitmap_widgets;
    long text_widget_count;
    byte *text_widgets;
    byte field_18[8];
    long overlay_widget_count;
    byte *overlay_widgets;
};

struct s_text_widget;

// Requests the bitmaps and characters of the widgets a layout shows; false if some are not loaded yet.
// @retail 0x13a3c6
bool new_hud_layout_is_loaded(long layout_index, long user_index, byte const *status_data, long weapon_type)
{
	s_hud_player_status const *status = (s_hud_player_status const *)status_data;
	/* Written this way to match the original's code. */
	bool success;
	bool *const &kept = &success;
	*kept = true;
	s_new_hud_layout_view const *layout = (s_new_hud_layout_view const *)g_tag_instances[layout_index & 0xffff].bytes;
    word unit_conditions = 0;
    word target_conditions = 0;
    word weapon_conditions = 0;
    word game_conditions = 0;
    s_hud_weapon_record const *item;
    new_hud_build_condition_masks(status_data, user_index, weapon_type, &item, &unit_conditions, &target_conditions, &weapon_conditions, &game_conditions);
    if (layout->overlay_widget_count > 0)
    {
        long widget_offset = 0;
        long remaining_count = layout->overlay_widget_count;
        do
        {
            byte const *widget = layout->overlay_widgets + widget_offset;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(widget + 8), unit_conditions, target_conditions,
                game_conditions, item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget + 4, input_values, status_data, item);
                if (!new_hud_overlay_is_ready(widget, user_index)) success = false;
            }
            widget_offset += 0x50;
        }
        while (--remaining_count);
    }
    if (layout->bitmap_widget_count > 0)
    {
        long widget_offset = 0;
        long remaining_count = layout->bitmap_widget_count;
        do
        {
            s_new_hud_bitmap_widget const *widget = (s_new_hud_bitmap_widget const *)(layout->bitmap_widgets + widget_offset);
            if (new_hud_widget_conditions_met(&widget->conditions, unit_conditions, target_conditions,
                game_conditions, item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget->selectors, input_values, status_data, item);
                if (!new_hud_bitmap_is_ready(user_index, status_data, widget)) success = false;
            }
            widget_offset += 0x64;
        }
        while (--remaining_count);
    }
    if (layout->text_widget_count > 0)
    {
        long widget_offset = 0;
        long remaining_count = layout->text_widget_count;
        do
        {
            s_text_widget const *widget = (s_text_widget const *)(layout->text_widgets + widget_offset);
            if (new_hud_widget_conditions_met(&widget->conditions, unit_conditions, target_conditions,
                game_conditions, item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget->selectors, input_values, status_data, item);
                if (!new_hud_text_is_ready(widget, user_index, status,
                    (color4f const *)input_values))
                    success = false;
            }
            widget_offset += 0x54;
        }
        while (--remaining_count);
    }
	return success;
}

// Draws overlays first, then bitmaps, then text. Each visible widget gets four inputs from the same
// status and weapon used to test its conditions.
// @retail 0x13a532
void new_hud_layout_draw(long layout_index, long user_index, byte const *status_data, long weapon_type)
{
	s_new_hud_layout_view const *layout = (s_new_hud_layout_view const *)g_tag_instances[layout_index & 0xffff].bytes;
    word unit_conditions = 0;
    word target_conditions = 0;
    word weapon_conditions = 0;
    word game_conditions = 0;
    s_hud_weapon_record const *item;
    new_hud_build_condition_masks(status_data, user_index, weapon_type, &item, &unit_conditions, &target_conditions, &weapon_conditions, &game_conditions);
    if (layout->overlay_widget_count > 0)
    {
        long widget_offset = 0;
        long remaining_count = layout->overlay_widget_count;
        do
        {
            byte const *widget = layout->overlay_widgets + widget_offset;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(widget + 8), unit_conditions, target_conditions,
                game_conditions, item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget + 4, input_values, status_data, item);
                new_hud_draw_overlay_widget((s_new_hud_overlay_widget const *)widget, user_index, (color4f const *)input_values);
            }
            widget_offset += 0x50;
        }
        while (--remaining_count);
    }
    if (layout->bitmap_widget_count > 0)
    {
        long widget_offset = 0;
        long remaining_count = layout->bitmap_widget_count;
        do
        {
            s_new_hud_bitmap_widget const *widget = (s_new_hud_bitmap_widget const *)(layout->bitmap_widgets + widget_offset);
            if (new_hud_widget_conditions_met(&widget->conditions, unit_conditions, target_conditions,
                game_conditions, item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget->selectors, input_values, status_data, item);
                new_hud_draw_bitmap_widget(user_index, status_data, (byte const *)widget, input_values);
            }
            widget_offset += 0x64;
        }
        while (--remaining_count);
    }
    if (layout->text_widget_count > 0)
    {
        long widget_offset = 0;
        long remaining_count = layout->text_widget_count;
        do
        {
            s_text_widget const *widget = (s_text_widget const *)(layout->text_widgets + widget_offset);
            if (new_hud_widget_conditions_met(&widget->conditions, unit_conditions, target_conditions,
                game_conditions, item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget->selectors, input_values, status_data, item);
                new_hud_draw_text_widget(user_index, status_data, (byte const *)widget, input_values);
            }
            widget_offset += 0x54;
        }
        while (--remaining_count);
    }
}

// Tells whether everything that the layouts of a HUD status show is loaded, and requests the rest. The
// original asks for the layout of the stowed weapon (+0x14) twice.
// @retail 0x1393f3
bool new_hud_status_is_loaded(long user_index, byte *status_data)
{
	s_hud_player_status *status = (s_hud_player_status *)status_data;
	bool is_loaded = true;
	((s_new_hud_globals *)g_new_hud_state)->current_status = status;
	if (status->stowed_weapon_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->stowed_weapon_layout_index, user_index, status_data, 3)) is_loaded = false;
	}
	if (status->vehicle_weapon_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->vehicle_weapon_layout_index, user_index, status_data, 4)) is_loaded = false;
	}
	if (status->primary_weapon_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->primary_weapon_layout_index, user_index, status_data, 1)) is_loaded = false;
	}
	if (status->secondary_weapon_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->secondary_weapon_layout_index, user_index, status_data, 2)) is_loaded = false;
	}
	if (status->stowed_weapon_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->stowed_weapon_layout_index, user_index, status_data, 3)) is_loaded = false;
	}
	if (status->score_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->score_layout_index, user_index, status_data, 0)) is_loaded = false;
	}
	if (status->unit_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->unit_layout_index, user_index, status_data, 0)) is_loaded = false;
	}
	if (status->seat_layout_index != NONE)
	{
		if (!new_hud_layout_is_loaded(status->seat_layout_index, user_index, status_data, 0)) is_loaded = false;
	}
	return is_loaded;
}

// Draws all layouts of a HUD status: the weapons, the score display, the unit and its seat. The original
// draws the layout of the stowed weapon (+0x14) twice.
// @retail 0x1394b9
void new_hud_status_draw(long user_index, byte *status_data)
{
	s_hud_player_status *status = (s_hud_player_status *)status_data;
	((s_new_hud_globals *)g_new_hud_state)->current_status = status;
	if (status->stowed_weapon_layout_index != NONE)
	{
		new_hud_layout_draw(status->stowed_weapon_layout_index, user_index, status_data, 3);
	}
	if (status->vehicle_weapon_layout_index != NONE)
	{
		new_hud_layout_draw(status->vehicle_weapon_layout_index, user_index, status_data, 4);
	}
	if (status->primary_weapon_layout_index != NONE)
	{
		new_hud_layout_draw(status->primary_weapon_layout_index, user_index, status_data, 1);
	}
	if (status->secondary_weapon_layout_index != NONE)
	{
		new_hud_layout_draw(status->secondary_weapon_layout_index, user_index, status_data, 2);
	}
	if (status->stowed_weapon_layout_index != NONE)
	{
		new_hud_layout_draw(status->stowed_weapon_layout_index, user_index, status_data, 3);
	}
	if (status->score_layout_index != NONE)
	{
		new_hud_layout_draw(status->score_layout_index, user_index, status_data, 0);
	}
	if (status->unit_layout_index != NONE)
	{
		new_hud_layout_draw(status->unit_layout_index, user_index, status_data, 0);
	}
	if (status->seat_layout_index != NONE)
	{
		new_hud_layout_draw(status->seat_layout_index, user_index, status_data, 0);
	}
}

void new_hud_warning_icons_update(long user_index);
void new_hud_update_ammunition_warning(long user_index, byte const *weapon_status_data, byte *warning_state_data, long layout_index, byte const *status_data);
void new_hud_fade_update(void);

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

// Updates warnings and sounds for one player. A drop holds the old shield level for half a second
// from the start of the drop. Further losses during that interval do not restart the timer.
// The score lead indicator takes half a second to move between 0 and 1.
// @retail 0x13a838
void __stdcall new_hud_update_local_player(long user_index)
{
    /* Written this way to match the original's code. */
    long const *user_index_reference = &user_index;
    s_new_hud_user *user_state = (s_new_hud_user *)((byte *)g_new_hud_state + user_index * sizeof(s_new_hud_user));
    byte local_status[sizeof(s_hud_player_status)];
    s_hud_player_status *status = (s_hud_player_status *)local_status;
    new_hud_warning_icons_update(user_index);
    hud_player_status_build((byte *)status, user_index);
    new_hud_update_warning_sounds(user_index, status);
    /* This is show_score. The byte is read without its field to match the original's code. */
    if (local_status[0x130])
    {
        real target_lead = status->leading ? 1.0f : 0.0f;
        real *shown_lead = &user_state->shown_lead;
        if (*shown_lead != target_lead)
        {
            real step = 2.0f / g_game_time_globals->ticks_per_second;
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
    long unit_index = local_player_find_unit(user_index);
    if (unit_index != NONE)
    {
        s_object_common_datum const *unit = OBJECT_DATUM_AT(unit_index);
        if (user_state->shown_shield > unit->shield_vitality)
        {
            if (user_state->shield_fade_time < 0.0f || user_state->shield_fade_time > 1.0f)
                user_state->shield_update_time = g_game_time_globals->game_time;
            long last_update_time = user_state->shield_update_time;
            if (0.5f > (g_game_time_globals->game_time - last_update_time) * g_game_time_globals->seconds_per_tick)
                user_state->shield_fade_time = 0.0f;
            else
            {
                user_state->shown_shield = unit->shield_vitality;
                user_state->shield_fade_time += (g_game_time_globals->game_time - last_update_time) * g_game_time_globals->seconds_per_tick;
                user_state->shield_update_time = g_game_time_globals->game_time;
            }
        }
        else
        {
            if (unit->shield_vitality > user_state->shown_shield)
            {
                user_state->shown_shield = unit->shield_vitality;
                user_state->shield_fade_time = -1.0f;
            }
            else
            {
                user_state->shown_shield = unit->shield_vitality;
                if (user_state->shield_fade_time > 0.0f)
                    user_state->shield_fade_time += (g_game_time_globals->game_time - user_state->shield_update_time) * g_game_time_globals->seconds_per_tick;
            }
            user_state->shield_update_time = g_game_time_globals->game_time;
        }
    }
    long layout_index = status->primary_weapon_layout_index;
    if (layout_index != NONE)
        new_hud_update_ammunition_warning(user_index, (byte const *)&status->primary_weapon, (byte *)&user_state->primary_warning, layout_index, (byte const *)status);
    layout_index = status->secondary_weapon_layout_index;
    if (layout_index != NONE)
        new_hud_update_ammunition_warning(user_index, (byte const *)&status->secondary_weapon, (byte *)&user_state->secondary_warning, layout_index, (byte const *)status);
}

// Updates the shared fade and each active HUD, then clears warning flags and stops loops for unused slots.
// @retail 0x1391ed
void new_hud_update(void)
{
    word active_mask = 0;
    new_hud_fade_update();
    for (long active_index = players_first_active_local_player(); active_index != NONE; active_index = players_next_active_local_player(active_index))
    {
        active_mask |= 1 << active_index;
        new_hud_update_local_player(active_index);
    }
    for (long user_index = 0; user_index < 4; user_index++)
    {
        if (!(active_mask & (1 << user_index)))
        {
            s_new_hud_user *user = &((s_new_hud_globals *)g_new_hud_state)->users[user_index];
            new_hud_apply_sound_flags(user_index, 0, &g_hud_tag_settings->sounds,
                user->warning_sound_indices, (word *)&user->active_sound_mask);
        }
    }
}
