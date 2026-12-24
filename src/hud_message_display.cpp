// @flags /O1 /Ob1 /arch:SSE /Gr
/* Each local player has an action prompt, a queue of four messages and a timed event line.
   The players share the tutorial, timed message and countdown. This file also dispatches
   widget events to registered delegates. */

#include <math.h>
#include "camera_storage.h"
#include <stdlib.h>
#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "ui_widget_base.h"
#include "unicode_characters.h"
#include "render_view_records.h"
#include "map_marker_lists.h"
#include "screen_widgets.h"
#include "interface_rectangle.h"

/* The pragma keeps the intrinsic call to match the original's code. */
#pragma intrinsic(pow)

struct s_link
{
	long unknown00;
	s_link *next;
};

class c_vtable_base
{
public:
	virtual void method0(long a) = 0;
};

class c_list_item : public c_vtable_base, public s_link
{
};

class c_event_base
{
public:
	virtual void method0(s_event **event, long *key) = 0;
};

class c_event_item : public c_event_base, public s_link
{
};

struct s_item_list
{
	s_link *first;
};

struct s_hud_element
{
	byte unknown00[0x22];
	word flag_index;
	byte state;
	byte unknown25[0x1b];
};

struct s_hud_tag_data
{
	byte unknown00[0xc];
	word (*flags)[1];
	byte unknown10[4];
	s_hud_element *elements;
};

/* A counted message can stay visible after it stops accepting new pickups. */
struct s_hud_message
{
	long time;
	word text[0x3f];
	bool active;
	byte sequence;
	bool has_count;
	bool expired;
	short count;
};

struct s_hud_player
{
	s_hud_message messages[4];
	word text[0x110];
	long prompt_override;
	bool is_prompt_visible;
	byte unknown445;
	short prompt_age_ticks;
	long prompt_key;
	byte unknown44c[2];
	bool prompt_visibility_changed;
	bool flag_44f;
	long time_450;
	word status_message[0x3f];
	bool is_event_active;
	byte event_sequence;
	byte unknown4d4[4];
	long event_start_time;
	long event_duration_ticks;
};

struct s_hud_state
{
	s_hud_player players[4];
	byte unknown1380[4];
	bool is_tutorial_highlighted;
	byte next_sequence;
	byte unknown1386[6];
	s_hud_element *tutorial_message;
	s_hud_element *timed_message;
	short message_remaining_ticks;
	byte unknown1396[2];
	long timer_start_time;
	short timer_ticks;
	byte unknown139e[6];
	short timer_corner;
	byte is_timer_paused;
	byte is_timer_enabled;
};

struct s_view_globals
{
	byte unknown00;
	byte flag;
};

struct s_entry_globals_view
{
	byte unknown00[0x20c];
	long tag_index;
};

s_hud_state *g_hud_state;
s_view_globals *g_hud_visibility_flags;

// Calls each delegate in order with the same argument, such as a focused record or an input event.
// @retail 0x24c7c1
void delegate_broadcast_argument(s_item_list *list, long a)
{
	for (s_link *link = list->first; link; link = link->next)
	{
		static_cast<c_list_item *>(link)->method0(a);
	}
}

// Passes the input event and selected list item or button key to each registered delegate.
// @retail 0x24c7e4
void delegate_broadcast_widget_activation(void *list_pointer, s_event **event, long *key)
{
	s_item_list *list = (s_item_list *)list_pointer;
	for (s_link *link = list->first; link; link = link->next)
	{
		static_cast<c_event_item *>(link)->method0(event, key);
	}
}

// @retail 0x24c80b
s_hud_globals_definition *hud_get_globals_definition(void)
{
	s_hud_globals_definition *definition = 0;
	s_hud_globals_definition *settings = g_hud_tag_settings;
	if (settings)
		definition = (s_hud_globals_definition *)settings->unknown00;
	return definition;
}

