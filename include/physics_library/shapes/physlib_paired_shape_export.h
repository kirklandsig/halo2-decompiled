/* Declares the description record and export functions for a paired collision shape.
   The first child supplies the bounds and screens contacts and casts for the second child,
   which also handles ray queries directly. */

#ifndef PHYSLIB_PAIRED_SHAPE_EXPORT_H
#define PHYSLIB_PAIRED_SHAPE_EXPORT_H

#include "shape_user_value.h"

/* The record that a paired shape is built from. */
struct s_physlib_paired_shape_description
{
	long user_value; /* A number for the game's own use (shape_user_value.h). */
	long bounding_shape; /* Address of the first child, which supplies the bounds. */
	long child; /* Address of the second child, which takes the contacts, casts and rays. */
};

/* The live shape, c_pair_shape in paired_shape.h, as the export reads it. */
class c_physlib_paired_shape_source
{
public:
	c_physlib_shape_user_value shape_header; // Reference header followed by the user value.
	long bounding_shape;
	long child;

	/* Copies the user value and both child addresses into the description. */
	void physlib_paired_shape_export_description(s_physlib_paired_shape_description *out) const;
};

/* The paired shape's type descriptor calls this wrapper. It forwards to
   physlib_paired_shape_export_description without taking references to either child. */
void __cdecl physlib_paired_shape_get_description(
	c_physlib_paired_shape_source const *object, s_physlib_paired_shape_description *out);

#endif
