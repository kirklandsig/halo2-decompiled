/* A game frame has one to four player views and a separate view for the interface.
   All players share one view during a cutscene. While waiting for the game to run,
   the renderer draws only the interface view. */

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

enum
{
	k_exposure_range_count = 2,
	k_exposure_measure_count = 3
};

/* The renderer starts both cameras alike, tests visibility with camera and draws with frame_camera.
   render_player_view in fullscreen_passes.cpp passes the fields from histogram_range onward
   as one s_exposure_state. */
struct s_render_frame_view
{
	long is_interface_view;
	long view_index; /* Consecutive from zero, NONE for the interface. */
	long local_player_index; /* Local slot, or NONE for an unassigned view or the interface. */
	s_camera_storage camera;
	s_camera_storage frame_camera;
	/* Current and smoothed brightness, each in low, high, average order. */
	real histogram_range[k_exposure_range_count][k_exposure_measure_count];
	real *histogram; /* Shared buffer for the fractions of pixels at 256 brightness levels. */
	long histogram_index; /* View index, clamped to 0 or 1 when selecting the exposure curve. */
	dword frame_count; /* Counts exposure updates, including the last reset. Measurement modes sample every
	                      eighth update. screen_effects_draw uses reset mode. */
};
CHECK_SIZE(s_render_frame_view, 0x118);
CHECK_OFFSET(s_render_frame_view, camera, 0xc);
CHECK_OFFSET(s_render_frame_view, frame_camera, 0x80);
CHECK_OFFSET(s_render_frame_view, histogram_range, 0xf4);

/* Builds a single full screen view and renders the interface without player views. */
void __fastcall render_draw_interface_only(void);

/* Draws player views and the interface, or just the interface while waiting for the game to run.
   Waits for vertical blank even when a texture or geometry cache delay prevents presentation. */
void __fastcall render_draw_and_present_frame(void);

#endif
