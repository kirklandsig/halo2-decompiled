// @flags /O1 /Ob1 /arch:SSE /Gr
/* Queues, times and draws messages on the heads-up display (HUD).
   Each local player has an action prompt, a message queue and a timed event line.
   The players share the tutorial, timed message and countdown.
   Start at hud_draw_player_messages, at the end. */

#include "hud_status.h"
#include "game_time_conversion.h"
#include "hud_widgets.h"
#include <limits.h>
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
#include "interface_rectangle.h"
#include "interface_bitmap_quad.h"

#include "hud_message_display.h"
#include "record_pool.h"
#include "new_hud_state_and_layouts.h"
#include "cutscene_state.h"
#include "local_player_lookup.h"
#include "game_engine_scoreboard.h"
#include "sound_play_requests.h"
#include "hs_game_evaluators.h"
#include "shader_external_vector.h"
#include "font_loading.h"
#include "color_conversion.h"
#include "color_packing.h"
#include "new_hud_anchors.h"
#include "text_layout.h"
#include "render_device.h"
#include "user_interface_text_parser.h"
#include "game_engine_shared_rules.h"
#include "player_lifecycle.h"

/* The original uses the intrinsic form of pow. */
#pragma intrinsic(pow)

/* One entry in the HUD message tag of the map: a tutorial or, with type 1, a timed message. Only one timed message can
   reserve space at the top of the display at a time. */
struct s_hud_element
{
	byte unknown00[0x22];
	word flag_index;
	byte type;
	byte unknown25[0x1b];
};
CHECK_SIZE(s_hud_element, 0x40);

enum { k_timed_hud_element_type = 1 };

/* The HUD message tag of the map, as far as this file reads it: the flags, of which each entry names one, and the
   entries. */
struct s_hud_tag_data
{
	byte unknown00[0xc];
	byte (*flags)[sizeof(word)];
	byte unknown10[4];
	s_hud_element *elements;
};

/* The fonts of the messages, as text_set_style numbers them. */
enum
{
	k_hud_split_screen_message_font = 5,
	k_hud_message_font = 6
};

/* The offsets and measurement size are in pixels. The message box holds five lines.
   The queue starts below the top left anchor, higher in split screen.
   The event line and the game's status stand above the bottom of the view. */
enum
{
	k_message_top_offset = 60,
	k_split_screen_message_rise = 25,
	k_event_line_bottom_offset = 40,
	k_status_line_offset = 18,
	k_message_box_line_count = 5,
	k_message_measure_size = 1000
};

/* Both powers apply to the fraction of time left. A queued message fades fastest at the
   start of its fade, the event line fastest at the end. */
#define k_message_fade_power 1.9f
#define k_event_fade_power 0.4f

enum
{
	k_hud_has_alternate_tutorial_color_flag = 1, /* s_hud_globals_definition::tutorial_color_flags */
	k_prompt_quiet_fraction = 4 /* a quarter of a second */
};

s_hud_state *g_hud_state;
s_hud_flags *g_hud_visibility_flags;

// Gets the HUD globals tag of the map, or null while there is none.
// @retail 0x24c80b
s_hud_globals_definition *hud_get_globals_definition(void)
{
	s_hud_globals_definition *definition = 0;
	s_hud_globals_definition *settings = g_hud_tag_settings;
	if (settings)
		definition = settings;
	return definition;
}