// Selects a tutorial message by index when tutorials are enabled and the map has a message tag.
// @retail 0x24c831
void hud_set_tutorial_message(short index)
{
	s_entry_globals_view *globals = (s_entry_globals_view *)g_scenario;

	if (g_hud_visibility_flags->flag && globals->tag_index != NONE)
	{
		long tag_index = globals->tag_index;		s_hud_tag_data *data = (s_hud_tag_data *)g_tag_instances[tag_index & 0xffff].bytes;
		g_hud_state->tutorial_message = data->elements + index;
	}
}

// Only an element in state 1 with a clear flag can start a timed message.
// The countdown includes both the display time and the fade.
// @retail 0x24c878
void hud_start_timed_message(short index)
{
	long tag_index = ((s_entry_globals_view *)g_scenario)->tag_index;

	if (tag_index != NONE)
	{
		s_hud_tag_data *data = (s_hud_tag_data *)g_tag_instances[tag_index & 0xffff].bytes;
		s_hud_element *element = data->elements + index;

		if (element->state == 1 && *(byte *)(data->flags + element->flag_index) == 0)
		{
			s_hud_globals_definition *view = g_hud_tag_settings;
			s_hud_state *hud = g_hud_state;

			hud->timed_message = element;
			hud->message_remaining_ticks = view->timed_message.fade_ticks + view->timed_message.display_ticks;
		}
	}
}

// The script supplies minutes in a and seconds in b. The corner setting ranges from 0 through 4.
// @retail 0x24c8e2
void hud_timer_start(short a, short b)
{
	short ticks = (short)(a * 0x3c + b) * g_game_time_globals->ticks_per_second;

	g_hud_state->timer_ticks = ticks;
	g_hud_state->is_timer_paused = 0;
	g_hud_state->is_timer_enabled = 1;
	g_hud_state->timer_start_time = g_game_time_globals->game_time;

	short value = g_hud_state->timer_corner;
	g_hud_state->timer_corner = (value < 0) ? 0 : (value > 4) ? 4 : value;
}

// Pausing subtracts elapsed ticks from timer_ticks. Resuming adds them back to keep the
// original start time. Each call adjusts a positive count even if the pause flag is unchanged.
// @retail 0x24c93f
void hud_timer_set_paused(bool flag)
{
	g_hud_state->is_timer_paused = flag;

	short ticks = g_hud_state->timer_ticks;
	if (ticks > 0)
	{
		if (flag)
		{
			word delta = (word)g_hud_state->timer_start_time;
			delta -= (word)g_game_time_globals->game_time;
			g_hud_state->timer_ticks = delta + ticks;
		}
		else
		{
			short delta = (short)g_game_time_globals->game_time;
			delta -= (short)g_hud_state->timer_start_time;
			g_hud_state->timer_ticks = delta + ticks;
		}
	}
}

// Enabling a prompt clears its old text. Any change in visibility stays recorded
// until a message is added to the queue.
// @retail 0x24c98c
void hud_prompt_set_visible(long index, bool flag)
{
	s_hud_player *player = (s_hud_player *)g_hud_state + index;

	player->prompt_visibility_changed |= (player->is_prompt_visible != flag);
	player->is_prompt_visible = flag;
	player->prompt_override = 0;

	if (flag)
	{
		// The repeated assignment matches the original's code.
		player->prompt_override = 0;
		unicode_string_copy(player->text, (const word *)L"", 0xff);
	}

	player->flag_44f = flag;
}

void hud_get_message_text(long string_handle, word *buffer);
bool cutscene_is_playing();
long player_get_index(long user_index);
bool game_engine_can_draw_hud(long player_index);
long sound_play_nonspatial(real scale, long tag_index);

static inline s_hud_player *hud_player_get(long index)
{
	return &g_hud_state->players[index];
}

