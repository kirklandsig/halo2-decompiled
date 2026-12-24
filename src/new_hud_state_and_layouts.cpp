// @flags /O1 /Oi /arch:SSE /Gr
#include "view_context_storage.h"
#include "hud_messages.h"
/* NEW_HUD_STATE_AND_LAYOUTS.CPP: per-player interface state (built for size) */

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

/* the interface state cleared each game: draw state, then a value per user */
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

// Stores the opacity of the HUD of a local player.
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

// Lowers the shield level that the HUD of a player shows by an amount.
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

// Clears the HUD status last drawn for a local player.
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

// Clears the HUD status last drawn for all four local players.
// @retail 0x13ac30
void new_hud_clear_all_drawn_statuses(void)
{
	for (long index = 0; index < 4; index++)
	{
		new_hud_clear_drawn_status(index);
	}
}

void *game_state_reserve_block(char const *name, char const *type, long size);

/* the new hud's game state (g_new_hud_state, 0x1e4 bytes) */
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

// Plays or stops the sounds for a low, empty, falling or recharging shield and for target locks.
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

// Fills in the target flags of the HUD status: a friend, a special part under the aim, or trackable.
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

// Gets the four input values that a HUD widget names: time, opacity, shield, ammunition, score and others.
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

/* the item a status record selects by type and four masks of its state bits (modes, flags, item
   counts and the game's multiplayer state) */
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
	/* retail tests this mode against 1 a second time for the same bit */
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

/* the hud function context g_new_hud_function_context (src/user_interface_hud_functions.cpp) keeps four packed colours at +0x64 and
   their count, a byte, at +0x74: render_context_initialize, which sets up such a context, clears its byte
   +0x74, and new_hud_set_player_colors writes the colours at 0x502234 and the count at 0x502244 (=
   g_new_hud_function_context + 0x64 and + 0x74, verified at 0x13930f, 0x13933c) */
struct s_interface_function_context;
extern s_interface_function_context g_new_hud_function_context;

// Packs the four colors of a player appearance for the HUD shaders and stores the appearance.
// @retail 0x1392f8
void new_hud_set_player_colors(s_player_appearance const *appearance)
{
	s_player_appearance const *const *appearance_reference = &appearance;
	color3f colors[4];

	player_get_appearance_colors(NONE, false, appearance, colors);
	for (long i = 0; i < 4; i++)
	{
		((dword *)((byte *)&g_new_hud_function_context + 0x64))[i] = pack_color3f(&colors[i]);
	}
	byte *local_1 = &(*((byte *)&g_new_hud_function_context + 0x74));
	*local_1 = 4;
	((s_new_hud_globals *)g_new_hud_state)->appearance = **appearance_reference;
}

struct s_new_hud_player
{
	byte unknown00[0x84];
	s_player_appearance appearance;
};

// Stores the player whose colors the HUD uses and sets those colors.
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

/* the per-user interface state in the game state (called by hud_allocate_all_state) */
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

// Gets one of the four name and score texts of the scoreboard in the HUD status being drawn.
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

// Tells whether the HUD is drawn in the current view, by camera mode and settings.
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

// Gets which layout fits the viewport: 0 for full, 1 for half and 2 for quarter screen.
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
struct s_new_hud_fade_view
{
	byte unknown000[0x1d8];
	real current;
	real target;
	real rate;
};

long game_time_seconds_to_ticks(real seconds);

struct s_interface_pulse
{
	char delay;
	char ticks;
	char repeats;
	byte unknown03;
};

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// Gets how far the flash of a warning icon has come, from 0 to 1, for its first or second half.
// @retail 0x200891
real new_hud_icon_pulse_fraction(s_interface_pulse const *pulse, bool rising)
{
	(void)&rising;
	real fraction;
	if (!pulse->ticks)
		fraction = 1.0f;
	else
		fraction = (real)pulse->ticks * g_game_time_globals->rate * 1.5151515007019043f;
	if (rising)
		return PIN(fraction * 2.0, 0.0f, 1.0f);
	return PIN((fraction - 0.5f) * 2.0, 0.0f, 1.0f);
}

