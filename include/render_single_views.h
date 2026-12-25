/* Draws what is not a player's view of the world: the interface that covers the whole screen, frames that
   hold only the interface or a single color, and the scenes with models that menus show in a rectangle. */

#ifndef RENDER_SINGLE_VIEWS_H
#define RENDER_SINGLE_VIEWS_H

#include "base_definitions.h"

union vector3f;
union point3f;

/* Draws the interface that covers the whole screen over the players' views: the cutscene overlay, the
   lines between split screens and the windows. */
void __stdcall render_interface_view(byte const *source);

/* Draws a whole frame that holds only the interface, with the movie behind it when one plays. The source
   is laid out as for render_interface_view. */
void __stdcall render_interface_frame(byte const *source);

/* Draws the scene from a given camera into a rectangle of the screen, for models shown in the interface. */
void __fastcall render_scene_in_rectangle(
	short left, short top, short right, short bottom, vector3f const *up, real angle,
	vector3f const *forward, point3f const *position);

#endif
