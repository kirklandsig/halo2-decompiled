/* The loaded structure keeps references to its fixed body and to a separate shape for surface searches. */

#ifndef HAVOK_BSP_REFERENCES_H
#define HAVOK_BSP_REFERENCES_H

class c_havok_reference_counted;

/* Null when the level has no surface tree. */
extern c_havok_reference_counted *g_havok_bsp_surface_shape;

/* Drops the optional surface shape and the fixed body, clearing both global pointers. */
void havok_bsp_release_references(void);

#endif