// The sound argument identifies the prompt. A new key restarts its quarter-second flash.
// The sound in tag_index plays only after more than a quarter second with no prompt key.
// @retail 0x24ca1d
void hud_prompt_set_text(long player_index, word const *text, long sound, long tag_index)
{
	s_hud_player *player = hud_player_get(player_index);

	unicode_string_copy(player->text, text, 0xff);
	player->text[0xff] = 0;
	player->is_prompt_visible = true;
	player->prompt_override = 0;

	if (player->prompt_key != sound)
	{
		if (player->prompt_key == NONE && player->prompt_age_ticks > g_game_time_globals->ticks_per_second / 4 && tag_index != NONE)
			sound_play_nonspatial(1.0f, tag_index);
		player->prompt_key = sound;
		player->prompt_age_ticks = 0;
	}
}

// @retail 0x24c9e9
void hud_prompt_set_from_string(long player_index, long string_handle, long sound, long tag_index)
{
	word text[0x100];

	text[0] = 0;
	hud_get_message_text(string_handle, text);
	hud_prompt_set_text(player_index, text, sound, tag_index);
}

/* Takes the first free slot or matching pickup count encountered in the scan.
   If neither exists, the oldest message gives up its slot. */
// @retail 0x24ccdb
s_hud_message *hud_message_select_slot(s_hud_player *player, word const *text, word const *plural_text)
{
	long oldest_time = 0x7fffffff;
	short oldest_index = 0;

	for (short i = 0; i < sizeof(player->messages) / sizeof(player->messages[0]); i++)
	{
		s_hud_message *message = &player->messages[i];

		if (!message->active)
			return message;
		if (message->has_count && !message->expired && text && plural_text &&
			!wcsncmp((wchar_t const *)message->text, (wchar_t const *)(message->count > 1 ? plural_text : text), 0x3f))
			return message;
		// The repeated test matches the original's code.
		if (!message->active)
			return message;
		if (oldest_time > message->time)
		{
			oldest_time = message->time;
			oldest_index = i;
		}
	}

	s_hud_message *oldest = &player->messages[oldest_index];

	oldest->active = false;
	return oldest;
}

// Each pickup refreshes the message time. The accumulated total selects the singular or plural text.
// @retail 0x24caac
void hud_message_add_count(long player_index, word const *text, word const *plural_text, long count)
{
	if (player_index != NONE)
	{
		s_hud_player *player = hud_player_get(player_index);
		s_hud_message *message = hud_message_select_slot(player, text, plural_text);

		if (!message->active)
			message->count = 0;
		message->count += count;
		unicode_string_copy(message->text, message->count > 1 ? plural_text : text, 0x3f);
		message->has_count = true;
		message->expired = false;
		message->time = g_game_time_globals->game_time;
		message->active = true;
		message->sequence = g_hud_state->next_sequence++;
		player->prompt_visibility_changed = false;
	}
}

// Ends accumulation for active messages with the given singular or plural text without hiding them.
// @retail 0x24cb54
void hud_message_expire_count(long player_index, word const *text, word const *plural_text)
{
	if (player_index != NONE)
	{
		s_hud_player *player = hud_player_get(player_index);

		for (long i = 0; i < 4; i++)
		{
			s_hud_message *message = &player->messages[i];

			if (message->active && message->has_count && !message->expired && text && plural_text &&
				!wcsncmp((wchar_t const *)message->text, (wchar_t const *)(message->count > 1 ? plural_text : text), 0x3f))
				message->expired = true;
		}
	}
}

// Passing no text to the slot search keeps ordinary messages separate even if their text matches.
// @retail 0x24cbee
void hud_message_queue_text(long player_index, word const *text)
{
	if (player_index != NONE && text && *text)
	{
		s_hud_player *player = hud_player_get(player_index);
		s_hud_message *message = hud_message_select_slot(player, NULL, NULL);

		unicode_string_copy(message->text, text, 0x3f);
		message->time = g_game_time_globals->game_time;
		message->active = true;
		message->has_count = false;
		message->expired = false;
		message->sequence = g_hud_state->next_sequence++;
		player->prompt_visibility_changed = false;
	}
}

