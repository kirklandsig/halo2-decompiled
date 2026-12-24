// @flags /O2 /GL-
// Havok (third-party physics library): a constructor that starts its second
// field at the global default of 0.05.

struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

// the default 0.05 the constructor below copies
float g_havok_default_convex_radius = 0.05f;

struct s_havok_radius_description : s_havok_convex_description
{
	float field_4;

	s_havok_radius_description();
};

// Adds a radius to the settings that a shape is built with.
// @retail 0x2df1a0
s_havok_radius_description::s_havok_radius_description()
{
	field_4 = g_havok_default_convex_radius;
}
