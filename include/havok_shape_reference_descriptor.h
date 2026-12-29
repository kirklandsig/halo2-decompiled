/* The type descriptor of c_shape_reference, the base of c_havok_tree_shape in havok_tree_shape.h.
   It names the base shape type as its parent and gives the size of the eight-byte description
   that holds the user value and the retained child collection. */

#ifndef HAVOK_SHAPE_REFERENCE_DESCRIPTOR_H
#define HAVOK_SHAPE_REFERENCE_DESCRIPTOR_H

struct s_havok_shape_reference_type;

extern s_havok_shape_reference_type g_havok_shape_reference_type;

#endif
