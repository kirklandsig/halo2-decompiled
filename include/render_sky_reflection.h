/* The reflection of the sky on the water plane: the sky drawn a second time, as a horizontal mirror shows
   it. */

#ifndef RENDER_SKY_REFLECTION_H
#define RENDER_SKY_REFLECTION_H

#include "base_definitions.h"

/* Clears the sky reflection target to the given color and draws the sky into it with the view reflected in the
   plane z = height. Then the camera, the projection and the render target are set back. */
bool __stdcall render_sky_reflection(real height, dword color);

#endif
