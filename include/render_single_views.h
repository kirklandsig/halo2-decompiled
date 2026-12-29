/* Draws shared menus and overlays across the screen, and scenes inside the rectangles of a menu. */

#ifndef RENDER_SINGLE_VIEWS_H
#define RENDER_SINGLE_VIEWS_H

#include "base_definitions.h"

union vector3f;
union point3f;
struct s_render_frame_view;

/* Draws the cutscene overlay, split-screen dividers and shared windows. Clears to black first unless
   is_interface_view is set. */
void __stdcall render_interface_view(s_render_frame_view const *source);

/* Draws a whole frame that holds only the interface, with the movie behind it when one plays. */
void __stdcall render_interface_frame(s_render_frame_view const *source);

/* Draws a menu scene in the pixel rectangle without requesting a clear. The caller first collects the
   scene's objects and lights and marks the visible parts. The camera angle is the vertical field of view
   in radians. */
void __fastcall render_scene_in_rectangle(
	short left, short top, short right, short bottom, vector3f const *forward, real vertical_fov_radians,
	vector3f const *up, point3f const *position);

#endif
