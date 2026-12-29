/* The type descriptor of c_shape_reference, the base of c_physlib_tree_shape in physlib_tree_shape.h.
   It names the base shape type as its parent and gives the size of the eight-byte description
   that holds the user value and the retained child collection. */

#ifndef PHYSLIB_SHAPE_REFERENCE_DESCRIPTOR_H
#define PHYSLIB_SHAPE_REFERENCE_DESCRIPTOR_H

struct s_physlib_shape_reference_type;

extern s_physlib_shape_reference_type g_physlib_shape_reference_type;

#endif
