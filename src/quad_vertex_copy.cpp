// @flags /O2 /arch:SSE /Gr
/* Supplies the four vertices of an interface quad for interface_quad_draw in render_device.cpp. */

#include <string.h>
#include "interface_rectangle.h"
#include "quad_vertex_copy.h"

#define k_screen_quad_vertex_count 4

// Copies the four vertices of a screen quad, 20 bytes each, to where the graphics device reads them. The
// byte count parameter is not used. Always returns true.
// @retail 0x52020
bool __stdcall screen_quad_fill_vertices(void *destination, long byte_count, void const *source)
{
	memcpy(destination, source, k_screen_quad_vertex_count * sizeof(s_interface_quad_vertex));
	return true;
}
