// @flags /O2 /Ob1 /Gr /GL-
// Holds the level's optional breakable-surface tree and releases it along with the level's fixed body.
// physlib_bsp_create_structure_shapes builds both.

#include "base_definitions.h"
#include "globals.h"
#include "physlib_reference.h"
#include "game_state_module_callbacks.h"
#include "physlib_bsp_references.h"

// Separate, optional tree used to find breakable surfaces, or null if the level has none.
c_physlib_reference_counted *g_physlib_bsp_surface_shape;

/* Drops the references to the breakable-surface tree, if there is one, and to the level's fixed body, and
   clears both global pointers. */
// @retail 0x1c2890
void physlib_bsp_release_references(void)
{
	c_physlib_reference_counted *shape = g_physlib_bsp_surface_shape;
	if (shape)
	{
		physlib_reference_remove(shape);
		g_physlib_bsp_surface_shape = NULL;
	}
	physlib_reference_remove((c_physlib_reference_counted *)g_physlib_bsp_rigid_body);
	g_physlib_bsp_rigid_body = NULL;
}
