/* The loading screen uses the console language for its progress label. */

#ifndef LOADING_TEXT_AND_VIEWS_H
#define LOADING_TEXT_AND_VIEWS_H

#include <stddef.h>

struct s_render_view_setup;
struct s_render_camera_source;

/* Unlisted languages use the English label. */
wchar_t const *__fastcall loading_text_get(void);

/* The label and formatted percentage share a limit of 62 characters. A zero at index 62 ends the string
   even when the formatted text fills every available slot. */
wchar_t *__cdecl ustrnzcatf(wchar_t *buffer, wchar_t const *format, ...);

/* A player's grid cells determine the screen bounds and the scale of the field of view. Layout 0 is a
   single view, 1 is a standard split and 2 is a widescreen split. The interface always uses the full
   display and its safe area. */
void __fastcall render_view_initialize(
	long for_interface, long view_number, long player_slot, s_render_view_setup *view, long view_count,
	long layout, s_render_camera_source const *source);

#endif
