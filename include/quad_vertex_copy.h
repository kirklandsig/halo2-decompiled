/* The callback that copies an interface quad's four s_interface_quad_vertex records into the push buffer. */

#ifndef QUAD_VERTEX_COPY_H
#define QUAD_VERTEX_COPY_H

/* Copies the four vertices of a screen quad, 20 bytes each, to where the graphics device reads them. The
   byte count is not used. Always returns true. */
bool __stdcall screen_quad_fill_vertices(void *destination, long byte_count, void const *source);

#endif
