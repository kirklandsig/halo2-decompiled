#ifndef HAVOK_BSP_REFERENCES_H
#define HAVOK_BSP_REFERENCES_H

class c_havok_reference_counted;

extern c_havok_reference_counted *g_havok_bsp_surface_shape;

void havok_bsp_release_references(void);

#endif
