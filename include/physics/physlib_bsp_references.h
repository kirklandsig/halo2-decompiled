/* The loaded structure keeps references to its fixed body and to a separate shape for surface searches. */

#ifndef PHYSLIB_BSP_REFERENCES_H
#define PHYSLIB_BSP_REFERENCES_H

class c_physlib_reference_counted;

/* Blasts search this tree for breakable surfaces within their radius. Null if the level has no such tree. */
extern c_physlib_reference_counted *g_physlib_bsp_surface_shape;

/* Releases the references to the optional surface shape and the fixed body and clears both pointers.
   game_state_module_callbacks.h declares the body pointer g_physlib_bsp_rigid_body. */
void physlib_bsp_release_references(void);

#endif
