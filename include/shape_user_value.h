/* The first word of a collision shape's description holds its user value, initially zero.
   A vehicle, for example, uses the value to number its sets of friction spheres from one. */

#ifndef SHAPE_USER_VALUE_H
#define SHAPE_USER_VALUE_H

enum { k_shape_reference_header_size = 8 };

struct s_havok_shape_base_type;

/* Shape prefix used by the description readers and writers. */
struct c_havok_shape_user_value
{
	char reference_header[k_shape_reference_header_size];
	long user_value;

	/* Returns the shared descriptor for the base shape. */
	s_havok_shape_base_type *havok_shape_get_base_type();
	void havok_shape_set_user_value(long const *value);
	void havok_shape_get_user_value(long *value) const;
};

#endif
