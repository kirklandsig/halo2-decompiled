/* The level collision shape and the material a contact finds on a surface. */

#ifndef HAVOK_BSP_SURFACE_SHAPES_H
#define HAVOK_BSP_SURFACE_SHAPES_H

struct s_lookup_source;
struct c_havok_level_tree_shape;
struct c_havok_level_surface_collection;

/* Used when both the surface's tag index and its material index are NONE. */
extern short g_havok_default_material_index;

/* The tree and its collection clear these pointers on destruction. */
extern c_havok_level_tree_shape *g_havok_bsp_shape_owner;
extern c_havok_level_surface_collection *g_havok_bsp_shape_collection;

/* Converts the surface's material to an index in the globals tag. A tag index selects the model's
   material table. Otherwise the structure BSP supplies the material, or the default applies if
   the material index is NONE. Writes the index to result and returns result. */
short *__fastcall havok_surface_get_material_index(const s_lookup_source *source, short *result);

#endif
