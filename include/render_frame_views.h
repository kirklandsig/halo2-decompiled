/* Draws a frame of the game: sets up a view for each local player and one for the interface, draws them
   and shows the finished picture. */

#ifndef RENDER_FRAME_VIEWS_H
#define RENDER_FRAME_VIEWS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "camera_storage.h"

/* How the views of a split screen divide it. With three views only one half has two (split_screen_draw_dividers). */
enum e_split_screen_layout
{
	_split_screen_none = 0,
	_split_screen_rows = 1,  /* one above the other */
	_split_screen_columns = 2,  /* side by side */
};

/* A view of the frame, as render_view_initialize sets it up. The world is drawn with frame_camera and what is
   visible is found with camera; both start out the same. The rest measures how bright the picture is. */
struct s_render_frame_view
{
	long is_interface_view, view_index, local_player_index;
	s_camera_storage camera;
	s_camera_storage frame_camera;
	real histogram_range[2][3]; /* the current and the smoothed low, high and average brightness */
	real *histogram;
	long histogram_index;
	dword frame_count;
};
CHECK_SIZE(s_render_frame_view, 0x118);
CHECK_OFFSET(s_render_frame_view, camera, 0xc);
CHECK_OFFSET(s_render_frame_view, frame_camera, 0x80);
CHECK_OFFSET(s_render_frame_view, histogram_range, 0xf4);

/* Builds a single full screen view and renders the interface without player views. */
void __fastcall render_draw_interface_only(void);

/* Draws the game's views or just the interface and waits for the vertical blank. The picture is shown only
   when no frames are left to wait for the texture and geometry caches. */
void __fastcall render_draw_and_present_frame(void);

#endif
