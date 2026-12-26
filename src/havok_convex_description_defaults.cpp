// @flags /O2 /GL-
// Convex shapes inherit the base shape description's default user value of zero.

struct s_havok_shape_description
{
	long user_value;

	s_havok_shape_description();
};

struct s_havok_convex_description : s_havok_shape_description
{
	s_havok_convex_description();
};

// @retail 0x2df1d0
s_havok_convex_description::s_havok_convex_description()
{
}
