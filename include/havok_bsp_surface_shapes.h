/* The level collision shape and the material a contact finds on a surface. */

#ifndef HAVOK_BSP_SURFACE_SHAPES_H
#define HAVOK_BSP_SURFACE_SHAPES_H

struct s_lookup_source;
struct c_havok_level_tree_shape;
struct c_havok_level_surface_collection;

/* Used when neither the source tag nor the level supplies a material. */
extern short g_havok_default_material_index;

/* The tree and its collection clear these pointers on destruction. */
extern c_havok_level_tree_shape *g_havok_bsp_shape_owner;
extern c_havok_level_surface_collection *g_havok_bsp_shape_collection;

/* Writes the material index from the source tag, or from the level if there is no tag.
   With neither index, writes the default material. Returns result. */
short *__fastcall havok_surface_get_material_index(const s_lookup_source *source, short *result);

#endif