// Selects a tutorial message by index when tutorials are enabled and the map has a message tag.
// @retail 0x24c831
void hud_set_tutorial_message(short message_index)
{
	s_loaded_scenario *scenario = g_scenario;

	if (g_hud_visibility_flags->tutorials_enabled && scenario->hud_messages_tag_index != NONE)
	{
		long tag_index = scenario->hud_messages_tag_index;
		s_hud_tag_data *data = (s_hud_tag_data *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		g_hud_state->tutorial_message = data->elements + message_index;
	}
}

// Starts the timed message that all local players share, if the entry of the map's message tag is a timed one and its
// flag is clear. It replaces the previous one. Its countdown reserves the top of the display for the display and fade
// periods together.
// @retail 0x24c878
void hud_start_timed_message(short message_index)
{
	long tag_index = g_scenario->hud_messages_tag_index;

	if (tag_index != NONE)
	{
		s_hud_tag_data *data = (s_hud_tag_data *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		s_hud_element *element = data->elements + message_index;

		if (element->type == k_timed_hud_element_type && data->flags[element->flag_index][0] == 0)
		{
			s_hud_globals_definition *settings = g_hud_tag_settings;
			s_hud_state *hud = g_hud_state;

			hud->timed_message = element;
			hud->message_remaining_ticks = settings->timed_message.fade_ticks + settings->timed_message.display_ticks;
		}
	}
}

// Starts the countdown that all local players share, and brings the corner a script chose for it into range.
// @retail 0x24c8e2
void hud_timer_start(short minutes, short seconds)
{
	short ticks = (short)(minutes * k_seconds_per_minute + seconds) * g_game_time_globals->ticks_per_second;

	g_hud_state->timer_ticks = ticks;
	g_hud_state->is_timer_paused = 0;
	g_hud_state->is_timer_enabled = 1;
	g_hud_state->timer_start_time = g_game_time_globals->game_time;

	short corner = g_hud_state->timer_corner;
	g_hud_state->timer_corner = (corner < 0) ? 0 : (corner > k_last_timer_corner) ? k_last_timer_corner : corner;
}

// Pauses or resumes the shared countdown. Pausing subtracts elapsed ticks from timer_ticks. Resuming adds them back to
// keep the original start time. Each call adjusts a positive count even if the pause flag is unchanged.
// @retail 0x24c93f
void hud_timer_set_paused(bool is_paused)
{
	g_hud_state->is_timer_paused = is_paused;

	short ticks = g_hud_state->timer_ticks;
	if (ticks > 0)
	{
		if (is_paused)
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

// Shows or hides a local player's action prompt. Enabling it clears its old text.
// A visibility change stays recorded until the player gets a new queued message
// or an existing message gains another count.
// @retail 0x24c98c
void hud_prompt_set_visible(long local_player_index, bool is_visible)
{
	s_hud_player *player = &g_hud_state->players[local_player_index];

	player->prompt_visibility_changed |= (player->is_prompt_visible != is_visible);
	player->is_prompt_visible = is_visible;
	player->prompt_override = 0;

	if (is_visible)
	{
		// The original clears it a second time here.
		player->prompt_override = 0;
		unicode_string_copy(player->prompt_text, (const word *)L"", k_hud_prompt_length);
	}

	player->last_prompt_visibility = is_visible;
}

/* Returns the local player's HUD record, which holds the message queue, action prompt and event line. */
static inline s_hud_player *hud_player_get(long local_player_index)
{
	return &g_hud_state->players[local_player_index];
}

// Sets the text of a local player's action prompt and makes it visible. A change of key restarts the flash.
// Sound requires the previous key to have been NONE for over a quarter second.
// Hiding a prompt alone does not clear its key.
// @retail 0x24ca1d
void hud_prompt_set_text(long local_player_index, word const *text, long prompt_key, long sound_tag_index)
{
	s_hud_player *player = hud_player_get(local_player_index);

	unicode_string_copy(player->prompt_text, text, k_hud_prompt_length);
	player->prompt_text[k_hud_prompt_length] = 0;
	player->is_prompt_visible = true;
	player->prompt_override = 0;

	if (player->prompt_key != prompt_key)
	{
		if (player->prompt_key == NONE &&
			player->prompt_age_ticks > g_game_time_globals->ticks_per_second / k_prompt_quiet_fraction &&
			sound_tag_index != NONE)
			sound_play_nonspatial(1.0f, sound_tag_index);
		player->prompt_key = prompt_key;
		player->prompt_age_ticks = 0;
	}
}

// Sets a local player's action prompt to a localized text, even if that is empty.
// @retail 0x24c9e9
void hud_prompt_set_from_string(long local_player_index, long string_handle, long prompt_key, long sound_tag_index)
{
	word text[k_hud_message_text_length];

	text[0] = 0;
	hud_get_message_text(string_handle, text);
	hud_prompt_set_text(local_player_index, text, prompt_key, sound_tag_index);
}

/* Returns the first free slot or the first unexpired counting message with matching text, whichever comes first.
   The existing count selects which text to compare. Counts above one use the plural form.
   If neither slot exists, the oldest message gives up its slot. */
// @retail 0x24ccdb
s_hud_message *hud_message_select_slot(s_hud_player *player, word const *text, word const *plural_text)
{
	long oldest_time = LONG_MAX;
	short oldest_index = 0;

	for (short i = 0; i < NUMBEROF(player->messages); i++)
	{
		s_hud_message *message = &player->messages[i];

		if (!message->active)
			return message;
		if (message->has_count && !message->expired && text && plural_text &&
			!wcsncmp((wchar_t const *)message->text, (wchar_t const *)(message->count > 1 ? plural_text : text),
				k_hud_message_length))
			return message;
		// The original tests this a second time here.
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

// Adds a count to a matching message or starts a new message. Both pickups and game events use this function.
// Each addition refreshes the message time. The accumulated total selects the singular or plural text.
// @retail 0x24caac
void hud_message_add_count(long local_player_index, word const *text, word const *plural_text, long count)
{
	if (local_player_index != NONE)
	{
		s_hud_player *player = hud_player_get(local_player_index);
		s_hud_message *message = hud_message_select_slot(player, text, plural_text);

		if (!message->active)
			message->count = 0;
		message->count += count;
		unicode_string_copy(message->text, message->count > 1 ? plural_text : text, k_hud_message_length);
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
void hud_message_expire_count(long local_player_index, word const *text, word const *plural_text)
{
	if (local_player_index != NONE)
	{
		s_hud_player *player = hud_player_get(local_player_index);

		for (long i = 0; i < k_hud_message_count; i++)
		{
			s_hud_message *message = &player->messages[i];

			if (message->active && message->has_count && !message->expired && text && plural_text &&
				!wcsncmp((wchar_t const *)message->text, (wchar_t const *)(message->count > 1 ? plural_text : text),
				k_hud_message_length))
				message->expired = true;
		}
	}
}

// Queues a text for a local player. Passing no text to the slot search keeps ordinary messages separate even if their
// text matches.
// @retail 0x24cbee
void hud_message_queue_text(long local_player_index, word const *text)
{
	if (local_player_index != NONE && text && *text)
	{
		s_hud_player *player = hud_player_get(local_player_index);
		s_hud_message *message = hud_message_select_slot(player, NULL, NULL);

		unicode_string_copy(message->text, text, k_hud_message_length);
		message->time = g_game_time_globals->game_time;
		message->active = true;
		message->has_count = false;
		message->expired = false;
		message->sequence = g_hud_state->next_sequence++;
		player->prompt_visibility_changed = false;
	}
}

// Queues a localized text for a local player if there is one.
// @retail 0x24cbbf
void hud_message_queue_string_id(long local_player_index, long string_handle)
{
	word text[k_hud_message_text_length];

	text[0] = 0;
	hud_get_message_text(string_handle, text);
	hud_message_queue_text(local_player_index, text);
}

// Sets the event line, which sits above the status line, and lets it fade over a number of ticks.
// @retail 0x24cc73
void hud_set_timed_event_text(long local_player_index, word const *text, long duration_ticks)
{
	if (local_player_index != NONE)
	{
		s_hud_player *player = hud_player_get(local_player_index);

		unicode_string_copy(player->event_text, text, k_hud_message_length);
		// The volatile pointer keeps the writes in the order of the original. The draw code times the fade from
		// event_start_time.
		s_hud_player volatile *event_state = player;
		event_state->event_set_time = g_game_time_globals->game_time;
		event_state->was_event_set = true;
		event_state->event_sequence = g_hud_state->next_sequence++;
		event_state->event_start_time = g_game_time_globals->game_time;
		event_state->event_duration_ticks = duration_ticks;
	}
}

/* Compares two messages for qsort: an active second message goes before an inactive first one. Otherwise the
   newest message comes first, with the sequence number breaking ties within a tick. */
// @retail 0x24cd7a
int __cdecl hud_message_compare(void const *first, void const *second)
{
	s_hud_message const *first_message = (s_hud_message const *)first;
	s_hud_message const *second_message = (s_hud_message const *)second;
	int result;

	if (second_message->active && !first_message->active)
		return 1;

	result = second_message->time - first_message->time;
	if (!result)
		result = second_message->sequence - first_message->sequence;

	return result;
}

// Takes the queued messages of all local players off the display. Prompts and event lines stay.
// @retail 0x24cdaf
void __fastcall hud_messages_clear_all(void)
{
	for (long player_index = 0; player_index < k_hud_user_count; player_index++)
	{
		for (long i = 0; i < k_hud_message_count; i++)
			g_hud_state->players[player_index].messages[i].active = false;
	}
}

// Ages the prompt by one tick and retires messages whose display and fade times have elapsed, even if never drawn.
// The timed message is shared, yet each of the four slots that passes the HUD checks takes a tick off it. Even
// a slot without a player can pass these checks.
// @retail 0x24cdd8
void hud_messages_update(long local_player_index)
{
	s_hud_globals_definition *settings = hud_get_globals_definition();

	if (settings && local_player_index != NONE && !cutscene_is_playing() &&
		game_engine_can_draw_hud(player_get_index(local_player_index)))
	{
		s_hud_state *hud = g_hud_state;
		s_hud_player *player = &hud->players[local_player_index];
		short *age_ticks;
		long next_age_ticks;

		if (hud->timed_message && hud->message_remaining_ticks > 0)
			hud->message_remaining_ticks--;

		age_ticks = &player->prompt_age_ticks;
		next_age_ticks = *age_ticks + 1;
		if (*age_ticks + 1 > SHRT_MAX)
			next_age_ticks = SHRT_MAX;
		*age_ticks = (short)next_age_ticks;

		for (long i = 0; i < k_hud_message_count; i++)
		{
			s_hud_message *message = &player->messages[i];

			if (message->active &&
				(real)(g_game_time_globals->game_time - message->time) * g_game_time_globals->seconds_per_tick >=
					settings->fade_time + settings->display_time)
			{
				message->time = NONE;
				message->active = false;
			}
		}
	}
}

/* Enlarges a letter of a new prompt and always returns true to let the renderer draw it.
   The text renderer passes the flash strength as the bits of a real number.
   At full strength each letter grows by half around its center. */
// @retail 0x24cedf
bool __stdcall hud_prompt_on_quad_draw(real *vertices, long flash_bits)
{
	real flash;

	*(long *)&flash = flash_bits;

	if (flash > 0.0f)
	{
		// The text callback receives the four corners of one letter as a flat array.
		s_interface_quad_vertex *quad = (s_interface_quad_vertex *)vertices;
		// Opposite corners give the center of the letter.
		real center_x = (quad[0].position.x + quad[2].position.x) * 0.5f;
		real center_y = (quad[0].position.y + quad[2].position.y) * 0.5f;

		for (long i = 0; i < (int)k_quad_corner_count; i++)
		{
			point2f delta;
			delta.x = (quad[i].position.x - center_x) * flash * 0.5f;
			delta.y = (quad[i].position.y - center_y) * flash * 0.5f;
			quad[i].position.x += delta.x;
			quad[i].position.y += delta.y;
		}
	}

	return true;
}

/* Measures the rectangle that a text takes up from the given top left corner. Both outputs receive the first measured
   rectangle. */
// @retail 0x24ce9d
void hud_measure_message_text(long left, long top, short_rectangle2d *bounds, short_rectangle2d *result,
	word const *text)
{
	short_rectangle2d rect;

	rect.top = top;
	rect.left = left;
	rect.bottom = top + k_message_measure_size;
	rect.right = left + k_message_measure_size;
	text_measure_string(text, &rect, bounds, result, 1.0f);
	*result = *bounds;
}

/* Draws what a local player reads and sorts the queue in place. The prompt sits above the queue, and the event
   line and the game's status appear near the bottom. Split screen allows three queued messages, or two when
   the top area is in use. */
// @retail 0x24cf66
void hud_draw_player_messages(long local_player_index)
{
	s_hud_globals_definition *settings = hud_get_globals_definition();

	if (settings && local_player_index != NONE && !cutscene_is_playing() &&
		game_engine_can_draw_hud(player_get_index(local_player_index)))
	{
		// s_local_player_assignments and s_players_globals share the short user_count field at offset 8.
		// The number of local players is read through s_players_globals to match the original's code.
		bool split_screen = ((s_players_globals *)g_local_player_assignments)->user_count > 1;
		long font = split_screen ? k_hud_split_screen_message_font : k_hud_message_font;
		long line_height = font_table_entry_line_spacing(font);
		point2f origin;
		short top;
		short_point2d position;
		short_rectangle2d bounds;
		short_rectangle2d text_bounds;
		word text[k_hud_message_text_length];

		/* The place and the size of the queue. */
		new_hud_get_anchor_position(_hud_anchor_top_left, &origin);
		position.x = (short)((long)origin.x - g_render_view_storage.camera.left);
		position.y = (short)((long)origin.y - g_render_view_storage.camera.top + k_message_top_offset);
		top = position.y;
		if (split_screen)
			top -= k_split_screen_message_rise;

		s_hud_player *player = hud_player_get(local_player_index);
		short count = k_hud_message_count - (split_screen != 0);
		s_hud_state *hud = g_hud_state;

		/* The top area: the timed message, the tutorial or the prompt. */
		bool has_timed_message = hud->timed_message && hud->message_remaining_ticks;
		bool tutorial_message = g_hud_visibility_flags->tutorials_enabled && hud->tutorial_message;
		bool prompt_message = player->is_prompt_visible && (player->prompt_override || player->prompt_text[0]);
		long height = 0;

		if (has_timed_message || tutorial_message || prompt_message)
		{
			color4f color;
			color4f shadow_color;
			if (has_timed_message)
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

				unpack_color4f(hud->is_tutorial_highlighted ? globals->message_color :
					(!(globals->tutorial_color_flags & k_hud_has_alternate_tutorial_color_flag) ?
					globals->message_color : globals->alternate_tutorial_color), &color);
			}
			else
			{
				unpack_color3f(g_hud_tag_settings->message_color, &color.rgb);
				color.alpha = 1.0f;
			}

			// The player's marker color and HUD opacity replace the colors selected above.
			color.rgb = player_get_marker_color(local_player_index)->rgb;
			color.alpha = new_hud_get_opacity(local_player_index);
			long fade_ticks = g_game_time_globals->ticks_per_second / k_prompt_quiet_fraction;
			// The shared black colors store RGB as a point and ARGB as alpha bits and a vector.
			color3f const *black = (color3f *)g_color_rgb_black;
			shadow_color.rgb = *black;
			shadow_color.alpha = color.alpha;

			/* A new prompt flashes white and swells for a quarter of a second. */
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
				shadow_color.red = (1.0f - flash) * shadow_color.red + 0.5f * flash;
				shadow_color.green = (1.0f - flash) * shadow_color.red + 0.5f * flash;
				shadow_color.blue = (1.0f - flash) * shadow_color.red + 0.5f * flash;
				g_text_draw_state.vertex_proc = hud_prompt_on_quad_draw;
				g_text_draw_state.vertex_proc_parameter = *(long *)&flash;
			}

			bounds.left = position.x;
			bounds.right = g_render_view_storage.camera.safe_area.right - g_render_view_storage.camera.left;
			bounds.top = top;
			bounds.bottom = top + line_height * k_message_box_line_count;
			text_bounds = bounds;
			text_set_style(font, NONE, _text_justification_left, 0, &color, &shadow_color);
			text_set_color_unlimited(&color);

			// Only a prompt supplies text here, even when a timed or tutorial message is active.
			// Without measured prompt text, the queue starts below the full five-line box.
			if (prompt_message && !player->prompt_override)
			{
				unicode_string_copy(text, player->prompt_text, k_hud_message_text_length);
				parse_text_substitutions(text, k_hud_message_text_length);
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

		/* The queue below it, with the newest message first. */
		top += height;
		qsort(player->messages, k_hud_message_count, sizeof(s_hud_message), hud_message_compare);
		for (short i = 0; i < count; i++)
		{
			color4f color;
			color4f shadow_color;
			s_hud_message *message = &player->messages[i];

			if (!message->active)
				break;
			long game_time = g_game_time_globals->game_time;

			// Each draw during a blackout moves the message time forward by one tick.
			if (game_engine_is_blackout_held(local_player_index))
				message->time++;

			real age = (real)(game_time - message->time) * g_game_time_globals->seconds_per_tick;

			color.rgb = player_get_marker_color(local_player_index)->rgb;
			color.alpha = new_hud_get_opacity(local_player_index);
			color4f const *shadow = (color4f *)g_color_argb_black;
			shadow_color = *shadow;
			shadow_color.alpha = new_hud_get_opacity(local_player_index);

			// The message keeps the HUD opacity for display_time and fades over fade_time.
			if (age > settings->display_time)
			{
				real remaining = 1.0f - (age - settings->display_time) / settings->fade_time;
				real fade = remaining < 0.0f ? 0.0f : (remaining > 1.0f ? 1.0f : remaining);

				real scale = (real)pow((double)fade, (double)k_message_fade_power);
				color.alpha *= scale;
				shadow_color.alpha *= scale;
			}

			long message_height = 0;
			text_set_style(font, NONE, _text_justification_left, 0, &color, &shadow_color);

			/* For a nonzero count, parse_text_substitutions reads the total from the HUD.
			   A zero count leaves the message text unchanged. */
			if (message->has_count)
			{
				if (message->count)
				{
					unicode_string_copy(text, message->text, k_hud_message_text_length);
					g_new_hud_state->text_count = message->count;
					parse_text_substitutions(text, k_hud_message_text_length);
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

			top = (short)((real)message_height * settings->line_spacing + (real)top);
		}

		/* The event line near the bottom, while it fades. */
		color4f color;
		color4f shadow_color;
		s_hud_player *status_player = hud_player_get(local_player_index);
		color4f const *shadow = (color4f *)g_color_argb_black;
		shadow_color = *shadow;
		long game_time = g_game_time_globals->game_time;
		long status_top =
			g_render_view_storage.camera.safe_area.bottom - g_render_view_storage.camera.top - k_event_line_bottom_offset;
		color.rgb = player_get_marker_color(local_player_index)->rgb;
		bounds.left = g_render_view_storage.camera.safe_area.left - g_render_view_storage.camera.left;
		bounds.right = g_render_view_storage.camera.safe_area.right - g_render_view_storage.camera.left;
		bounds.bottom = status_top + line_height * k_message_box_line_count;
		bounds.top = status_top;

		if (game_time >= status_player->event_start_time &&
			game_time < status_player->event_start_time + status_player->event_duration_ticks)
		{
			long duration = !status_player->event_duration_ticks ? 1 : status_player->event_duration_ticks;
			real fade = pow(1.0f - (real)(game_time - status_player->event_start_time) / (real)duration,
				k_event_fade_power);

			color.alpha = new_hud_get_opacity(local_player_index) * fade;
			shadow_color.alpha = new_hud_get_opacity(local_player_index) * fade;
			text_set_style(font, NONE, _text_justification_center, 0, &color, &shadow_color);
			if (text_string_is_ready_as_styled(status_player->event_text))
				text_draw_string_in_bounds(&bounds, status_player->event_text);
		}

		/* The status of a multiplayer game below it. */
		bounds.bottom += k_status_line_offset;
		status_top += k_status_line_offset;
		bounds.top = status_top;
		color.rgb = player_get_marker_color(local_player_index)->rgb;
		color.alpha = new_hud_get_opacity(local_player_index);
		shadow_color.alpha = new_hud_get_opacity(local_player_index);

		if (game_engine_get_status_text(player_get_index(local_player_index), text, k_hud_message_text_length, true))
		{
			text_set_style(font, NONE, _text_justification_center, 0, &color, &shadow_color);
			if (text_string_is_ready(text, g_text_draw_state.font))
				text_draw_string_in_bounds(&bounds, text);
		}
	}
}
