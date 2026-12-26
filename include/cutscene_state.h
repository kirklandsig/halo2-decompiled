/* The state of the running cutscene: the letterbox, the titles and the subtitle on the screen, and whether
   a cutscene is playing. */

#ifndef CUTSCENE_STATE_H
#define CUTSCENE_STATE_H

#include "base_definitions.h"
#include "camera_storage.h"
#include "display_text.h"
#include "layout_checks.h"

struct short_rectangle2d;

enum { k_cutscene_title_slot_count = 4 };

/* Clearing these four words sets both fields of every title slot in s_cutscene_overlay_view to NONE. */
struct s_cutscene_title_words
{
	long values[k_cutscene_title_slot_count];
};

/* The cutscene state. letterbox_fade goes from 0, no bars, to 1, full bars. s_cutscene_overlay_view shows the
   titles and the subtitle in the same bytes. */
struct s_cutscene_globals
{
	real letterbox_fade;
	bool shows_letterbox;
	bool is_playing;
	bool allows_player_revert;   /* a player may go back to the last save */
	bool skips_object_placement; /* a part of the level that opens does not get its objects */
	s_cutscene_title_words ids;
	byte unknown18[0xa];
	bool requires_revert_check;  /* no way back while the next map is still to come */
	byte unknown23;
};
CHECK_SIZE(s_cutscene_globals, 0x24);
CHECK_OFFSET(s_cutscene_globals, is_playing, 5);

/* Allocates the cutscene state in the game state, which is saved with the game, and clears it. */
void cutscene_initialize(void);

/* Clears the cutscene state and all titles for a new map. In the campaign (state 1) the letterbox is
   already fully shown. */
void cutscene_state_reset(void);

/* Marks the cutscene as stopped at map end. Outside the campaign it also clears the letterbox request. */
void cutscene_state_stop(void);

/* Advances the letterbox, the titles and the subtitle by one tick and removes the titles that have faded
   out. The letterbox takes one second to appear or to go. */
void __fastcall cutscene_update(void);

/* Returns whether a script has started a cutscene and not yet ended it. */
bool __fastcall cutscene_is_playing(void);

/* Shows a subtitle of the scenario for the given seconds, if its string exists. The 1.5 seconds added to
   the time are those in which it fades out (display_text_get_alpha). */
void __fastcall cutscene_subtitle_show(long string_handle, real seconds);

/* Gets the part of the screen between the letterbox bars, and the rectangles of the two bars. */
void __fastcall cutscene_letterbox_get_rectangles(
	short_rectangle2d *screen, short_rectangle2d *top_bar, short_rectangle2d *bottom_bar);

/* Tells whether any signed in player wants subtitles. */
bool __fastcall cutscene_subtitles_are_wanted(void);

/* A title on the screen: its index in the scenario, or NONE for a free slot, and the ticks it has been shown.
   The ticks are negative while the title waits to appear. */
struct s_title_state
{
	short index;
	short ticks;
};

/* The cutscene state (s_cutscene_globals) with its titles and subtitle. Scripts set the switches. */
struct s_cutscene_overlay_view
{
	real letterbox_fade; /* from 0, no bars, to 1, full bars */
	bool shows_letterbox;
	byte is_playing;
	byte allows_player_revert;   /* a player may go back to the last save */
	byte skips_object_placement; /* a part of the level that opens does not get its objects */
	s_title_state titles[k_cutscene_title_slot_count];
	s_display_text subtitle;
	byte unknown20[2];
	byte requires_revert_check;  /* no way back while the next map is still to come */
	byte unknown23;
};
CHECK_SIZE(s_cutscene_overlay_view, 0x24);
CHECK_OFFSET(s_cutscene_overlay_view, is_playing, 0x5);
CHECK_OFFSET(s_cutscene_overlay_view, subtitle, 0x18);
CHECK_OFFSET(s_cutscene_overlay_view, requires_revert_check, 0x22);

/* A title of the scenario. The times are in seconds: fade_out_start_time counts from the moment the title appears,
   the other two are the lengths of its fades. */
struct s_cutscene_title_definition
{
	long text_id;
	short_rectangle2d text_bounds;
	short justification;
	short font_index;
	dword foreground_tint;
	dword backdrop_tint;
	real fade_in_time;
	real fade_out_start_time;
	real fade_out_time;
};
CHECK_SIZE(s_cutscene_title_definition, 0x24);

extern s_cutscene_globals *g_cutscene_globals;

#endif
