/* The loading screen formats progress in the console language. The same view setup serves the full-screen
   interface and each player in split screen. */

#ifndef LOADING_TEXT_AND_VIEWS_H
#define LOADING_TEXT_AND_VIEWS_H

#include <stddef.h>

/* Maximum line length in wide characters, excluding the terminator. */
enum { k_loading_line_length = 62 };

struct s_render_view_setup;
struct s_render_camera_source;

/* Unlisted languages use the English label. */
wchar_t const *__fastcall loading_text_get(void);

/* Appends formatted text and returns buffer. The line is cut to k_loading_line_length characters and
   terminated. */
wchar_t *__cdecl ustrnzcatf(wchar_t *buffer, wchar_t const *format, ...);

/* Sets the camera and bounds of a view. Player views are numbered from zero across the chosen layout, even when
   the player slots have gaps. The interface uses the full display and its safe area. */
void __fastcall render_view_initialize(
	long for_interface, long view_number, long player_slot, s_render_view_setup *view, long view_count,
	long layout, s_render_camera_source const *source);

#endif