// Gets the width of a flashing warning icon as a fraction, or 1 if it does not flash.
// @retail 0x2008fc
real new_hud_icon_pulse_scale(s_interface_pulse const *pulse, bool enabled)
{
	(void)&enabled;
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

// Counts down the delay, flash and repeats of the nine warning icons of a local player.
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

// Starts fading the HUD to a value over a number of seconds, or sets it at once.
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

/* moves the value towards its target at its rate, stopping there */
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

/* the conditions of an interface element: masks of which one must match
   and none of the other may */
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

// Tells whether a widget shows: a wanted condition holds, no excluded one does, and ammunition is counted.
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

/* the state an ammunition counter shows */
static __forceinline long weapon_charge_to_percent(s_ammunition_state const *arg_1)
{
    return real_truncate(arg_1->charge * 100.0f);
}

// Gets the warning icon for the ammunition of a weapon: low or empty rounds or battery, or reload.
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

struct s_ammunition_warning_state
{
	long weapon_index;
	byte warning_kind;
	byte repeat_ticks;
};

void new_hud_flash_warning_icon(long arg_0, long arg_1, long arg_2, long arg_3);

// Shows the ammunition warning of a weapon when it starts, every five seconds, and at a trigger pull.
// @retail 0x13aa27
void new_hud_update_ammunition_warning(long arg_1, byte const *arg_2, byte *arg_3, long arg_4, byte const *arg_5)
{
	byte const *const *local_0 = &arg_5;
	s_ammunition_state const *state = (s_ammunition_state const *)arg_2;
	s_ammunition_warning_state *record = (s_ammunition_warning_state *)arg_3;

	if (state->weapon_index != record->weapon_index)
	{
		record->warning_kind = 0;
		record->weapon_index = state->weapon_index;
	}
	if (arg_4 != NONE)
	{
		s_ammunition_definition *definition = (s_ammunition_definition *)g_tag_instances[arg_4 & 0xffff].bytes;
		byte previous = record->warning_kind;
		byte local_1 = 0;
		if (state->magazine_capacity == 0)
		{
			if (definition->minimum_charge >= (1.0f - state->charge) * 100.0f)
				local_1 = 2;
		}
		else if (state->loaded_round_count <= definition->low_magazine_threshold)
		{
			local_1 = 1;
		}
		if (local_1 != previous && local_1 != 0)
		{
			long local_2 = new_hud_get_ammunition_warning(arg_4, state);
			if (local_2 != NONE)
				new_hud_flash_warning_icon(arg_1, local_2, 3, NONE);
			record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
		}
		if (local_1 != 0)
		{
			if (--record->repeat_ticks == 0)
			{
				long local_3 = new_hud_get_ammunition_warning(arg_4, state);
				record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				if (local_3 != NONE)
					new_hud_flash_warning_icon(arg_1, local_3, 1, NONE);
			}
			if (state->magazine_capacity != 0 && state->is_primary_trigger_pressed)
			{
				if (state->rounds == 0)
				{
					new_hud_flash_warning_icon(arg_1, 2, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
				else if (state->rounds <= definition->maximum_rounds && !state->is_reloading)
				{
					new_hud_flash_warning_icon(arg_1, 1, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
			}
			if (state->magazine == 0 && state->is_primary_trigger_pressed)
			{
				if (100 - PIN(weapon_charge_to_percent(state), 0, 100) == 0)
				{
					new_hud_flash_warning_icon(arg_1, 4, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
				else if (definition->minimum_charge >= (1.0f - state->charge) * 100.0f)
				{
					new_hud_flash_warning_icon(arg_1, 3, 1, NONE);
					record->repeat_ticks = (byte)game_time_seconds_to_ticks(5.0f);
				}
			}
		}
		record->warning_kind = local_1;
	}
}

void localized_text_copy(long tag_index, long string_handle, word *buffer);

/* copies one of the HUD's message strings into a buffer of 0x100 characters */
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

// Fills in one weapon of the HUD status from the state of the weapon, and gets its HUD layout tag.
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
bool new_hud_text_is_ready(s_text_widget const *arg_1, long arg_2,
    s_text_widget_state const *arg_3, color4f const *arg_4);
bool new_hud_overlay_is_ready(byte const *arg_1, long arg_2);
struct s_new_hud_bitmap_widget;
bool new_hud_bitmap_is_ready(long arg_1, byte const *arg_2, s_new_hud_bitmap_widget const *widget);
struct s_new_hud_overlay_widget;
void new_hud_draw_overlay_widget(s_new_hud_overlay_widget const *arg_0, long arg_1, color4f const *arg_2);
void new_hud_draw_bitmap_widget(long arg_1, byte const *arg_2, byte const *arg_3, real const *arg_4);
void __stdcall new_hud_draw_text_widget(long arg_1, byte const *arg_2, byte const *arg_3, real const *arg_4);

// Requests the bitmaps and characters of the widgets a layout shows; false if some are not loaded yet.
// @retail 0x13a3c6
bool new_hud_layout_is_loaded(long arg_1, long arg_2, byte const *arg_3, long arg_4)
{
	bool success;
	bool *const &kept = &success;
	*kept = true;
	s_new_hud_layout_view const *local_2 = (s_new_hud_layout_view const *)g_tag_instances[arg_1 & 0xffff].bytes;
    word local_3 = 0;
    word local_4 = 0;
    word local_5 = 0;
    word local_6 = 0;
    s_hud_weapon_item_view const *local_7;
    new_hud_build_condition_masks(arg_3, arg_2, arg_4, &local_7, &local_3, &local_4, &local_5, &local_6);
    if (local_2->overlay_widget_count > 0)
    {
        long local_8 = 0;
        long local_11 = local_2->overlay_widget_count;
        do
        {
            byte const *local_9 = local_2->overlay_widgets + local_8;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(local_9 + 8), local_3, local_4,
                local_6, (s_condition_subject const *)local_7, local_5))
            {
                real local_10[4];
                new_hud_widget_get_inputs(arg_2, local_9 + 4, local_10, arg_3, local_7);
                if (!new_hud_overlay_is_ready(local_9, arg_2)) success = false;
            }
            local_8 += 0x50;
        }
        while (--local_11);
    }
    if (local_2->bitmap_widget_count > 0)
    {
        long local_8 = 0;
        long local_11 = local_2->bitmap_widget_count;
        do
        {
            byte const *local_9 = local_2->bitmap_widgets + local_8;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(local_9 + 8), local_3, local_4,
                local_6, (s_condition_subject const *)local_7, local_5))
            {
                real local_10[4];
                new_hud_widget_get_inputs(arg_2, local_9 + 4, local_10, arg_3, local_7);
                if (!new_hud_bitmap_is_ready(arg_2, arg_3, (s_new_hud_bitmap_widget const *)local_9)) success = false;
            }
            local_8 += 0x64;
        }
        while (--local_11);
    }
    if (local_2->text_widget_count > 0)
    {
        long local_8 = 0;
        long local_11 = local_2->text_widget_count;
        do
        {
            byte const *local_9 = local_2->text_widgets + local_8;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(local_9 + 8), local_3, local_4,
                local_6, (s_condition_subject const *)local_7, local_5))
            {
                real local_10[4];
                new_hud_widget_get_inputs(arg_2, local_9 + 4, local_10, arg_3, local_7);
                if (!new_hud_text_is_ready((s_text_widget const *)local_9, arg_2, (s_text_widget_state const *)arg_3,
                    (color4f const *)local_10))
                    success = false;
            }
            local_8 += 0x54;
        }
        while (--local_11);
    }
	return success;
}

// Draws the widgets of a HUD layout whose conditions hold.
// @retail 0x13a532
void new_hud_layout_draw(long arg_1, long arg_2, byte const *arg_3, long arg_4)
{
	s_new_hud_layout_view const *local_2 = (s_new_hud_layout_view const *)g_tag_instances[arg_1 & 0xffff].bytes;
    word local_3 = 0;
    word local_4 = 0;
    word local_5 = 0;
    word local_6 = 0;
    s_hud_weapon_item_view const *item;
    new_hud_build_condition_masks(arg_3, arg_2, arg_4, &item, &local_3, &local_4, &local_5, &local_6);
    if (local_2->overlay_widget_count > 0)
    {
        long local_8 = 0;
        long local_11 = local_2->overlay_widget_count;
        do
        {
            byte const *local_9 = local_2->overlay_widgets + local_8;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(local_9 + 8), local_3, local_4,
                local_6, (s_condition_subject const *)item, local_5))
            {
                real local_10[4];
                new_hud_widget_get_inputs(arg_2, local_9 + 4, local_10, arg_3, item);
                new_hud_draw_overlay_widget((s_new_hud_overlay_widget const *)local_9, arg_2, (color4f const *)local_10);
            }
            local_8 += 0x50;
        }
        while (--local_11);
    }
    if (local_2->bitmap_widget_count > 0)
    {
        long local_8 = 0;
        long local_11 = local_2->bitmap_widget_count;
        do
        {
            byte const *local_9 = local_2->bitmap_widgets + local_8;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(local_9 + 8), local_3, local_4,
                local_6, (s_condition_subject const *)item, local_5))
            {
                real local_10[4];
                new_hud_widget_get_inputs(arg_2, local_9 + 4, local_10, arg_3, item);
                new_hud_draw_bitmap_widget(arg_2, arg_3, local_9, local_10);
            }
            local_8 += 0x64;
        }
        while (--local_11);
    }
    if (local_2->text_widget_count > 0)
    {
        long local_8 = 0;
        long local_11 = local_2->text_widget_count;
        do
        {
            byte const *local_9 = local_2->text_widgets + local_8;
            if (new_hud_widget_conditions_met((s_condition_masks const *)(local_9 + 8), local_3, local_4,
                local_6, (s_condition_subject const *)item, local_5))
            {
                real local_10[4];
                new_hud_widget_get_inputs(arg_2, local_9 + 4, local_10, arg_3, item);
                new_hud_draw_text_widget(arg_2, arg_3, local_9, local_10);
            }
            local_8 += 0x54;
        }
        while (--local_11);
    }
}

