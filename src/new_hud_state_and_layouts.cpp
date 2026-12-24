// @flags /O1 /Oi /arch:SSE /Gr
/* The HUD's state for each local player and the layouts it draws: opacity and fading, shield and ammunition
   warnings with their sounds, and the conditions and input values that decide what each widget shows. */

#include "view_context_storage.h"
#include "hud_messages.h"

#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include "player_team_colors.h"
#include <string.h>
#include <math.h>
#include <xmmintrin.h>

struct s_player_view
{
	byte unknown00[0x28];
	short user_index;
};

struct s_user_interface_state
{
	real shown_shield;
	byte unknown04[0x6c - 0x04];
};

struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;

/* the values the interface draws with, cleared each game; the last four are the HUD opacity of each user */
struct s_shader_player_values
{
	byte unknown00[0x70];
	real user_values[4];
};

s_shader_player_values g_interface_draw_inputs;

struct s_new_hud_drawn_status
{
	long indices[7];
	byte unknown1c[0x270 - 0x1c];
};

s_new_hud_drawn_status g_new_hud_drawn_statuses[4];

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
	s_player_view *player = (s_player_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
	long user_index = player->user_index;
	if (user_index != NONE)
	{
		s_user_interface_state *state = (s_user_interface_state *)(user_index * sizeof(s_user_interface_state) + (byte *)g_new_hud_state);
		state->shown_shield = state->shown_shield - amount;
	}
}

// Clears the HUD status last drawn for a local player, which is drawn again while a new one still loads.
// @retail 0x13ac42
void new_hud_clear_drawn_status(long index)
{
	memset(&g_new_hud_drawn_statuses[index], 0, sizeof(s_new_hud_drawn_status));
	g_new_hud_drawn_statuses[index].indices[0] = NONE;
	g_new_hud_drawn_statuses[index].indices[1] = NONE;
	g_new_hud_drawn_statuses[index].indices[2] = NONE;
	g_new_hud_drawn_statuses[index].indices[3] = NONE;
	g_new_hud_drawn_statuses[index].indices[4] = NONE;
	g_new_hud_drawn_statuses[index].indices[5] = NONE;
	g_new_hud_drawn_statuses[index].indices[6] = NONE;
}

// @retail 0x13ac30
void new_hud_clear_all_drawn_statuses(void)
{
	for (long index = 0; index < 4; index++)
	{
		new_hud_clear_drawn_status(index);
	}
}

void *game_state_reserve_block(char const *name, char const *type, long size);

/* the HUD's part of the game state (g_new_hud_state, 0x1e4 bytes); a shown shield of -1 means none yet */
struct s_new_hud_user
{
	real shown_shield;
	real shield_fade_time;
	long shield_update_time;
	byte unknown0c[0x50 - 0x0c];
	long warning_sound_indices[6];
	long active_sound_mask;
};

struct s_new_hud_globals
{
	s_new_hud_user users[4];
	byte unknown1b0[4];
	long player_index;
	byte unknown1b8[0x1c0 - 0x1b8];
	s_player_appearance appearance;
	short emblem_sequence;
	bool is_visible;
	bool unknown1d3;
	bool unknown1d4;
	byte unknown1d5[0x1d8 - 0x1d5];
	real current;
	real target;
	real rate;
};

struct s_hud_shield_status_view
{
	byte unknown00[0x1e];
	union
	{
		word flags;
		byte low_flags;
	};
	byte unknown20[8];
	real body_vitality;
	real shield_vitality;
	byte unknown30[0xad - 0x30];
	bool is_locking_on;
	bool has_target_lock;
};

struct s_interface_sound_block;
bool cutscene_is_playing(void);
long player_get_index(long local_player_index);
bool game_engine_player_has_shields(long player_index);
void new_hud_apply_sound_flags(long local_player_index, dword state, s_interface_sound_block const *block,
	long *sounds, word *playing);

