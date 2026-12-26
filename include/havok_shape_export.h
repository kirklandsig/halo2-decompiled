#ifndef HAVOK_SHAPE_EXPORT_H
#define HAVOK_SHAPE_EXPORT_H

/* The word after the user value holds the radius bits for a rounded shape or the child
   pointer for a wrapper or tree. Export copies it unchanged. */
struct s_havok_shape_export_values
{
	long user_value;
	long radius_or_child;
};

class c_havok_shape_export_view
{
public:
	char field_0[0xc];
	long radius_or_child;

	void havok_shape_export_common_fields(s_havok_shape_export_values *out) const;
};

#endif