// @retail 0x24cbbf
void hud_message_queue_string_id(long player_index, long string_handle)
{
	word text[0x100];

	text[0] = 0;
	hud_get_message_text(string_handle, text);
	hud_message_queue_text(player_index, text);
}

// The event line sits above the status line and fades over the number of ticks in value.
// @retail 0x24cc73
void hud_set_timed_event_text(long player_index, word const *text, long value)
{
	if (player_index != NONE)
	{
		s_hud_player *player = hud_player_get(player_index);

		unicode_string_copy(player->status_message, text, 0x3f);
		// The volatile writes match the original's code.
		s_hud_player volatile *event_state = player;
		event_state->time_450 = g_game_time_globals->game_time;
		event_state->is_event_active = true;
		event_state->event_sequence = g_hud_state->next_sequence++;
		event_state->event_start_time = g_game_time_globals->game_time;
		event_state->event_duration_ticks = value;
	}
}

/* An active second message takes precedence over an inactive first one. Otherwise the newest
   message comes first, with the sequence number breaking ties within a tick. */
// @retail 0x24cd7a
int __cdecl hud_message_compare(void const *a, void const *b)
{
	s_hud_message const *message_a = (s_hud_message const *)a;
	s_hud_message const *message_b = (s_hud_message const *)b;
	int result;

	if (message_b->active && !message_a->active)
		return 1;

	result = message_b->time - message_a->time;
	if (!result)
		result = message_b->sequence - message_a->sequence;

	return result;
}

// @retail 0x24cdaf
void __fastcall hud_messages_clear_all(void)
{
	for (long i = 0; i < 4; i++)
	{
		for (long j = 0; j < 4; j++)
			g_hud_state->players[i].messages[j].active = false;
	}
}

// Each of the four slots that passes the HUD checks uses one tick of the shared timed message.
// Even a slot without a player can pass these checks.
// Queued messages expire by game time once their display and fade intervals have both passed.
// @retail 0x24cdd8
void hud_messages_update(long player_index)
{
	s_hud_globals_definition *view = hud_get_globals_definition();

	if (view && player_index != NONE && !cutscene_is_playing() && game_engine_can_draw_hud(player_get_index(player_index)))
	{
		s_hud_state *hud = g_hud_state;
		s_hud_player *player = &hud->players[player_index];
		short *ticks;
		long value;

		if (hud->timed_message && hud->message_remaining_ticks > 0)
			hud->message_remaining_ticks--;

		ticks = &player->prompt_age_ticks;
		value = *ticks + 1;
		if (*ticks + 1 > 0x7fff)
			value = 0x7fff;
		*ticks = (short)value;

		for (long i = 0; i < 4; i++)
		{
			s_hud_message *message = &player->messages[i];

			if (message->active && (real)(g_game_time_globals->game_time - message->time) * g_game_time_globals->rate >= view->display_time + view->fade_time)
			{
				message->time = NONE;
				message->active = false;
			}
		}
	}
}

/* The text renderer passes the flash strength as the bits of a real number.
   At full strength each glyph grows by half around its center. */
// @retail 0x24cedf
bool __stdcall hud_prompt_on_quad_draw(real *vertices, long parameter)
{
	real scale;

	*(long *)&scale = parameter;

	if (scale > 0.0f)
	{
		s_interface_quad_vertex *quad = (s_interface_quad_vertex *)vertices;
		real center_x = (quad[0].position.x + quad[2].position.x) * 0.5f;
		real center_y = (quad[0].position.y + quad[2].position.y) * 0.5f;

		for (long i = 0; i < 4; i++)
		{
			point2f delta;
			delta.x = (quad[i].position.x - center_x) * scale * 0.5f;
			delta.y = (quad[i].position.y - center_y) * scale * 0.5f;
			quad[i].position.x += delta.x;
			quad[i].position.y += delta.y;
		}
	}

	return true;
}