// Shield and lock sounds require a living player with shields and a known shield level outside cutscenes.
// Bits 1, 2, 4 and 8 mean recharging, falling, above zero but below a quarter, and empty. Multiplayer
// ignores falls to full or higher. Bits 0x100 and 0x200 mean acquiring and holding a target lock.
// @retail 0x13a720
void new_hud_update_warning_sounds(long user_index, s_hud_shield_status_view const *status)
{
	s_new_hud_user *user = &((s_new_hud_globals *)g_new_hud_state)->users[user_index];
	dword flags = 0;
	if (!(status->low_flags & 4) && !(0.0f >= status->body_vitality) && !cutscene_is_playing())
	{
		dword status_flags = 0;
		if (user->shown_shield != -1.0f && game_engine_player_has_shields(player_get_index(user_index)))
		{
			if (status->flags & 0x200)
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
			if (status->is_locking_on)
				status_flags |= 0x100;
			else
				status_flags &= ~0x100;
			if (status->has_target_lock)
				status_flags |= 0x200;
			else
				status_flags &= ~0x200;
		}
		flags = status_flags;
		if (g_current_game_options->state == 2 && status->shield_vitality >= 1.0f)
			flags &= ~2;
	}
	new_hud_apply_sound_flags(user_index, flags, (s_interface_sound_block *)((byte *)g_hud_tag_settings + 0x418),
		user->warning_sound_indices, (word *)&user->active_sound_mask);
}

struct s_hud_target_status_view
{
	byte unknown00[0xc];
	long primary_weapon_layout_index;
	long secondary_weapon_layout_index;
	byte unknown14[0x4c - 0x14];
	dword flags;
	byte unknown50[0xab - 0x50];
	bool is_primary_weapon_charging;
	byte unknownac[0xe3 - 0xac];
	bool is_secondary_weapon_charging;
};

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
struct s_entry_pair;
s_object *object_try_get(long object_index, dword type_mask);
bool weapon_charged_shot_can_track(s_entry_pair *pair);
bool game_is_team_hostile(short team_a, short team_b);

