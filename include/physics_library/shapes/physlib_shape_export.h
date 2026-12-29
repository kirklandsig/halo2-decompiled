/* Export copies a live shape's user value and the next word into its creation settings. */

#ifndef PHYSLIB_SHAPE_EXPORT_H
#define PHYSLIB_SHAPE_EXPORT_H

#include "shape_user_value.h"

/* The word after the user value holds the radius of a rounded shape or the child of a wrapper or
   tree. Export copies it as a word without converting it. For a sphere these are the two fields of
   s_physlib_radius_description. */
struct s_physlib_shape_export_values
{
	long user_value;
	union
	{
		long radius_or_child;
		float radius;
		void *child;
	};
};

class c_physlib_shape_export_view
{
public:
	char reference_header[k_shape_reference_header_size];
	long user_value;
	union
	{
		long radius_or_child;
		float radius;
		void *child;
	};

	void physlib_shape_export_common_fields(s_physlib_shape_export_values *out) const;
};

#endif
