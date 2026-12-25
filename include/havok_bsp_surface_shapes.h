/* The physics shapes of the level's surfaces: the shape of a single surface, the collection of the
   surfaces of a collision BSP, and the collection of the whole level with the searches for the children
   near a box or a sphere. */

#ifndef HAVOK_BSP_SURFACE_SHAPES_H
#define HAVOK_BSP_SURFACE_SHAPES_H

struct s_lookup_source;
struct c_havok_level_tree_shape;
struct c_havok_level_surface_collection;

/* Returns the material of a surface's shape as an index into the materials of the globals tag. */
short *__fastcall havok_surface_get_material_index(const s_lookup_source *source, short *result);

extern short g_havok_default_material_index;
extern c_havok_level_tree_shape *g_havok_bsp_shape_owner;
extern c_havok_level_surface_collection *g_havok_bsp_shape_collection;

#endif