struct s_local_player_table_view
{
	byte unknown00[8];
	short count;
};

struct s_new_hud_visibility_view;
struct s_new_hud_globals_view
{
	byte unknown000[0x1b0];
	long text_count;
};

struct s_default_color_view;

extern s_new_hud_visibility_view *g_new_hud_state;
extern s_default_color_view *g_color_argb_black;

long font_table_entry_line_spacing(long font);
color4f *unpack_color4f(dword pixel, color4f *color);
color3f *unpack_color3f(dword pixel, color3f *color);
dword __cdecl pack_color4f(const color4f *color);
void new_hud_get_anchor_position(long a, point2f *point);
real new_hud_get_opacity(long local_player_index);
void text_set_style(long font, long style, long justification, dword flags, color4f const *color, color4f const *field_24);
void text_set_color_unlimited(color4f const *color);
bool text_string_is_ready(word const *text, long font);
bool text_string_is_ready_as_styled(word const *text);
void text_draw_string_in_bounds(short_rectangle2d *bounds, word const *text);
void parse_text_substitutions(word *string, long maximum_length);
bool game_engine_get_status_text(long player_index, word *text, long maximum_count, long a);
bool game_engine_is_blackout_held(long local_player_index);
void text_measure_string(word const *text, short_rectangle2d const *bounds, short_rectangle2d *a, short_rectangle2d *b, real scale);

/* Measures from the given top left corner. Both outputs receive the first measured rectangle. */
// @retail 0x24ce9d
void hud_measure_message_text(long left, long top, short_rectangle2d *bounds, short_rectangle2d *result, word const *text)
{
	short_rectangle2d rect;

	rect.top = top;
	rect.left = left;
	rect.bottom = top + 1000;
	rect.right = left + 1000;
	text_measure_string(text, &rect, bounds, result, 1.0f);
	*result = *bounds;
}

/* The prompt sits above the queue. A timed event and the game status appear near the bottom.
   Split screen allows three queued messages, or two when the top area is in use. */
