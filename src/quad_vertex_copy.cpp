// @flags /O2 /arch:SSE /Gr
/* The callback that supplies the vertices when a full quad on the screen is drawn. */

#include <string.h>
#include "quad_vertex_copy.h"

// Copies the four vertices of a screen quad, 20 bytes each, to where the graphics device reads them. The
// second parameter is not used. Always returns true.
// @retail 0x52020
bool __stdcall screen_quad_fill_vertices(void *destination, long unknown, void const *source)
{
    memcpy(destination, source, 80);
    return true;
}
