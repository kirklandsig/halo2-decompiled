/* A collision shape carries a number for the game's own use, its user value. A vehicle, for example,
   numbers its sets of friction spheres with it, from one. In a live shape the value follows the
   eight-byte reference header. In the shape's description, the record that a shape is built from,
   it is the first word and starts at zero. */

#ifndef SHAPE_USER_VALUE_H
#define SHAPE_USER_VALUE_H

enum { k_shape_reference_header_size = 8 };

struct s_physlib_shape_base_type;

/* The start of a live shape, as the functions that read and write descriptions see it. */
struct c_physlib_shape_user_value
{
	char reference_header[k_shape_reference_header_size]; /* table of virtual functions, allocation size and reference count */
	long user_value;

	/* Returns the base descriptor for shape types. It describes only the user value.
	   A type descriptor records the parent type and the size of the creation record. */
	s_physlib_shape_base_type *physlib_shape_get_base_type();

	/* Both copy the user value, from and to the first word of a description. */
	void physlib_shape_set_user_value(long const *value);
	void physlib_shape_get_user_value(long *value) const;
};

#endif
