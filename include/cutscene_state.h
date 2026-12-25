/* The state of the running cutscene: the letterbox, the titles and the subtitle on the screen, and whether
   a cutscene is playing. */

#ifndef CUTSCENE_STATE_H
#define CUTSCENE_STATE_H

#include "base_definitions.h"

struct short_rectangle2d;
struct s_cutscene_globals;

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

extern s_cutscene_globals *g_cutscene_globals;

#endif
