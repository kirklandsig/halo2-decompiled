// @flags /O2 /arch:SSE /Gr
/* The scoreboard of a multiplayer match: it lays out the title, the rows of the teams and the rows of the
   players, and draws them. Start at game_engine_scoreboard_draw, at the end.
   Other functions here check whether the scoreboard lets the game draw the player's HUD
   (the display over the view), test the flag that delays the fade from black and look up multiplayer text. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "camera_storage.h"
#include "globals.h"
#include "slot_handler.h"
#include "game_engine_interface.h"
#include <string.h>
#include "game_engine_scoreboard.h"
#include "game_engine_round_clock.h"
#include "render_device.h"
#include "localized_string_tables.h"
#include "unicode_string_format.h"
#include "user_interface_text_parser.h"
#include "unicode_characters.h"
#include "game_engine_state_queries.h"
#include "simulation_world_and_updates.h"
#include "game_engine_respawn_rules.h"
#include "game_engine_standings.h"
#include "text_layout.h"
#include "shader_external_vector.h"
#include "scoreboard_cells.h"
#include "render_view_records.h"
#include "player_team_colors.h"
#include "font_loading.h"
#include "game_engine_shared_rules.h"
#include "game_variant_validation.h"
#include "simulation_view_records.h"
#include "value_limits.h"

/* Returns the record of a player, or null for NONE. The low 16 bits of the player index select the slot. */
__forceinline s_player_datum *score_player_get(long player_index)
{
	s_player_datum *result = NULL;
	if (player_index != NONE)
	{
		result = &((s_player_datum *)g_player_records->data)[player_index & k_player_slot_mask];
	}
	return result;
}

// Returns true if the player's HUD may be drawn. Only that player's own scoreboard hides it, once it is fully open.
// The scoreboard takes a quarter second to open, counted in whole ticks.
// The result is also true without an engine (the rules of the current multiplayer game), a player or a local user.
// @retail 0x161b60
bool game_engine_can_draw_hud(long player_index)
{
	c_game_engine_interface *engine = game_engine_get();
	bool result = true;

	if (engine && player_index != NONE)
	{
		s_player_datum *player = score_player_get(player_index);
		short user_index = player->user_index;

		if (user_index != NONE)
		{
			real fraction = (real)g_game_engine_local_state.scoreboard_open_ticks[user_index] * g_game_time_globals->seconds_per_tick * k_scoreboard_open_rate;

			if (PIN(fraction, 0.0f, 1.0f) >= 1.0f)
			{
				result = false;
			}
		}
	}
	return result;
}

