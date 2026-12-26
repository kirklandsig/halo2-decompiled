/* The callback that supplies the vertices when a full quad on the screen is drawn. */

#ifndef QUAD_VERTEX_COPY_H
#define QUAD_VERTEX_COPY_H

/* Copies the four vertices of a screen quad, 20 bytes each, to where the graphics device reads them. The
   byte count is not used. Always returns true. */
bool __stdcall screen_quad_fill_vertices(void *destination, long byte_count, void const *source);

#endif