// Tells whether everything that the layouts of a HUD status show is loaded, and requests the rest.
// @retail 0x1393f3
bool new_hud_status_is_loaded(long arg_1, byte *arg_2)
{
	bool local_1 = true;
	((s_new_hud_globals_view *)g_new_hud_state)->strings = arg_2;
	if (*(long const *)(arg_2 + 0x14) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(arg_2 + 0x14), arg_1, arg_2, 3)) local_1 = false;
	}
	if (*(long const *)(arg_2 + 0x8) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(arg_2 + 0x8), arg_1, arg_2, 4)) local_1 = false;
	}
	if (*(long const *)(arg_2 + 0xc) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(arg_2 + 0xc), arg_1, arg_2, 1)) local_1 = false;
	}
	if (*(long const *)(arg_2 + 0x10) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(arg_2 + 0x10), arg_1, arg_2, 2)) local_1 = false;
	}
	if (*(long const *)(arg_2 + 0x14) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(arg_2 + 0x14), arg_1, arg_2, 3)) local_1 = false;
	}
	if (*(long const *)(arg_2 + 0x18) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(arg_2 + 0x18), arg_1, arg_2, 0)) local_1 = false;
	}
	if (*(long const *)(arg_2 + 0x0) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(arg_2 + 0x0), arg_1, arg_2, 0)) local_1 = false;
	}
	if (*(long const *)(arg_2 + 0x4) != NONE)
	{
		if (!new_hud_layout_is_loaded(*(long const *)(arg_2 + 0x4), arg_1, arg_2, 0)) local_1 = false;
	}
	return local_1;
}

