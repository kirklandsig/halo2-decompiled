// @flags /O2 /arch:SSE /Gr
#include <string.h>

// Copies the four 20-byte vertices of a screen quad into the draw buffer.
// @retail 0x52020
bool __stdcall screen_quad_fill_vertices(void *destination, long unknown, void const *source)
{
    memcpy(destination, source, 80);
    return true;
}