// Bit 1 marks a nonhostile unit. At an aim value of at least 1, marker bits 4 and 8 set 0x10 and 4
// respectively. At that same threshold, bit 8 marks a trackable target if either weapon with a HUD
// layout is charging.
// @retail 0x13b164
void new_hud_status_set_target_flags(long object_index, s_hud_target_status_view *status)
{
	s_hud_unit_view *object = ((s_hud_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
	s_unit_aim_target *pair = &object->pair;
	status->flags = 0;
	if (pair->object_index != NONE)
	{
		s_hud_unit_view *other = (s_hud_unit_view *)object_try_get(pair->object_index, NONE);
		if (other)
		{
			byte *definition = g_tag_instances[other->definition_index & 0xffff].bytes;
			if (((1 << other->type) & 3) && !game_is_team_hostile(object->team, other->team))
				status->flags |= 1;
			long model_index = *(long *)(definition + 0x38);
			if (model_index != NONE && pair->seat_index != NONE && pair->value >= 1.0f)
			{
				byte *model = g_tag_instances[model_index & 0xffff].bytes;
				if (pair->seat_index < *(long *)(model + 0x68))
				{
					byte *seat = *(byte **)(model + 0x6c) + pair->seat_index * 0x1c;
					if (seat[0x14] & 4)
						status->flags |= 0x10;
					if (seat[0x14] & 8)
						status->flags |= 4;
				}
			}
		}
		if (((status->primary_weapon_layout_index != NONE && status->is_primary_weapon_charging) || (status->secondary_weapon_layout_index != NONE && status->is_secondary_weapon_charging)) &&
			weapon_charged_shot_can_track((s_entry_pair *)pair) && pair->value >= 1.0f)
			status->flags |= 8;
	}
}

struct s_hud_weapon_item_view
{
	byte unknown00[6];
	short loaded_round_count;
	short reserve_round_count;
	short magazine_capacity;
	short reserve_capacity;
	byte unknown0e[2];
	real battery_used_fraction;
	real heat;
	real barrel_cycle_fraction;
	byte unknown1c[4];
	bool is_overheated;
	byte unknown21[3];
	bool can_lock_on;
	bool is_locking_on;
	bool has_target_lock;
	byte unknown27;
	real target_fraction;
};

// Each widget selects four inputs. Selectors 0 to 3 give zero, one, game time in seconds and HUD opacity.
// Selectors 16 to 22 and 24 describe the unit, 48 to 57 the weapon and 64 to 67 the score display.
// Other selectors and missing weapons give zero.
// @retail 0x13ad48
void new_hud_widget_get_inputs(long user_index, byte const *selectors, real *values, byte const *status, s_hud_weapon_item_view const *item)
{
	for (long i = 0; i < 4; i++)
	{
		real value = 0.0f;
		switch (selectors[i])
		{
		case 0: value = 0.0f; break;
		case 1: value = 1.0f; break;
		case 2: value = g_game_time_globals->game_time * g_game_time_globals->rate; break;
		case 3: value = new_hud_get_opacity(user_index); break;
		case 16: value = *(real const *)(status + 0x2c); break;
		case 17: value = *(real const *)(status + 0x28); break;
		case 18: value = *(real const *)(status + 0x20) >= 1.0f ? 1.0f : 0.0f; break;
		case 19: value = *(short const *)(status + 0x34) == 0 ? 1.0f : 0.0f; break;
		case 20: value = *(short const *)(status + 0x38); break;
		case 21: value = *(short const *)(status + 0x3a); break;
		case 22: value = *(real const *)(status + 0x2c) < 0.2f ? g_game_time_globals->game_time * g_game_time_globals->rate : 0.0f; break;
		case 24: value = 1.0f - *(real const *)(status + 0x44); break;
		case 32: value = 0.0f; break;
		case 33: value = 0.0f; break;
		case 48: value = item ? item->loaded_round_count : 0.0f; break;
		case 49: value = item ? item->heat : 0.0f; break;
		case 50: value = item ? 100.0f - item->battery_used_fraction * 100.0f : 0.0f; break;
		case 51: value = item ? item->reserve_round_count : 0.0f; break;
		case 52: value = item ? item->barrel_cycle_fraction : 0.0f; break;
		case 53: value = item && item->is_overheated ? 1.0f : 0.0f; break;
		case 54: value = item && item->magazine_capacity ? (real)item->loaded_round_count / item->magazine_capacity : 0.0f; break;
		case 55: value = (item ? item->is_overheated : false) ? g_game_time_globals->game_time * g_game_time_globals->rate : 0.0f; break;
		case 56: value = item ? 1.0f - item->battery_used_fraction : 0.0f; break;
		case 57: value = item ? item->target_fraction : 0.0f; break;
		case 64: value = *(real const *)(status + 0x1cc); break;
		case 65: value = *(real const *)(status + 0x218); break;
		case 66: value = *(real *)((byte *)&((s_new_hud_globals *)g_new_hud_state)->users[user_index] + 0x28); break;
		case 67: value = *(real const *)(status + 0x220); break;
		}
		values[i] = value;
	}
}

bool new_hud_is_alternate_style(long player_index);

/* Picks the weapon of a HUD status by type (1 primary, 2 secondary, 3 stowed, 4 the vehicle's, else none) and
   builds the four masks that the conditions of widgets test: unit, target, weapon and game. */
// @retail 0x13a050
void new_hud_build_condition_masks(byte const *status, long user_index, long type, s_hud_weapon_item_view const **item_out,
	word *first_out, word *second_out, word *third_out, word *fourth_out)
{
	s_hud_weapon_item_view const *item;
	switch (type)
	{
	case 1: item = (s_hud_weapon_item_view const *)(status + 0x88); break;
	case 2: item = (s_hud_weapon_item_view const *)(status + 0xc0); break;
	case 3: item = (s_hud_weapon_item_view const *)(status + 0xf8); break;
	case 4: item = (s_hud_weapon_item_view const *)(status + 0x50); break;
	default: item = NULL; break;
	}
	word first = 1;
#define SET_CONDITION(bits, mask, condition) if (condition) { bits |= mask; } else { bits &= ~mask; }
	SET_CONDITION(first, 2, *(short const *)(status + 0x36) == NONE);
	SET_CONDITION(first, 4, *(short const *)(status + 0x36) == 0);
	SET_CONDITION(first, 8, *(short const *)(status + 0x36) == 1);
	SET_CONDITION(first, 0x10, status[0x30]);
	SET_CONDITION(first, 0x20, status[0x31]);
	SET_CONDITION(first, 0x40, *(short const *)(status + 0x3c) == NONE);
	SET_CONDITION(first, 0x80, *(short const *)(status + 0x3c) == 0);
	SET_CONDITION(first, 0x100, *(short const *)(status + 0x3c) == 1);
	/* The original tests the zoom step against 1 twice for the same bit. */
	SET_CONDITION(first, 0x100, *(short const *)(status + 0x3c) == 1);
	SET_CONDITION(first, 0x200, status[0x32]);
	SET_CONDITION(first, 0x400, status[0x3e]);
	SET_CONDITION(first, 0x800, status[0x3f]);
	SET_CONDITION(first, 0x1000, status[0x40]);
	SET_CONDITION(first, 0x2000, new_hud_is_alternate_style(user_index));
	dword flags = *(dword const *)(status + 0x4c);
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
	bool multiplayer = g_current_game_options->state == 2;
	word fourth = status[0x131] == 0 ? 1 : 0;
	SET_CONDITION(fourth, 2, status[0x131] == 1);
	SET_CONDITION(fourth, 4, multiplayer && !status[0x132]);
	SET_CONDITION(fourth, 8, multiplayer && status[0x132]);
	SET_CONDITION(fourth, 0x10, status[0x133]);
	SET_CONDITION(fourth, 0x20, !status[0x133]);
	SET_CONDITION(fourth, 0x40, status[0x174]);
	SET_CONDITION(fourth, 0x80, !status[0x174]);
	SET_CONDITION(fourth, 0x100, status[0x1d0]);
	SET_CONDITION(fourth, 0x200, !status[0x1d0]);
	SET_CONDITION(fourth, 0x400, status[0x21c]);
	SET_CONDITION(fourth, 0x800, status[0x224]);
#undef SET_CONDITION
	*item_out = item;
	*first_out = first;
	*second_out = second;
	*third_out = third;
	*fourth_out = fourth;
}

void new_hud_function_context_initialize(void);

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
	globals->emblem_sequence = NONE;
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

dword __cdecl pack_color3f(const color3f *color);

/* The HUD's function context (src/user_interface_hud_functions.cpp) keeps four packed colors at +0x64 and
   their count, a byte, at +0x74. render_context_initialize clears the count and new_hud_set_player_colors
   writes both. */
struct s_interface_function_context;
extern s_interface_function_context g_new_hud_function_context;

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

void name_buffer_set(s_name_buffer *buffer, const wchar_t *name);

struct s_new_hud_globals_view
{
	byte unknown000[0x1bc];
	byte *strings;
	byte unknown1c0[0x1d2 - 0x1c0];
	bool is_visible;
};

// Reads the local or rival score, variant name or clock from the status being loaded or drawn.
// A missing status or unknown string handle gives an empty string.
// @retail 0x13934d
void new_hud_get_score_text(long string_handle, s_name_buffer *buffer)
{
	byte *strings = ((s_new_hud_globals_view *)g_new_hud_state)->strings;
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

long camera_get_view_type(long index);
bool camera_is_observer(long index);

// Tells whether the HUD is drawn in the current view: it is switched on, campaign modifier 6 is not active,
// and the view is first-person, following or the observer's.
// @retail 0x13939b
bool new_hud_is_shown()
{
	long index = g_render_view_storage.view_context.local_user;
	if ((camera_get_view_type(index) != 3 || camera_is_observer(index)) &&
		camera_get_view_type(index) != 2 &&
		((s_new_hud_globals_view *)g_new_hud_state)->is_visible && !function_2ac270_get(6))
		return true;
	return false;
}

byte render_is_widescreen();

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

/* the opacity of the whole HUD, and its change for each tick */
struct s_new_hud_fade_view
{
	byte unknown000[0x1d8];
	real current;
	real target;
	real rate;
};

long game_time_seconds_to_ticks(real seconds);

/* a warning icon: ticks left of the current flash, ticks left of its fade out, and flashes left */
struct s_interface_pulse
{
	char delay;
	char ticks;
	char repeats;
	byte unknown03;
};

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// With no fade timer both values are 1. During the 0.66-second fade, opacity (rising false) drops
// from 1 to 0 in the first half. The space in the row (rising true) closes in the second half.
// @retail 0x200891
real new_hud_icon_pulse_fraction(s_interface_pulse const *pulse, bool rising)
{
	(void)&rising; /* Written this way to match the original's code. */
	real fraction;
	if (!pulse->ticks)
		fraction = 1.0f;
	else
		fraction = (real)pulse->ticks * g_game_time_globals->rate * 1.5151515007019043f;
	if (rising)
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
				if ((real)ticks[0] * g_game_time_globals->rate > 0.66f)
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
		s_new_hud_fade_view *data = (s_new_hud_fade_view *)g_new_hud_state;
		data->current = target;
		data->target = target;
		data->rate = 0.0f;
	}
	else
	{
		long ticks = game_time_seconds_to_ticks(seconds);
		if (ticks <= 1)
			ticks = 1;
		s_new_hud_fade_view *data = (s_new_hud_fade_view *)g_new_hud_state;
		data->target = target;
		data->rate = (target - data->current) / ticks;
	}
}

/* Moves the opacity of the whole HUD one tick towards its target and stops it there. */
// @retail 0x13b285
void new_hud_fade_update()
{
	s_new_hud_fade_view *data = (s_new_hud_fade_view *)g_new_hud_state;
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
struct s_condition_masks
{
	word required[4];
	word excluded[4];
	byte minimum_value;
	byte minimum_a;
	byte minimum_b;
};

struct s_condition_subject
{
	byte unknown00[6];
	short a;
	short b;
	byte unknown0a[6];
	real value;
};

// Tells whether a widget shows: at least one required condition holds and no excluded one. For a weapon,
// bits 8, 0x10 and 0x20 of the third mask tell that its battery use, loaded rounds and reserve rounds are
// below the limits.
// @retail 0x13ac87
bool new_hud_widget_conditions_met(s_condition_masks const *masks, word first, word second, word fourth, s_condition_subject const *subject, word third)
{
	if (subject)
	{
		if (masks->minimum_value > subject->value)
		{
			third |= 8;
		}
		else
		{
			third &= ~8;
		}
		if (subject->a < masks->minimum_a)
		{
			third |= 0x10;
		}
		else
		{
			third &= ~0x10;
		}
		if (subject->b < masks->minimum_b)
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

struct s_ammunition_state
{
	long weapon_index;
	byte unknown04[2];
	short loaded_round_count;
	short rounds;
	short magazine_capacity;
	short magazine;
	byte unknown0e[2];
	real charge;
	byte unknown14[0xd];
	bool is_reloading;
	bool is_primary_trigger_pressed;
};

struct s_ammunition_definition
{
	byte unknown00[0x18];
	short low_magazine_threshold;
	short maximum_rounds;
	real minimum_charge;
};

/* The percentage of battery used is truncated to a whole number. */
static __forceinline long weapon_charge_to_percent(s_ammunition_state const *state)
{
    return real_truncate(state->charge * 100.0f);
}

// Gets the warning icon for the ammunition of a weapon: 4 battery empty, 3 battery low, 2 no reserve rounds,
// 7 reload, 1 few reserve rounds, or -1 without a definition.
// @retail 0x13b083
long new_hud_get_ammunition_warning(long definition_index, s_ammunition_state const *state)
{
	long result = NONE;
	if (definition_index != NONE)
	{
		s_ammunition_definition *definition = (s_ammunition_definition *)g_tag_instances[definition_index & 0xffff].bytes;
		if (state->magazine == 0 && 100 - PIN(weapon_charge_to_percent(state), 0, 100) == 0)
		{
			result = 4;
		}
		else if (state->magazine == 0 && definition->minimum_charge >= (1.0f - state->charge) * 100.0f)
		{
			result = 3;
		}
		else if (state->rounds == 0)
		{
			result = 2;
		}
		else if (state->rounds > definition->maximum_rounds || state->is_reloading)
		{
			result = 7;
		}
		else
			result = 1;
	}
	return result;
}

/* the ammunition warning of a held weapon; the kind is 0 for none, 1 for few rounds, 2 for a low battery */
struct s_ammunition_warning_state
{
	long weapon_index;
	byte warning_kind;
	byte repeat_ticks;
};

void new_hud_flash_warning_icon(long user_index, long icon_index, long flash_count, long cancelled_icon);

// Low loaded rounds or a low battery start three flashes. A warning repeats once every five seconds.
// While the primary trigger is pressed, low or empty reserves or a low or empty battery can request
// another flash and reset the timer. The reload icon has no such repeat.
// @retail 0x13aa27
void new_hud_update_ammunition_warning(long user_index, byte const *weapon_status, byte *warning_state, long layout_index, byte const *status)
{
	/* Written this way to match the original's code. */
	byte const *const *status_reference = &status;
	s_ammunition_state const *state = (s_ammunition_state const *)weapon_status;
	s_ammunition_warning_state *record = (s_ammunition_warning_state *)warning_state;

	if (state->weapon_index != record->weapon_index)
	{
		record->warning_kind = 0;
		record->weapon_index = state->weapon_index;
	}
	if (layout_index != NONE)
	{
		s_ammunition_definition *definition = (s_ammunition_definition *)g_tag_instances[layout_index & 0xffff].bytes;
		byte previous = record->warning_kind;
		byte current_kind = 0;
		if (state->magazine_capacity == 0)
		{
			if (definition->minimum_charge >= (1.0f - state->charge) * 100.0f)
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
			if (state->magazine_capacity != 0 && state->is_primary_trigger_pressed)
			{
				if (state->rounds == 0)
				{
					new_hud_flash_warning_icon(user_index, 2, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
				else if (state->rounds <= definition->maximum_rounds && !state->is_reloading)
				{
					new_hud_flash_warning_icon(user_index, 1, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
			}
			if (state->magazine == 0 && state->is_primary_trigger_pressed)
			{
				if (100 - PIN(weapon_charge_to_percent(state), 0, 100) == 0)
				{
					new_hud_flash_warning_icon(user_index, 4, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
				else if (definition->minimum_charge >= (1.0f - state->charge) * 100.0f)
				{
					new_hud_flash_warning_icon(user_index, 3, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
			}
		}
		record->warning_kind = current_kind;
	}
}

void localized_text_copy(long tag_index, long string_handle, word *buffer);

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
	short loaded;
	short loaded_maximum;
	short unloaded;
	short total_maximum;
};

struct s_weapon_status
{
	real value;
	real heat;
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


void weapon_get_status(long weapon_index, s_weapon_status *status);

struct s_hud_weapon_record
{
	long object_index;
	bool valid;
	byte unknown05;
	short loaded;
	short unloaded;
	short loaded_maximum;
	short total_maximum;
	byte unknown0e[2];
	real heat;
	real value;
	real fraction;
	byte unknown1c[4];
	bool is_overheated;
	bool is_magazine_busy;
	bool is_trigger_pressed;
	bool is_charged;
	bool can_lock_on;
	bool is_locking_on;
	bool has_target_lock;
	byte unknown27;
	real target_fraction;
	point3f target_position;
};

// Copies the first magazine, trigger and lock state into the HUD and returns the layout tag through
// definition_out. In this record, heat holds the fraction of battery used and value holds weapon heat.
// @retail 0x13afa9
void new_hud_status_set_weapon(long object_index, long *definition_out, s_hud_weapon_record *record)
{
	s_hud_unit_view *object = ((s_hud_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
	s_weapon_status status;
	weapon_get_status(object_index, &status);
	record->is_overheated = status.is_overheated;
	record->loaded = status.magazines[0].loaded;
	record->loaded_maximum = status.magazines[0].loaded_maximum;
	record->unloaded = status.magazines[0].unloaded;
	record->total_maximum = status.magazines[0].total_maximum;
	record->is_magazine_busy = status.magazines[0].active;
	record->is_trigger_pressed = status.is_trigger_pressed;
	record->is_charged = status.charging;
	record->can_lock_on = status.target_available;
	record->is_locking_on = status.target_charging;
	record->value = status.value;
	record->heat = status.heat;
	record->fraction = status.fraction;
	record->object_index = object_index;
	record->has_target_lock = status.target_ready;
	record->valid = true;
	record->target_fraction = status.target_fraction;
	record->target_position = status.target_position;
	*definition_out = *(long *)((byte *)g_tag_instances[(*(long *)object) & 0xffff].data + 0x2b4);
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
struct s_text_widget_state;
bool new_hud_text_is_ready(s_text_widget const *widget, long unused,
    s_text_widget_state const *state, color4f const *color);
bool new_hud_overlay_is_ready(byte const *widget, long user_index);
struct s_new_hud_bitmap_widget;
bool new_hud_bitmap_is_ready(long user_index, byte const *unused, s_new_hud_bitmap_widget const *widget);
struct s_new_hud_overlay_widget;
void new_hud_draw_overlay_widget(s_new_hud_overlay_widget const *widget, long user_index, color4f const *color);
void new_hud_draw_bitmap_widget(long user_index, byte const *status, byte const *widget, real const *input_values);
void __stdcall new_hud_draw_text_widget(long user_index, byte const *status, byte const *widget, real const *input_values);

// Requests the bitmaps and characters of the widgets a layout shows; false if some are not loaded yet.
// @retail 0x13a3c6
bool new_hud_layout_is_loaded(long layout_index, long user_index, byte const *status, long weapon_type)
{
	/* Written this way to match the original's code. */
	bool success;
	bool *const &kept = &success;
	*kept = true;
	s_new_hud_layout_view const *layout = (s_new_hud_layout_view const *)g_tag_instances[layout_index & 0xffff].bytes;
    word unit_conditions = 0;
    word target_conditions = 0;
    word weapon_conditions = 0;
    word game_conditions = 0;
    s_hud_weapon_item_view const *item;
    new_hud_build_condition_masks(status, user_index, weapon_type, &item, &unit_conditions, &target_conditions, &weapon_conditions, &game_conditions);
    if (layout->overlay_widget_count > 0)
    {
        long widget_offset = 0;
        long remaining_count = layout->overlay_widget_count;
        do
        {
            byte const *widget = layout->overlay_widgets + widget_offset;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(widget + 8), unit_conditions, target_conditions,
                game_conditions, (s_condition_subject const *)item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget + 4, input_values, status, item);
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
            byte const *widget = layout->bitmap_widgets + widget_offset;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(widget + 8), unit_conditions, target_conditions,
                game_conditions, (s_condition_subject const *)item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget + 4, input_values, status, item);
                if (!new_hud_bitmap_is_ready(user_index, status, (s_new_hud_bitmap_widget const *)widget)) success = false;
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
            byte const *widget = layout->text_widgets + widget_offset;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(widget + 8), unit_conditions, target_conditions,
                game_conditions, (s_condition_subject const *)item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget + 4, input_values, status, item);
                if (!new_hud_text_is_ready((s_text_widget const *)widget, user_index, (s_text_widget_state const *)status,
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
void new_hud_layout_draw(long layout_index, long user_index, byte const *status, long weapon_type)
{
	s_new_hud_layout_view const *layout = (s_new_hud_layout_view const *)g_tag_instances[layout_index & 0xffff].bytes;
    word unit_conditions = 0;
    word target_conditions = 0;
    word weapon_conditions = 0;
    word game_conditions = 0;
    s_hud_weapon_item_view const *item;
    new_hud_build_condition_masks(status, user_index, weapon_type, &item, &unit_conditions, &target_conditions, &weapon_conditions, &game_conditions);
    if (layout->overlay_widget_count > 0)
    {
        long widget_offset = 0;
        long remaining_count = layout->overlay_widget_count;
        do
        {
            byte const *widget = layout->overlay_widgets + widget_offset;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(widget + 8), unit_conditions, target_conditions,
                game_conditions, (s_condition_subject const *)item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget + 4, input_values, status, item);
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
            byte const *widget = layout->bitmap_widgets + widget_offset;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(widget + 8), unit_conditions, target_conditions,
                game_conditions, (s_condition_subject const *)item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget + 4, input_values, status, item);
                new_hud_draw_bitmap_widget(user_index, status, widget, input_values);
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
            byte const *widget = layout->text_widgets + widget_offset;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(widget + 8), unit_conditions, target_conditions,
                game_conditions, (s_condition_subject const *)item, weapon_conditions))
            {
                real input_values[4];
                new_hud_widget_get_inputs(user_index, widget + 4, input_values, status, item);
                new_hud_draw_text_widget(user_index, status, widget, input_values);
            }
            widget_offset += 0x54;
        }
        while (--remaining_count);
    }
}

// Tells whether everything that the layouts of a HUD status show is loaded, and requests the rest. The
// original asks for the layout of the stowed weapon (+0x14) twice.
// @retail 0x1393f3
bool new_hud_status_is_loaded(long user_index, byte *status)
{
	bool is_loaded = true;
	((s_new_hud_globals_view *)g_new_hud_state)->strings = status;
	if (*(long const *)(status + 0x14) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(status + 0x14), user_index, status, 3)) is_loaded = false;
	}
	if (*(long const *)(status + 0x8) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(status + 0x8), user_index, status, 4)) is_loaded = false;
	}
	if (*(long const *)(status + 0xc) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(status + 0xc), user_index, status, 1)) is_loaded = false;
	}
	if (*(long const *)(status + 0x10) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(status + 0x10), user_index, status, 2)) is_loaded = false;
	}
	if (*(long const *)(status + 0x14) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(status + 0x14), user_index, status, 3)) is_loaded = false;
	}
	if (*(long const *)(status + 0x18) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(status + 0x18), user_index, status, 0)) is_loaded = false;
	}
	if (*(long const *)(status + 0x0) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(status + 0x0), user_index, status, 0)) is_loaded = false;
	}
	if (*(long const *)(status + 0x4) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(status + 0x4), user_index, status, 0)) is_loaded = false;
	}
	return is_loaded;
}

