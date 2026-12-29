/* The level collision shape and the material a contact finds on a surface. */

#ifndef PHYSLIB_BSP_SURFACE_SHAPES_H
#define PHYSLIB_BSP_SURFACE_SHAPES_H

struct s_surface_material_view;
struct c_physlib_level_tree_shape;
struct c_physlib_level_surface_collection;

/* Index of the default material in the globals tag. Contacts use it when no other material applies.
   A surface uses it when both its model tag index and its material index are NONE. */
extern short g_physlib_default_material_index;

/* The physics shape of the loaded level: the tree that searches it and the collection that builds its
   children. Neither pointer holds a reference. The tree and its collection clear these pointers on
   destruction. */
extern c_physlib_level_tree_shape *g_physlib_bsp_shape_owner;
extern c_physlib_level_surface_collection *g_physlib_bsp_shape_collection;

/* Converts the surface's material to an index in the globals tag. A tag index selects the model's
   material table. Otherwise the structure BSP supplies the material, or the default applies if
   the material index is NONE. Writes the index to result and returns result.
   surface must be the shape of a collision surface (type _physlib_shape_type_surface). */
short *__fastcall physlib_surface_get_material_index(const s_surface_material_view *surface, short *result);

#endif