// Returns the record of multiplayer settings in a tag, a block of data that the map file brings along.
PRIVATE __forceinline s_multiplayer_globals *scoreboard_tag_lookup(long tag_index)
{
	return (s_multiplayer_globals *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
}

// Returns an entry of the tag's universal block, the settings that every multiplayer game type shares: the names of
// players and teams, the colors of the teams and the list of strings.
PRIVATE __forceinline s_multiplayer_globals_element *multiplayer_universal_entry_get(
	s_multiplayer_globals *tag, long index)
{
	return &tag->universal[index];
}

// Copies a multiplayer string into a buffer of 256 wide characters. A missing string gives empty text.
// Without the multiplayer tag, its string list or a loaded language table, the buffer stays unchanged.
// @retail 0x161ef0
void game_engine_get_localized_text(long string_handle, word *buffer)
{
	s_tag_header_globals *globals = g_globals_tag;

	if (globals && globals->multiplayer_globals_tag_index != NONE)
	{
		s_multiplayer_globals *tag = scoreboard_tag_lookup(globals->multiplayer_globals_tag_index);
		s_multiplayer_globals_element *entry = multiplayer_universal_entry_get(tag, 0);

		if (entry->string_list_tag_index != NONE)
		{
			localized_text_copy(entry->string_list_tag_index, string_handle, buffer);
		}
	}
}

// Returns true if the engine has set this user's wait flag for geometry
// or lightmaps, the textures that store lighting.
// A player without a unit who is out of play can fade back in while the flag is set.
// game_engine_render_overlay clears the flag when nothing is missing or when the number of
// draws of this view with missing data exceeds three seconds' worth of game ticks.
// Fade opacity is separate.
// @retail 0x163040
bool game_engine_is_blackout_held(long user_index)
{
	bool result = false;

	if (game_engine_get())
	{
		result = (g_multiplayer_match_state->geometry_wait_flags & (1 << user_index)) != 0;
	}
	return result;
}

/* The layout in pixels, the font and the handles of the headings for game_engine_get_localized_text.
   game_engine_scoreboard.h has the widths of the columns. */
enum
{
	k_scoreboard_width = 0x10c,
	k_scoreboard_half_width = k_scoreboard_width / 2,
	k_team_name_space = k_scoreboard_width - k_connection_column_width - k_place_column_width,
	k_player_name_space = k_team_name_space - k_player_icon_width,
	k_scoreboard_row_height = 0x14,
	k_column_heading_offset = 0x18,
	k_heading_rows = 2,  /* the title and the column headings */
	k_heading_height = k_column_heading_offset + k_scoreboard_row_height,
	k_team_section_gap = 0x15,  /* between the teams and the players */
	k_scoreboard_font = 6,
	k_scoreboard_name_label = 0x7000105,
	k_scoreboard_rounds_label = 0x70000fd,
	k_initial_connection_quality = 1
};

/* The background of a row has the color of its team or player. The text mixes some of that color with white. */
#define k_row_background_opacity 0.25f
#define k_row_text_color_weight 0.3f
#define k_row_text_white_weight 0.7f
#define k_inactive_text_scale 0.4f
/* The next two are measured in the scoreboard's alpha, not in time. A row starts to fade in when alpha passes
   k_row_fade_delay times the share of rows above it. It is fully visible after alpha rises by another
   1 / k_row_fade_rate. */
#define k_row_fade_delay 0.5f
#define k_row_fade_rate 2.0f
#define k_heading_background_gray 0.125f

/* A team's row of the scoreboard. The score column shows points or time, depending on the game.
   There is no connection cell, so the space above the players' bars stays blank. */
struct s_game_engine_team_row
{
	s_scoreboard_value_cell place;
	s_scoreboard_label_cell name;
	s_scoreboard_value_cell rounds_won;
	s_scoreboard_value_cell score_value;
};

/* Tells which of the optional columns the teams' rows show. These are the first two fields of
   s_game_engine_scoreboard, which is passed for this record. */
struct s_team_row_columns
{
	bool show_score;
	bool show_team_rounds_won;
};

// Lays out a team's row in the color of the team, reserving space for the connection bars of the players' rows.
// The name fills the remaining space. Empty teams get dimmer text.
// @retail 0x1600f0
void game_engine_team_row_build(short_point2d const *position, s_team_row_columns const *columns, color3f const *color, real alpha,
	word const *name, long place, long rounds_won, long score_value, bool dim, s_game_engine_team_row *row)
{
	long rounds_won_width;
	long score_width;
	long name_width;
	color4f row_background;
	color4f row_text_color;
	short_rectangle2d bounds;
	s_text_buffer buffer;
	word score_text[k_engine_text_capacity];

	buffer.text[0] = 0;
	score_text[0] = 0;
	rounds_won_width = columns->show_team_rounds_won ? k_rounds_column_width : 0;
	score_width = columns->show_score ? k_score_column_width : 0;
	name_width = k_team_name_space - score_width - rounds_won_width;
	row_background.alpha = alpha * k_row_background_opacity;
	row_background.red = color->red;
	row_background.green = color->green;
	row_background.blue = color->blue;
	row_text_color.alpha = alpha;
	row_text_color.red = color->red * k_row_text_color_weight + k_row_text_white_weight;
	row_text_color.green = color->green * k_row_text_color_weight + k_row_text_white_weight;
	row_text_color.blue = color->blue * k_row_text_color_weight + k_row_text_white_weight;
	if (dim)
	{
		row_text_color.red *= k_inactive_text_scale;
		row_text_color.green *= k_inactive_text_scale;
		row_text_color.blue *= k_inactive_text_scale;
	}

	text_buffer_format(&buffer, (const word *)L"%d", place);
	bounds.left = position->x;
	bounds.top = position->y;
	bounds.right = bounds.left + k_place_column_width;
	bounds.bottom = bounds.top + k_scoreboard_row_height;
	row->place.initialize(&bounds, &row_background, &row_text_color, buffer.text, k_scoreboard_value_capacity, true);

	bounds.left = position->x + k_place_column_width;
	bounds.top = position->y;
	bounds.right = bounds.left + (short)name_width;
	bounds.bottom = bounds.top + k_scoreboard_row_height;
	row->name.initialize(&bounds, &row_background, &row_text_color, name, k_scoreboard_label_capacity, false);

	// Without the rounds won column the cell stays invalid and is never drawn.
	if (rounds_won_width)
	{
		text_buffer_format(&buffer, (const word *)L"%d", rounds_won);
		bounds.left = position->x + (short)name_width + k_place_column_width;
		bounds.top = position->y;
		bounds.right = bounds.left + (short)rounds_won_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->rounds_won.initialize(&bounds, &row_background, &row_text_color, buffer.text, k_scoreboard_value_capacity, true);
	}
	else
	{
		row->rounds_won.valid = false;
	}

	// Oddball, King of the Hill and Territories display points as minutes and seconds.
	// Holding several territories can earn several points in one second.
	if (score_width)
	{
		long mode = g_current_game->engine_index;

		if (mode >= _match_engine_oddball && (mode <= _match_engine_king_of_the_hill || mode == _match_engine_territories))
		{
			game_engine_format_time(score_value, score_text);
		}
		else
		{
			unicode_string_format(score_text, (const word *)L"%d", score_value);
		}
		bounds.left = position->x + (short)rounds_won_width + (short)name_width + k_place_column_width;
		bounds.top = position->y;
		bounds.right = bounds.left + (short)score_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->score_value.initialize(&bounds, &row_background, &row_text_color, score_text, k_scoreboard_value_capacity, true);
	}
	else
	{
		row->score_value.valid = false;
	}
}

/* A player's row of the scoreboard, with the player's icon and the quality of the connection. */
struct s_game_engine_player_row
{
	s_scoreboard_value_cell place;
	s_scoreboard_value_cell icon;
	s_scoreboard_label_cell name;
	s_scoreboard_value_cell rounds_won;
	s_scoreboard_value_cell score_value;
	s_scoreboard_connection_cell connection;
};

/* Tells which of the optional columns the players' rows show. These are the first three fields of
   s_game_engine_scoreboard, which is passed for this record. Players' rows do not read show_team_rounds_won. */
struct s_player_row_columns
{
	bool show_score;
	bool show_team_rounds_won;
	bool show_player_rounds_won;
};

// Lays out a player's scoreboard row, including the player icon and optional connection indicator.
// hide_ranking is set for a player without a team, who keeps only the name and any connection indicator.
// In individual games the player's slot serves as the team number, so a player there has a team unless it is NONE.
// @retail 0x1603f0
void game_engine_player_row_build(short_point2d const *position, real alpha, long player_index, word const *name, long place,
	long rounds_won, long score_value, bool hide_connection, bool show_death_icon, bool hide_ranking, color3f const *color, bool dim,
	s_game_engine_player_row *row, s_player_row_columns const *columns)
{
	long rounds_won_width;
	long score_width;
	long name_width;
	long quality;
	color4f row_background;
	color4f row_text_color;
	short_rectangle2d bounds;
	s_text_buffer buffer;
	word name_text[k_engine_text_capacity];
	word parsed_name[k_engine_text_capacity];
	word score_text[k_engine_text_capacity];

	buffer.text[0] = 0;
	score_text[0] = 0;
	rounds_won_width = columns->show_player_rounds_won ? k_rounds_column_width : 0;
	score_width = columns->show_score ? k_score_column_width : 0;
	name_width = k_player_name_space - score_width - rounds_won_width;
	row_background.alpha = alpha * k_row_background_opacity;
	row_background.red = color->red;
	row_background.green = color->green;
	row_background.blue = color->blue;
	row_text_color.alpha = alpha;
	row_text_color.red = color->red * k_row_text_color_weight + k_row_text_white_weight;
	row_text_color.green = color->green * k_row_text_color_weight + k_row_text_white_weight;
	row_text_color.blue = color->blue * k_row_text_color_weight + k_row_text_white_weight;
	if (dim)
	{
		row_text_color.red *= k_inactive_text_scale;
		row_text_color.green *= k_inactive_text_scale;
		row_text_color.blue *= k_inactive_text_scale;
	}

	// Leave the place blank until the player has a team.
	if (!hide_ranking)
	{
		text_buffer_format(&buffer, (const word *)L"%d", place);
		bounds.left = position->x;
		bounds.top = position->y;
		bounds.right = bounds.left + k_place_column_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->place.initialize(&bounds, &row_background, &row_text_color, buffer.text, k_scoreboard_value_capacity, true);
	}
	else
	{
		row->place.valid = false;
	}

	// The first character selects the player or death icon. Each has its own bitmap
	// and shader, the program that draws it. The no-icon code draws nothing.
	// A copy limit of one writes only the terminator. The icon code replaces it below.
	if (!hide_ranking)
	{
		bounds.left = position->x + k_place_column_width;
		bounds.top = position->y;
		bounds.right = bounds.left + k_player_icon_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->icon.initialize(&bounds, &row_background, &row_text_color, (const word *)L"", 1, false);
		if (show_death_icon && game_engine_is_round_active())
			row->icon.text[0] = _score_icon_dead;
		else
			row->icon.text[0] = dim ? _score_icon_none : _score_icon_player;
		// The cell reserves four bytes for the player index used by score_row_draw_icon.
		*(long *)row->icon.icon_player_index = player_index;
		row->icon.text_color.alpha = alpha;
	}
	else
	{
		row->icon.valid = false;
	}

	// Expand substitutions before copying the name into the cell.
	name_text[0] = 0;
	unicode_string_copy(name_text, name, k_engine_text_capacity);
	unicode_string_copy(parsed_name, name_text, k_engine_text_capacity);
	parse_text_substitutions(parsed_name, k_engine_text_capacity);
	unicode_string_copy(name_text, parsed_name, k_engine_text_capacity);
	/* The name width stays a long when computing the name and rounds cell bounds to match the original's code. */
	bounds.left = position->x + k_player_name_offset;
	bounds.top = position->y;
	bounds.right = bounds.left + name_width;
	bounds.bottom = bounds.top + k_scoreboard_row_height;
	row->name.initialize(&bounds, &row_background, &row_text_color, name_text, k_scoreboard_label_capacity, false);

	// In individual games, show rounds won only for players assigned to a team.
	if (rounds_won_width && !hide_ranking)
	{
		text_buffer_format(&buffer, (const word *)L"%d", rounds_won);
		bounds.left = position->x + name_width + k_player_name_offset;
		bounds.top = position->y;
		bounds.right = bounds.left + (short)rounds_won_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->rounds_won.initialize(&bounds, &row_background, &row_text_color, buffer.text, k_scoreboard_value_capacity, true);
	}
	else
	{
		row->rounds_won.valid = false;
	}

	if (score_width && !hide_ranking)
	{
		game_engine_score_to_text(score_value, score_text);
		bounds.left = position->x + (short)name_width + (short)rounds_won_width + k_player_name_offset;
		bounds.top = position->y;
		bounds.right = bounds.left + (short)score_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		row->score_value.initialize(&bounds, &row_background, &row_text_color, score_text, k_scoreboard_value_capacity, true);
	}
	else
	{
		row->score_value.valid = false;
	}

	// Players who left get no bars. For everyone else, the online session's current
	// membership list must include more than one machine.
	row->connection.valid = false;
	if (!hide_connection)
	{
		quality = k_initial_connection_quality;
		if (simulation_connection_get_quality(
			&g_multiplayer_match_state->connection_statistics[player_index & k_player_slot_mask],
			&quality))
		{
			bounds.left = position->x + (short)score_width + (short)name_width + (short)rounds_won_width + k_player_name_offset;
			bounds.top = position->y;
			bounds.right = bounds.left + k_connection_column_width;
			bounds.bottom = bounds.top + k_scoreboard_row_height;
			row->connection.initialize(&bounds, &row_background, &row_text_color, (const word *)L"",
				k_scoreboard_connection_capacity, true);
			row->connection.text[0] = (word)quality;
			row->connection.text_color.alpha = alpha;
		}
	}
}

/* A player's row. is_viewing_player is set for the player in whose view the scoreboard is drawn, whose row gets a
   border. */
struct s_scoreboard_player_entry
{
	s_game_engine_player_row row;
	bool is_viewing_player;
	byte padding1c5[3];
};

/* The whole scoreboard, laid out and ready to draw. The first three fields tell which columns show: the score, the
   rounds won of teams and the rounds won of players. Team and player rows have separate switches for the rounds won
   column. The label cells are the headings of the columns. */
struct s_game_engine_scoreboard
{
	bool show_score;
	bool show_team_rounds_won;
	bool show_player_rounds_won;
	byte padding03;
	s_scoreboard_title_cell title;
	s_scoreboard_label_cell place;
	s_scoreboard_label_cell name;
	s_scoreboard_label_cell rounds_won_label;
	s_scoreboard_label_cell score_value_label;
	s_scoreboard_label_cell unused_header_cell;
	s_game_engine_team_row teams[k_variant_team_limit];
	long team_count;
	s_scoreboard_player_entry players[k_variant_player_limit];
	long player_count;
};

/* Shows the rounds won column in a match of more than one round and hides it in a single round.
   Team games show it on the teams' rows. Individual games show it on the rows of players who have a place. */
PRIVATE __forceinline void scoreboard_set_rounds_won_columns(s_game_engine_scoreboard *panel)
{
	if (g_current_game->round_limit)
	{
		panel->show_team_rounds_won = true;
		panel->show_player_rounds_won = !game_engine_is_team_game();
	}
	else
	{
		panel->show_team_rounds_won = false;
		panel->show_player_rounds_won = false;
	}
}

// Gives a team's row in the statborg, which holds the player and team score tables.
// Keep the count in bytes from the start of the statborg. Direct team indexing changes the compiler's address
// calculation.
#define SCOREBOARD_TEAM_SCORES(scores, team) \
	((s_statborg_team *)((byte *)(scores) + (team) * sizeof(s_statborg_team) + offsetof(s_statborg, teams)))

/* Fills panel with the scoreboard as player_index sees it. It lists all players, including those who left.
   Team games list only teams that have had a player, even if now empty.
   Rows fade in from top to bottom as alpha rises from 0 to 1. When the finish countdown starts,
   the score column switches to stored totals. The host may still have to decide the last round
   and add its scores to those totals. */
// @retail 0x1608e0
void __stdcall game_engine_scoreboard_build(long player_index, s_game_engine_scoreboard *panel, real alpha)
{
	// This lookup indexes the player array. PLAYER_DATUM_AT in the row loop computes the same
	// address in bytes for a given slot. The two forms preserve the original address calculations.
	s_player_datum *local_player =
		&((s_player_datum *)g_player_records->data)[player_index & k_player_slot_mask];
	s_statborg *scores = NULL;
	if (game_engine_get())
		scores = &game_engine_multiplayer_state()->statborg;

	// Sort and rank the teams and players. The flag passed as the mode selects _rank_current_round (0) during play
	// and _rank_whole_game (1) once the finish countdown starts. The last argument orders tied teams by index.
	// In individual games, players who left come last. In both modes the next tests
	// favor players who still have lives, then those assigned to a team. Empty teams come last.
	// Team results come before individual results. During play, round scores decide.
	// Final standings compare rounds won, then total plus round score, then optionally
	// kills, fewer deaths and assists. The host adds the last round to the total without
	// clearing its score during the countdown, so the comparison can count it twice.
	s_standings standings;
	game_engine_build_standings(&standings, g_current_game->finish_countdown_started != false, true);
	long total_rows = standings.team_count + standings.player_count + k_heading_rows;
	long scoreboard_height = (standings.team_count ? k_team_section_gap : 0) +
		(standings.team_count + standings.player_count) * k_scoreboard_row_height + k_heading_height;

	// Hide scores in one-point rounds until the finish countdown.
	// A single-round game with that target shows no scores until then. It never shows rounds won.
	if (g_current_game->finish_countdown_started)
	{
		panel->show_score = true;
		scoreboard_set_rounds_won_columns(panel);
	}
	else
	{
		panel->show_score = g_current_game->score_to_win != 1;
		scoreboard_set_rounds_won_columns(panel);
	}

	// The board is centered horizontally in the camera's safe area, inside the screen margins.
	// The scroll limit is the number of pixels by which headings, rows and gap exceed that area.
	short safe_area_width = (short)(g_render_view_storage.camera.safe_area.right - g_render_view_storage.camera.safe_area.left);
	long safe_area_height = (short)(g_render_view_storage.camera.safe_area.bottom - g_render_view_storage.camera.safe_area.top);
	short_point2d origin;
	origin.x = (short)(safe_area_width / 2 - g_render_view_storage.camera.left +
		g_render_view_storage.camera.safe_area.left - k_scoreboard_half_width);
	if (scoreboard_height < safe_area_height)
		g_game_engine_local_state.scoreboard_scroll[local_player->user_index] = 0.0f;
	else
		g_game_engine_local_state.scoreboard_scroll[local_player->user_index] =
			PIN(g_game_engine_local_state.scoreboard_scroll[local_player->user_index], 0.0f,
				(real)(scoreboard_height - safe_area_height));
	origin.y = (short)(g_render_view_storage.camera.safe_area.top -
		(long)g_game_engine_local_state.scoreboard_scroll[local_player->user_index] - g_render_view_storage.camera.top);
	short_point2d row_position = origin;
	long row_number = 0;

	// The local status message doubles as the title. A zero suppress_score argument
	// lets the title show when the player leads, ties or trails.
	word title[k_scoreboard_title_capacity];
	{
		color4f title_background = { 0.0f, 0.0f, 0.0f, 0.0f };
		color4f title_color;
		real title_fraction = (real)row_number / (real)total_rows;
		title_color.alpha = PIN((alpha - title_fraction * k_row_fade_delay) * k_row_fade_rate, 0.0f, 1.0f);
		title_color.red = 1.0f;
		title_color.green = 1.0f;
		title_color.blue = 1.0f;
		game_engine_get_status_text(player_index, title, k_scoreboard_title_capacity, 0);
		short_rectangle2d title_bounds;
		title_bounds.left = origin.x;
		title_bounds.right = origin.x + k_scoreboard_width;
		title_bounds.top = origin.y;
		title_bounds.bottom = origin.y + k_scoreboard_row_height;
		panel->title.initialize(&title_bounds, &title_background, &title_color, title, k_scoreboard_title_capacity, false);
	}
	++row_number;

	// Lay out the column headings below the title.
	row_position.y = origin.y + k_column_heading_offset;
	word text[k_engine_text_capacity];
	{
		real header_fraction = (real)row_number / (real)total_rows;
		real header_alpha = PIN((alpha - header_fraction * k_row_fade_delay) * k_row_fade_rate, 0.0f, 1.0f);
		++row_number;
		color4f header_background;
		header_background.alpha = header_alpha;
		header_background.red = k_heading_background_gray;
		header_background.green = k_heading_background_gray;
		header_background.blue = k_heading_background_gray;
		color4f header_color;
		header_color.alpha = header_alpha;
		header_color.red = 1.0f;
		header_color.green = 1.0f;
		header_color.blue = 1.0f;
		// The name gains unused rounds and score space. Connection bars keep theirs.
		long name_width = k_team_name_space -
			(panel->show_team_rounds_won || panel->show_player_rounds_won ? k_rounds_column_width : 0) -
			(panel->show_score ? k_score_column_width : 0);
		long score_width = panel->show_score ? k_score_column_width : 0;
		long rounds_won_width = panel->show_team_rounds_won || panel->show_player_rounds_won ? k_rounds_column_width : 0;
		text[0] = 0;
		short_rectangle2d bounds;
		bounds.left = row_position.x;
		bounds.top = row_position.y;
		bounds.right = bounds.left + k_place_column_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		panel->place.initialize(&bounds, &header_background, &header_color, (word const *)L"", k_scoreboard_label_capacity, false);
		bounds.left = row_position.x + k_place_column_width;
		bounds.top = row_position.y;
		bounds.right = bounds.left + (short)name_width;
		bounds.bottom = bounds.top + k_scoreboard_row_height;
		game_engine_get_localized_text(k_scoreboard_name_label, text);
		panel->name.initialize(&bounds, &header_background, &header_color, text, k_scoreboard_label_capacity, false);
		if (rounds_won_width)
		{
			bounds.left = row_position.x + (short)name_width + k_place_column_width;
			bounds.top = row_position.y;
			bounds.right = bounds.left + (short)rounds_won_width;
			bounds.bottom = bounds.top + k_scoreboard_row_height;
			game_engine_get_localized_text(k_scoreboard_rounds_label, text);
			panel->rounds_won_label.initialize(&bounds, &header_background, &header_color, text, k_scoreboard_label_capacity, true);
		}
		else
			panel->rounds_won_label.valid = false;
		if (score_width)
		{
			bounds.left = row_position.x + (short)rounds_won_width + (short)name_width + k_place_column_width;
			bounds.top = row_position.y;
			bounds.right = bounds.left + (short)score_width;
			bounds.bottom = bounds.top + k_scoreboard_row_height;
			game_engine_get_localized_text(k_scoreboard_score_label, text);
			panel->score_value_label.initialize(&bounds, &header_background, &header_color, text, k_scoreboard_label_capacity, true);
		}
		else
			panel->score_value_label.valid = false;
	}
	panel->unused_header_cell.valid = false;

	// List teams in rank order. Keep empty teams visible in a dimmer color.
	// A rank is twice the count of teams or players ahead, plus one for a tie. The count stops at the first
	// team or player behind. It can miss a better player on a tied team because the standings order tied teams
	// by index and the rank comparison ignores that index. Divide the rank by two to drop the tie bit,
	// then add one to get the place to show.
	for (long team_row = 0; team_row < standings.team_count; ++team_row)
	{
		long team = standings.teams[team_row];
		real row_fraction = (real)row_number / (real)total_rows;
		real row_alpha = PIN((alpha - row_fraction * k_row_fade_delay) * k_row_fade_rate, 0.0f, 1.0f);
		s_event_name_buffer name;
		name.text[0] = 0;
		++row_number;
		name.game_engine_event_team_name(team);
		row_position.y += k_scoreboard_row_height;
		color3f color;
		color = team_get_color((short)team);
		short score_value;
		if (g_current_game->finish_countdown_started)
			score_value = SCOREBOARD_TEAM_SCORES(scores, team)->total_score;
		else
			score_value = SCOREBOARD_TEAM_SCORES(scores, team)->round_score;
		bool active = false;
		if (game_engine_is_team_game() && team >= 0 && team < k_variant_team_limit)
			active = (g_multiplayer_match_state->playing_teams & (1 << team)) != 0;
		game_engine_team_row_build(&row_position, (s_team_row_columns const *)panel, &color, row_alpha, name.text,
			standings.team_ranks[team_row] / 2 + 1, SCOREBOARD_TEAM_SCORES(scores, team)->rounds_won, score_value,
			!active, &panel->teams[team_row]);
	}
	panel->team_count = standings.team_count;

	// Separate the two lists only when there are teams.
	if (panel->team_count)
		row_position.y += k_team_section_gap;
	for (long player_row = 0; player_row < standings.player_count; ++player_row)
	{
		long row_player = standings.players[player_row];
		s_player_datum *player = PLAYER_DATUM_AT(row_player);
		real row_fraction = (real)row_number / (real)total_rows;
		real row_alpha = PIN((alpha - row_fraction * k_row_fade_delay) * k_row_fade_rate, 0.0f, 1.0f);
		++row_number;
		long place = standings.player_ranks[player_row] / 2 + 1;
		bool dim = false;

		// Use the team's place if listed in team standings. Read team and appearance by
		// byte offsets from the same player address to match the original's code.
		char const &team = *(char *)((byte *)player + offsetof(s_player_datum, team));
		if (game_engine_is_team_game() && team != NONE)
		{
			for (long team_row = 0; team_row < standings.team_count; ++team_row)
				if (team == standings.teams[team_row])
				{
					place = standings.team_ranks[team_row] / 2 + 1;
					break;
				}
		}

		// A player with no team gets white. Otherwise use the team color or, in individual play, the player's own.
		color3f colors[k_appearance_colors];
		player_get_appearance_colors(game_engine_is_team_game() ? team : NONE, team == NONE,
			(s_player_appearance *)((byte *)player + offsetof(s_player_datum, appearance)), colors);
		color3f color = colors[0];
		word flags = player->flags_word;
		if ((flags & k_player_has_left_flag) || !(flags & k_player_connected_flag) ||
			player_is_out_of_lives(row_player) || team == NONE)
			dim = true;
		row_position.y += k_scoreboard_row_height;
		s_player_row_columns *columns = (s_player_row_columns *)panel;
		game_engine_player_row_build(&row_position, row_alpha, row_player, player->name, place,
			scores->players[row_player & k_player_slot_mask].rounds_won,
			g_current_game->finish_countdown_started ?
				scores->players[row_player & k_player_slot_mask].total_score : scores->players[row_player & k_player_slot_mask].round_score,
			(bool)((flags >> k_player_has_left_bit) & 1),
			team != NONE && player->unit_index == NONE && !(flags & k_player_has_left_flag),
			team == NONE,
			&color, dim, &panel->players[player_row].row, columns);
		panel->players[player_row].is_viewing_player = row_player == player_index;
	}
	panel->player_count = standings.player_count;
}

#undef SCOREBOARD_TEAM_SCORES

CHECK_SIZE(s_player_appearance, s_player_datum::k_appearance_size);
CHECK_OFFSET(s_game_engine_player_row, icon, 0x48);
CHECK_OFFSET(s_game_engine_player_row, name, 0x90);
CHECK_OFFSET(s_game_engine_player_row, rounds_won, 0xf4);
CHECK_OFFSET(s_game_engine_player_row, score_value, 0x13c);
CHECK_OFFSET(s_game_engine_player_row, connection, 0x184);
CHECK_OFFSET(s_scoreboard_player_entry, is_viewing_player, 0x1c4);

struct s_engine_border_state;
/* Draws a pulsing border around a player's scoreboard row. The definition in game_engine_shared_rules.cpp
   reads the player's entry through a shorter record of its own. */
void score_panel_draw_row_border(s_engine_border_state const *state);

/* Tells whether a cell was laid out. Every kind of cell is passed as a value cell, since they differ only in how many
   characters they hold. The valid byte follows the text. */
PRIVATE __forceinline bool scoreboard_cell_is_valid(s_scoreboard_value_cell const *cell, long capacity)
{
	// This form stands to match the original's code.
	return *(bool const *)&cell->text[capacity];
}

// Fills the rectangle behind a cell that has been laid out.
PRIVATE __forceinline void scoreboard_draw_cell_background(s_scoreboard_value_cell const *cell, long capacity)
{
	// This form stands to match the original's code.
	if (scoreboard_cell_is_valid(cell, capacity))
		solid_rectangle_draw(&cell->bounds, &cell->background_color);
}

// Draws a valid cell's text with its alignment and color.
// text_set_color darkens colors with all three RGB components above 0.68, including white headings.
PRIVATE __forceinline void scoreboard_draw_cell_text(s_scoreboard_value_cell const *cell, long capacity)
{
	// This form stands to match the original's code.
	if (scoreboard_cell_is_valid(cell, capacity))
	{
		g_text_draw_state.style = NONE;
		g_text_draw_state.flags = 0;
		g_text_draw_state.justification = cell->centered ?
			_text_justification_center : _text_justification_left;
		text_set_color(&cell->text_color);
		text_draw_string(&cell->text_bounds, cell->text, NULL, NULL, 0, 1.0f, 0, NULL);
	}
}

// Draws the background or the text of a cell of any kind. The capacity passed on is that of the cell's own text.
#define DRAW_CELL_BACKGROUND(cell) scoreboard_draw_cell_background((s_scoreboard_value_cell const *)&(cell), sizeof((cell).text) / sizeof(word))
#define DRAW_CELL_TEXT(cell) scoreboard_draw_cell_text((s_scoreboard_value_cell const *)&(cell), sizeof((cell).text) / sizeof(word))

// Lays out and draws the scoreboard. Rows fade in from top to bottom as alpha rises from 0 to 1.
// Draws the players' icons first, then the heading and team backgrounds.
// Each player row gets its backgrounds and any connection bars, then a border if it belongs to player_index.
// Text comes last in font 6 with a black shadow if available.
// @retail 0x161420
void game_engine_scoreboard_draw(long player_index, real alpha)
{
	s_game_engine_scoreboard panel;
	game_engine_scoreboard_build(player_index, &panel, alpha);
	for (long i = 0; i < panel.player_count; ++i)
		score_row_draw_icon(&panel.players[i].row.icon);

	// Lay down the headings and team backgrounds before drawing player rows.
	solid_rectangle_begin();
	// The title and the headings are read through a pointer. This form stands to match the original's code.
	s_game_engine_scoreboard const *board = &panel;
	DRAW_CELL_BACKGROUND(board->place);
	DRAW_CELL_BACKGROUND(board->name);
	DRAW_CELL_BACKGROUND(board->rounds_won_label);
	DRAW_CELL_BACKGROUND(board->score_value_label);
	DRAW_CELL_BACKGROUND(board->unused_header_cell);
	for (long team_row = 0; team_row < panel.team_count; ++team_row)
	{
		DRAW_CELL_BACKGROUND(panel.teams[team_row].place);
		DRAW_CELL_BACKGROUND(panel.teams[team_row].name);
		DRAW_CELL_BACKGROUND(panel.teams[team_row].rounds_won);
		DRAW_CELL_BACKGROUND(panel.teams[team_row].score_value);
	}
	for (long player_row = 0; player_row < panel.player_count; ++player_row)
	{
		s_scoreboard_player_entry const *entry = &panel.players[player_row];

		// Only a valid icon cell with the no-icon code gets a background.
		// The background helper checks validity, so it skips players without a team.
		if (entry->row.icon.text[0] == _score_icon_none)
			DRAW_CELL_BACKGROUND(entry->row.icon);
		DRAW_CELL_BACKGROUND(entry->row.place);
		DRAW_CELL_BACKGROUND(entry->row.name);
		DRAW_CELL_BACKGROUND(entry->row.rounds_won);
		DRAW_CELL_BACKGROUND(entry->row.score_value);
		DRAW_CELL_BACKGROUND(entry->row.connection);
		// connection_cell_draw uses text[0] as the bar count only if the cell is valid.
		connection_cell_draw(&entry->row.connection);
		// The read of entry->is_viewing_player uses a byte offset from the entry base to match the original's code.
		if (((byte const *)entry)[offsetof(s_scoreboard_player_entry, is_viewing_player)])
			score_panel_draw_row_border((s_engine_border_state const *)entry);
	}

	// All text cells share a font and shadow.
	// Black is stored as alpha bits followed by an RGB vector.
	color4f const *shadow_color = (color4f const *)g_color_argb_black;
	color4f const *text_color = g_color_argb_white;
	font_get(g_font_index_table[k_scoreboard_font]);
	g_text_draw_state.font = k_scoreboard_font;
	text_set_color(text_color);
	if (shadow_color)
	{
		g_text_draw_state.shadow = true;
		g_text_draw_state.drop_shadow_tint = *shadow_color;
	}
	else
		g_text_draw_state.shadow = false;
	g_text_draw_state.style = NONE;
	g_text_draw_state.justification = _text_justification_left;
	g_text_draw_state.flags = 0;

	// Paint the labels over the backgrounds and connection bars.
	DRAW_CELL_TEXT(board->title);
	DRAW_CELL_TEXT(board->place);
	DRAW_CELL_TEXT(board->name);
	DRAW_CELL_TEXT(board->rounds_won_label);
	DRAW_CELL_TEXT(board->score_value_label);
	for (long team_row = 0; team_row < panel.team_count; ++team_row)
	{
		DRAW_CELL_TEXT(panel.teams[team_row].place);
		DRAW_CELL_TEXT(panel.teams[team_row].name);
		DRAW_CELL_TEXT(panel.teams[team_row].rounds_won);
		DRAW_CELL_TEXT(panel.teams[team_row].score_value);
	}
	for (long player_row = 0; player_row < panel.player_count; ++player_row)
	{
		DRAW_CELL_TEXT(panel.players[player_row].row.place);
		DRAW_CELL_TEXT(panel.players[player_row].row.name);
		DRAW_CELL_TEXT(panel.players[player_row].row.rounds_won);
		DRAW_CELL_TEXT(panel.players[player_row].row.score_value);
		DRAW_CELL_TEXT(panel.players[player_row].row.connection);
	}
}
