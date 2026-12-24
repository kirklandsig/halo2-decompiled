// @flags /O2 /GL-
// Havok (third-party physics library): a constructor around the object
// whose only field starts cleared.

struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

// Adds nothing to the settings that every shape is built with.
// @retail 0x2df1d0
s_havok_convex_description::s_havok_convex_description()
{
}
