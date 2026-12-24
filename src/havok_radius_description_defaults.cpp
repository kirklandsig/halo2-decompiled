// @flags /O2 /GL-
// Convex shape descriptions take their initial radius from a shared default of 0.05.

struct s_havok_shape_description
{
	long field_0;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

float g_havok_default_convex_radius = 0.05f;

struct s_havok_radius_description : s_havok_convex_description
{
	float radius;

	s_havok_radius_description();
};

// @retail 0x2df1a0
s_havok_radius_description::s_havok_radius_description()
{
	radius = g_havok_default_convex_radius;
}