// Draws all layouts of a HUD status: weapons, grenades, unit, seat and score.
// @retail 0x1394b9
void new_hud_status_draw(long arg_1, byte *arg_2)
{
	((s_new_hud_globals_view *)g_new_hud_state)->strings = arg_2;
	if (*(long const *)(arg_2 + 0x14) != NONE)
	{
		new_hud_layout_draw(*(long const *)(arg_2 + 0x14), arg_1, arg_2, 3);
	}
	if (*(long const *)(arg_2 + 0x8) != NONE)
	{
		new_hud_layout_draw(*(long const *)(arg_2 + 0x8), arg_1, arg_2, 4);
	}
	if (*(long const *)(arg_2 + 0xc) != NONE)
	{
		new_hud_layout_draw(*(long const *)(arg_2 + 0xc), arg_1, arg_2, 1);
	}
	if (*(long const *)(arg_2 + 0x10) != NONE)
	{
		new_hud_layout_draw(*(long const *)(arg_2 + 0x10), arg_1, arg_2, 2);
	}
	if (*(long const *)(arg_2 + 0x14) != NONE)
	{
		new_hud_layout_draw(*(long const *)(arg_2 + 0x14), arg_1, arg_2, 3);
	}
	if (*(long const *)(arg_2 + 0x18) != NONE)
	{
		new_hud_layout_draw(*(long const *)(arg_2 + 0x18), arg_1, arg_2, 0);
	}
	if (*(long const *)(arg_2 + 0x0) != NONE)
	{
		new_hud_layout_draw(*(long const *)(arg_2 + 0x0), arg_1, arg_2, 0);
	}
	if (*(long const *)(arg_2 + 0x4) != NONE)
	{
		new_hud_layout_draw(*(long const *)(arg_2 + 0x4), arg_1, arg_2, 0);
	}
}

void hud_player_status_build(byte *arg_1, long arg_2);
void new_hud_warning_icons_update(long arg_1);
void new_hud_update_ammunition_warning(long arg_1, byte const *arg_2, byte *arg_3, long arg_4, byte const *arg_5);
bool local_player_is_active(long arg_1);
void new_hud_fade_update(void);
long players_first_active_local_player(void);
long players_next_active_local_player(long arg_1);