// Draws all layouts of a HUD status: the weapons, the score display, the unit and its seat. The original
// draws the layout of the stowed weapon (+0x14) twice.
// @retail 0x1394b9
void new_hud_status_draw(long user_index, byte *status)
{
	((s_new_hud_globals_view *)g_new_hud_state)->strings = status;
	if (*(long const *)(status + 0x14) != NONE)
	{
		new_hud_layout_draw(*(long const *)(status + 0x14), user_index, status, 3);
	}
	if (*(long const *)(status + 0x8) != NONE)
	{
		new_hud_layout_draw(*(long const *)(status + 0x8), user_index, status, 4);
	}
	if (*(long const *)(status + 0xc) != NONE)
	{
		new_hud_layout_draw(*(long const *)(status + 0xc), user_index, status, 1);
	}
	if (*(long const *)(status + 0x10) != NONE)
	{
		new_hud_layout_draw(*(long const *)(status + 0x10), user_index, status, 2);
	}
	if (*(long const *)(status + 0x14) != NONE)
	{
		new_hud_layout_draw(*(long const *)(status + 0x14), user_index, status, 3);
	}
	if (*(long const *)(status + 0x18) != NONE)
	{
		new_hud_layout_draw(*(long const *)(status + 0x18), user_index, status, 0);
	}
	if (*(long const *)(status + 0x0) != NONE)
	{
		new_hud_layout_draw(*(long const *)(status + 0x0), user_index, status, 0);
	}
	if (*(long const *)(status + 0x4) != NONE)
	{
		new_hud_layout_draw(*(long const *)(status + 0x4), user_index, status, 0);
	}
}