// @retail 0x24cf66
void hud_draw_player_messages(long local_player_index)
{
	s_hud_globals_definition *view = hud_get_globals_definition();

	if (view && local_player_index != NONE && !cutscene_is_playing() && game_engine_can_draw_hud(player_get_index(local_player_index)))
	{
		bool split_screen = ((s_local_player_table_view *)g_local_player_assignments)->count > 1;
		long font = split_screen ? 5 : 6;
		long line_height = font_table_entry_line_spacing(font);
		point2f origin;
		short top;
		s_widget_point position;
		short_rectangle2d bounds;
		short_rectangle2d text_bounds;
		word text[0x100];

		new_hud_get_anchor_position(1, &origin);
		position.x = (short)((long)origin.x - g_render_view_storage.camera.left);
		position.y = (short)((long)origin.y - g_render_view_storage.camera.top + 0x3c);
		top = position.y;
		if (split_screen)
			top -= 0x19;

		s_hud_player *player = hud_player_get(local_player_index);
		short count = 4 - (split_screen != 0);
		s_hud_state *hud = g_hud_state;
		bool timer_message = hud->timed_message && hud->message_remaining_ticks;
		bool tutorial_message = g_hud_visibility_flags->flag && hud->tutorial_message;
		bool scripted_message = player->is_prompt_visible && (player->prompt_override || player->text[0]);
		long height = 0;

		if (timer_message || tutorial_message || scripted_message)
		{
			color4f color;
			color4f field_24;
			if (timer_message)
			{
				s_hud_timed_message_definition const *timed = &g_hud_tag_settings->timed_message;
				real fraction;

				unpack_color4f(timed->color, &color);
				fraction = (real)hud->message_remaining_ticks / (real)timed->fade_ticks;
				color.alpha = (fraction > 1.0f ? 1.0f : fraction) * color.alpha;
				pack_color4f(&color);
			}
			else if (tutorial_message)
			{
				s_hud_globals_definition *globals = g_hud_tag_settings;

				unpack_color4f(hud->is_tutorial_highlighted ? globals->message_color : (!(globals->tutorial_color_flags & 1) ? globals->message_color : globals->alternate_tutorial_color), &color);
			}
			else
			{
				unpack_color3f(g_hud_tag_settings->message_color, (color3f *)&color.red);
				color.alpha = 1.0f;
			}

			// The player's marker color and HUD opacity replace the colors selected above.
			*(s_color_bits *)&color.red = *player_get_marker_color(local_player_index);
			color.alpha = new_hud_get_opacity(local_player_index);
			long fade_ticks = g_game_time_globals->ticks_per_second / 4;
			color3f const *white = (color3f *)g_color_rgb_black;
			*(color3f *)&field_24.red = *white;
			field_24.alpha = color.alpha;

			short ticks = player->prompt_age_ticks;
			if (ticks < fade_ticks)
			{
				real fraction = (real)ticks / (real)fade_ticks;
				if (fraction < 0.0f)
					fraction = 0.0f;
				else if (fraction > 1.0f)
					fraction = 1.0f;

				real flash = 1.0f - fraction;

				// Green and blue reuse the updated red channel in both colors.
				color.red = (1.0f - flash) * color.red + flash;
				color.green = (1.0f - flash) * color.red + flash;
				color.blue = (1.0f - flash) * color.red + flash;
				field_24.red = (1.0f - flash) * field_24.red + 0.5f * flash;
				field_24.green = (1.0f - flash) * field_24.red + 0.5f * flash;
				field_24.blue = (1.0f - flash) * field_24.red + 0.5f * flash;
				g_text_draw_state.vertex_proc = hud_prompt_on_quad_draw;
				g_text_draw_state.vertex_proc_parameter = *(long *)&flash;
			}

			bounds.left = position.x;
			bounds.right = g_render_view_storage.camera.outer.right - g_render_view_storage.camera.left;
			bounds.top = top;
			bounds.bottom = top + line_height * 5;
			text_bounds = bounds;
			text_set_style(font, NONE, 0, 0, &color, &field_24);
			text_set_color_unlimited(&color);

			// Timed and tutorial messages reserve space here. Only the prompt supplies text to draw.
			if (scripted_message && !player->prompt_override)
			{
				unicode_string_copy(text, player->text, 0x100);
				parse_text_substitutions(text, 0x100);
				if (text_string_is_ready(text, g_text_draw_state.font))
				{
					hud_measure_message_text(position.x, top, &bounds, &text_bounds, text);
					text_draw_string_in_bounds(&bounds, text);
				}
			}

			g_text_draw_state.first_line_indent = 0;
			g_text_draw_state.hanging_indent = 0;
			g_text_draw_state.vertex_proc = 0;
			g_text_draw_state.vertex_proc_parameter = 0;

			long text_height = text_bounds.bottom - top;
			if (text_height >= 0)
				height = text_height;
			if (split_screen)
				count--;
		}

		top += height;
		qsort(player->messages, 4, sizeof(s_hud_message), hud_message_compare);
		for (short i = 0; i < count; i++)
		{
			color4f color;
			color4f field_24;
			s_hud_message *message = &player->messages[i];

			if (!message->active)
				break;
			long game_time = g_game_time_globals->game_time;

			// Each draw during a blackout moves the message time forward by one tick.
			if (game_engine_is_blackout_held(local_player_index))
				message->time++;

			real age = (real)(game_time - message->time) * g_game_time_globals->rate;

			*(s_color_bits *)&color.red = *player_get_marker_color(local_player_index);
			color.alpha = new_hud_get_opacity(local_player_index);
			color4f const *shadow = (color4f *)g_color_argb_black;
			field_24 = *shadow;
			field_24.alpha = new_hud_get_opacity(local_player_index);

			// The fade starts after fade_time and lasts for display_time.
			if (age > view->fade_time)
			{
				real remaining = 1.0f - (age - view->fade_time) / view->display_time;
				real fade = remaining < 0.0f ? 0.0f : (remaining > 1.0f ? 1.0f : remaining);

				real scale = (real)pow((double)fade, (double)1.9f);
				color.alpha *= scale;
				field_24.alpha *= scale;
			}

			long message_height = 0;
			text_set_style(font, NONE, 0, 0, &color, &field_24);

			if (message->has_count)
			{
				if (message->count)
				{
					unicode_string_copy(text, message->text, 0x100);
					((s_new_hud_globals_view *)g_new_hud_state)->text_count = message->count;
					parse_text_substitutions(text, 0x100);
					if (text_string_is_ready(text, g_text_draw_state.font))
					{
						hud_measure_message_text(position.x, top, &bounds, &text_bounds, text);
						message_height = (short)(bounds.bottom - bounds.top);
						text_draw_string_in_bounds(&bounds, text);
					}
				}
				else if (text_string_is_ready_as_styled(message->text))
				{
					hud_measure_message_text(position.x, top, &bounds, &text_bounds, message->text);
					message_height = (short)(bounds.bottom - bounds.top);
					text_draw_string_in_bounds(&bounds, message->text);
				}
			}
			else if (text_string_is_ready_as_styled(message->text))
			{
				hud_measure_message_text(position.x, top, &bounds, &text_bounds, message->text);
				message_height = (short)(bounds.bottom - bounds.top);
				text_draw_string_in_bounds(&bounds, message->text);
			}

			top = (short)((real)message_height * view->line_spacing + (real)top);
		}

		color4f color;
		color4f field_24;
		s_hud_player *status_player = hud_player_get(local_player_index);
		color4f const *shadow = (color4f *)g_color_argb_black;
		field_24 = *shadow;
		long game_time = g_game_time_globals->game_time;
		long status_top = g_render_view_storage.camera.outer.bottom - g_render_view_storage.camera.top - 0x28;
		*(s_color_bits *)&color.red = *player_get_marker_color(local_player_index);
		bounds.left = g_render_view_storage.camera.outer.left - g_render_view_storage.camera.left;
		bounds.right = g_render_view_storage.camera.outer.right - g_render_view_storage.camera.left;
		bounds.bottom = status_top + line_height * 5;
		bounds.top = status_top;

		if (game_time >= status_player->event_start_time && game_time < status_player->event_start_time + status_player->event_duration_ticks)
		{
			long duration = !status_player->event_duration_ticks ? 1 : status_player->event_duration_ticks;
			real fade = pow(1.0f - (real)(game_time - status_player->event_start_time) / (real)duration, 0.4f);

			color.alpha = new_hud_get_opacity(local_player_index) * fade;
			field_24.alpha = new_hud_get_opacity(local_player_index) * fade;
			text_set_style(font, NONE, 2, 0, &color, &field_24);
			if (text_string_is_ready_as_styled(status_player->status_message))
				text_draw_string_in_bounds(&bounds, status_player->status_message);
		}

		bounds.bottom += 0x12;
		status_top += 0x12;
		bounds.top = status_top;
		*(s_color_bits *)&color.red = *player_get_marker_color(local_player_index);
		color.alpha = new_hud_get_opacity(local_player_index);
		field_24.alpha = new_hud_get_opacity(local_player_index);

		if (game_engine_get_status_text(player_get_index(local_player_index), text, 0x100, 1))
		{
			text_set_style(font, NONE, 2, 0, &color, &field_24);
			if (text_string_is_ready(text, g_text_draw_state.font))
				text_draw_string_in_bounds(&bounds, text);
		}
	}
}
