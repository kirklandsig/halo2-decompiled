/* The saved state of cutscenes (s_cutscene_globals) and the functions that advance and query it.
   Scripts start and stop cutscenes, move the letterbox bars and put titles and subtitles on screen.
   The game keeps their progress between ticks and across checkpoints. cutscene_begin_end.cpp starts and
   ends playback. cutscene_title_show is declared in hs_game_evaluators.h. */

#ifndef CUTSCENE_STATE_H
#define CUTSCENE_STATE_H

#include "base_definitions.h"
#include "camera_storage.h"
#include "display_text.h"
#include "layout_checks.h"

enum { k_cutscene_title_slot_count = 4 };

/* Each title reserves a slot even while it waits to appear. A new title is dropped if all slots are busy. */
struct s_title_state
{
	short index; /* scenario title, or NONE for a free slot */
	short ticks; /* ticks since the scheduled start, negative during the delay */
};
CHECK_SIZE(s_title_state, 4);

/* Scripts set the switches in the saved game state. cutscene_update advances the fades and timers. */
struct s_cutscene_globals
{
	real letterbox_fade; /* from 0, no bars, to 1, full bars */
	bool shows_letterbox; /* target for the fade */
	bool is_playing;
	bool allows_player_revert;   /* a player may go back to the last save */
	bool skips_object_placement; /* suppress object placement when a map section opens during playback */
	s_title_state titles[k_cutscene_title_slot_count];
	s_cutscene_subtitle subtitle;
	byte unknown20[2];
	bool requires_revert_check;  /* block a player revert while the next map is pending */
	byte unknown23;
};
CHECK_SIZE(s_cutscene_globals, 0x24);
CHECK_OFFSET(s_cutscene_globals, is_playing, 0x5);
CHECK_OFFSET(s_cutscene_globals, titles, 0x8);
CHECK_OFFSET(s_cutscene_globals, subtitle, 0x18);
CHECK_OFFSET(s_cutscene_globals, requires_revert_check, 0x22);

/* The scenario supplies the text, style and timing of each title. All times are in seconds. */
struct s_cutscene_title_definition
{
	long text_id; /* entry in the scenario title strings */
	short_rectangle2d text_bounds; /* pixels, with zero width or height selecting the default HUD bounds */
	short justification; /* e_text_justification */
	short font_index; /* slot in g_font_index_table */
	/* The fade supplies the opacity of both colors. */
	dword foreground_tint; /* text RGB */
	dword backdrop_tint; /* shadow RGB */
	real fade_in_time;
	real fade_out_start_time; /* measured from the scheduled start of the title */
	real fade_out_time;
};
CHECK_SIZE(s_cutscene_title_definition, 0x24);

extern s_cutscene_globals *g_cutscene_globals;

/* Reserves and clears the cutscene state in the saved game. */
void cutscene_initialize(void);

/* Clears the state and frees every title slot. Campaign maps start with the letterbox fade at 1. */
void cutscene_state_reset(void);

/* Stops playback and clears the revert check at map end. Only campaign maps keep the letterbox request. */
void cutscene_state_stop(void);

/* Advances the bars and text one tick and removes expired titles and subtitles.
   The bars take one second to move all the way in or out. */
void __fastcall cutscene_update(void);

/* Returns true while a cutscene is playing. Returns false before initialization and between cutscenes. */
bool __fastcall cutscene_is_playing(void);

/* Replaces the subtitle for the given number of seconds plus its fade.
   A missing scenario or an empty or missing string leaves the current subtitle alone. */
void __fastcall cutscene_subtitle_show(long string_handle, real seconds);

/* Writes the visible picture and both bars in pixels. Each bar covers up to an eighth of the view's height.
   On widescreen displays the bars have zero height outside the main menu. */
void __fastcall cutscene_letterbox_get_rectangles(
	short_rectangle2d *picture, short_rectangle2d *top_bar, short_rectangle2d *bottom_bar);

/* Returns true if any signed-in player chose On, or chose Default and the game and map languages differ.
   A missing or invalid map language counts as English. */
bool __fastcall cutscene_subtitles_are_wanted(void);

#endif