__forceinline long local_player_find_unit(long arg_1)
{
    long local_1;
    if (local_player_is_active(arg_1))
    {
        long local_2 = player_get_index(arg_1);
        local_1 = *(long *)(g_player_records->data + (local_2 & 0xffff) * 0x21c + 0x2c);
    }
    else
        local_1 = NONE;
    return local_1;
}

// Updates the warnings, sounds, shown shield level and score lead of the HUD of a local player.
// @retail 0x13a838
void __stdcall new_hud_update_local_player(long arg_1)
{
    long const *local_0 = &arg_1;
    byte *local_1 = (byte *)g_new_hud_state + arg_1 * 0x6c;
    byte local_2[0x270];
    new_hud_warning_icons_update(arg_1);
    hud_player_status_build(local_2, arg_1);
    new_hud_update_warning_sounds(arg_1, (s_hud_shield_status_view const *)local_2);
    if (local_2[0x130])
    {
        real local_3 = local_2[0x133] ? 1.0f : 0.0f;
        real *local_15 = (real *)(local_1 + 0x28);
        if (*local_15 != local_3)
        {
            real local_4 = 2.0f / g_game_time_globals->ticks_per_second;
            if (local_3 > *local_15)
            {
                real local_5 = *local_15 + local_4;
                *local_15 = local_5 > 1.0f ? 1.0f : local_5;
            }
            else
            {
                real local_5 = *local_15 - local_4;
                *local_15 = local_5 > 0.0f ? local_5 : 0.0f;
            }
        }
    }
    long local_6 = local_player_find_unit(arg_1);
    if (local_6 != NONE)
    {
        byte const *local_8 = *(byte **)(g_object_headers->data + (local_6 & 0xffff) * 12 + 8);
        if (*(real *)local_1 > *(real *)(local_8 + 0xf0))
        {
            if (*(real *)(local_1 + 4) < 0.0f || *(real *)(local_1 + 4) > 1.0f)
                *(long *)(local_1 + 8) = g_game_time_globals->game_time;
            long local_10 = *(long *)(local_1 + 8);
            if (0.5f > (g_game_time_globals->game_time - local_10) * g_game_time_globals->rate)
                *(real *)(local_1 + 4) = 0.0f;
            else
            {
                *(real *)local_1 = *(real *)(local_8 + 0xf0);
                *(real *)(local_1 + 4) += (g_game_time_globals->game_time - local_10) * g_game_time_globals->rate;
                *(long *)(local_1 + 8) = g_game_time_globals->game_time;
            }
        }
        else
        {
            if (*(real *)(local_8 + 0xf0) > *(real *)local_1)
            {
                *(real *)local_1 = *(real *)(local_8 + 0xf0);
                *(real *)(local_1 + 4) = -1.0f;
            }
            else
            {
                *(real *)local_1 = *(real *)(local_8 + 0xf0);
                if (*(real *)(local_1 + 4) > 0.0f)
                    *(real *)(local_1 + 4) += (g_game_time_globals->game_time - *(long *)(local_1 + 8)) * g_game_time_globals->rate;
            }
            *(long *)(local_1 + 8) = g_game_time_globals->game_time;
        }
    }
    long local_12 = *(long *)(local_2 + 0xc);
    if (local_12 != NONE)
        new_hud_update_ammunition_warning(arg_1, local_2 + 0x88, local_1 + 0x18, local_12, local_2);
    local_12 = *(long *)(local_2 + 0x10);
    if (local_12 != NONE)
        new_hud_update_ammunition_warning(arg_1, local_2 + 0xc0, local_1 + 0x20, local_12, local_2);
}

// Updates the fade and the HUD of each local player and stops the sounds of unused ones.
// @retail 0x1391ed
void new_hud_update(void)
{
    word local_1 = 0;
    new_hud_fade_update();
    for (long local_2 = players_first_active_local_player(); local_2 != NONE; local_2 = players_next_active_local_player(local_2))
    {
        local_1 |= 1 << local_2;
        new_hud_update_local_player(local_2);
    }
    for (long local_3 = 0; local_3 < 4; local_3++)
    {
        if (!(local_1 & (1 << local_3)))
        {
            s_new_hud_user *local_4 = &((s_new_hud_globals *)g_new_hud_state)->users[local_3];
            new_hud_apply_sound_flags(local_3, 0, (s_interface_sound_block *)((byte *)g_hud_tag_settings + 0x418),
                local_4->warning_sound_indices, (word *)&local_4->active_sound_mask);
        }
    }
}
