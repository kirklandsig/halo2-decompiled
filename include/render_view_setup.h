/* The same view setup serves the full-screen interface and each player in split screen. */

#ifndef RENDER_VIEW_SETUP_H
#define RENDER_VIEW_SETUP_H

struct s_render_view_setup;
struct s_render_camera_source;

/* Sets the drawing and visibility cameras and the bounds of an s_render_frame_view. For a player, source
   supplies the observer's camera settings (s_view_setup in camera_observer_motion.h).
   Player views are numbered from zero across
   the chosen e_split_screen_layout, even when player slots have gaps. view_count counts player views only.
   The interface uses NONE for both indices, zero for view_count, a null source and the full display and safe area. */
void __fastcall render_view_initialize(
	long for_interface, long view_number, long player_slot, s_render_view_setup *view, long view_count,
	long layout, s_render_camera_source const *source);

#endif