void hud_player_status_build(byte *status, long user_index);
void new_hud_warning_icons_update(long user_index);
void new_hud_update_ammunition_warning(long user_index, byte const *weapon_status, byte *warning_state, long layout_index, byte const *status);
bool local_player_is_active(long local_player_index);
void new_hud_fade_update(void);
long players_first_active_local_player(void);
long players_next_active_local_player(long local_player_index);

__forceinline long local_player_find_unit(long local_player_index)
{
    long unit_index;
    if (local_player_is_active(local_player_index))
    {
        long player_index = player_get_index(local_player_index);
        unit_index = *(long *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x2c);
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
    byte *user_state = (byte *)g_new_hud_state + user_index * 0x6c;
    byte status[0x270];
    new_hud_warning_icons_update(user_index);
    hud_player_status_build(status, user_index);
    new_hud_update_warning_sounds(user_index, (s_hud_shield_status_view const *)status);
    if (status[0x130])
    {
        real target_lead = status[0x133] ? 1.0f : 0.0f;
        real *shown_lead = (real *)(user_state + 0x28);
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
        byte const *unit = *(byte **)(g_object_headers->data + (unit_index & 0xffff) * 12 + 8);
        if (*(real *)user_state > *(real *)(unit + 0xf0))
        {
            if (*(real *)(user_state + 4) < 0.0f || *(real *)(user_state + 4) > 1.0f)
                *(long *)(user_state + 8) = g_game_time_globals->game_time;
            long last_update_time = *(long *)(user_state + 8);
            if (0.5f > (g_game_time_globals->game_time - last_update_time) * g_game_time_globals->rate)
                *(real *)(user_state + 4) = 0.0f;
            else
            {
                *(real *)user_state = *(real *)(unit + 0xf0);
                *(real *)(user_state + 4) += (g_game_time_globals->game_time - last_update_time) * g_game_time_globals->rate;
                *(long *)(user_state + 8) = g_game_time_globals->game_time;
            }
        }
        else
        {
            if (*(real *)(unit + 0xf0) > *(real *)user_state)
            {
                *(real *)user_state = *(real *)(unit + 0xf0);
                *(real *)(user_state + 4) = -1.0f;
            }
            else
            {
                *(real *)user_state = *(real *)(unit + 0xf0);
                if (*(real *)(user_state + 4) > 0.0f)
                    *(real *)(user_state + 4) += (g_game_time_globals->game_time - *(long *)(user_state + 8)) * g_game_time_globals->rate;
            }
            *(long *)(user_state + 8) = g_game_time_globals->game_time;
        }
    }
    long layout_index = *(long *)(status + 0xc);
    if (layout_index != NONE)
        new_hud_update_ammunition_warning(user_index, status + 0x88, user_state + 0x18, layout_index, status);
    layout_index = *(long *)(status + 0x10);
    if (layout_index != NONE)
        new_hud_update_ammunition_warning(user_index, status + 0xc0, user_state + 0x20, layout_index, status);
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
            new_hud_apply_sound_flags(user_index, 0, (s_interface_sound_block *)((byte *)g_hud_tag_settings + 0x418),
                user->warning_sound_indices, (word *)&user->active_sound_mask);
        }
    }
}
