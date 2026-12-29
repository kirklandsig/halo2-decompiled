// Compares the projection constants for the two named light modes and for modes 0 and 3.
// The console measures depth from the light for every mode except depth from the near plane.
// For those modes the test uses the result for depth from the light as the expected answer.
// For depth from the near plane it compares the two builds alone.
// @part a agree: a light's view, the two modes that the source names
// @part b differ: a light's view, any other mode

#include "../../../src/rendering/light_projection_constants.cpp"
#include "numbers.h"

s_render_view_storage g_render_view_storage;
static vector3f port_zero;
vector3f *g_real_math_zero_vector3d = &port_zero;

/* Ignore the report when an unnamed mode reaches __assume(0). */
extern "C" void __cdecl port_assume_reached(char const *, int, char const *) {}

struct s_port_view
{
	s_light_projection_constants result;
	vector4f unshifted_u, unshifted_v;
	long halving_count;
};

static void port_view(s_port_view *out, s_light_shape_view *source, s_light_frame_view *light_frame, short view_mode,
	vector3f const *primary, vector3f const *secondary)
{
	s_light_projection_definition flags = { 0 };

	memset(out, 0, sizeof(*out));
	flags.projection_mode = view_mode;
	port_dirty((long)port_step());
	light_build_projection_constants(source, &out->result, light_frame, &flags, primary, secondary, 1.5f,
		&out->halving_count, &out->unshifted_u, &out->unshifted_v);
}

/* Draw one value per real, in memory order, including any unused fields. */
static void port_fill_reals(real *values, unsigned int count, real low, real high)
{
	for (unsigned int i = 0; i < count; i++)
		values[i] = port_between(low, high);
}

static void port_test(void)
{
	static short const modes[] = { 0, _light_depth_from_near_plane, _light_depth_from_light, 3 };
	for (int i = 0; i < 4000; i++)
	{
		s_light_shape_view source;
		s_light_frame_view light_frame;
		vector3f colour[2];
		s_port_view view, from_light;
		short const mode = modes[i % NUMBEROF(modes)];
		bool const widening = (i / NUMBEROF(modes)) % 2 != 0;

		port_fill_reals((real *)&source, sizeof(source) / sizeof(real), 0.5f, 4.0f);
		port_fill_reals((real *)&light_frame, sizeof(light_frame) / sizeof(real), -1.0f, 1.0f);
		port_fill_reals((real *)colour, sizeof(colour) / (sizeof(real)), 0.0f, 2.0f);
		source.kind = mode == _light_depth_from_near_plane || widening ? _light_kind_widening : _light_kind_sphere;

		port_view(&view, &source, &light_frame, mode, &colour[0], &colour[1]);
		port_view(&from_light, &source, &light_frame, _light_depth_from_light, &colour[0], &colour[1]);

		for (unsigned int j = 0; j < sizeof(view) / sizeof(long); j++)
			port_put(mode == _light_depth_from_near_plane || mode == _light_depth_from_light ? 'a' : 'b',
				mode != _light_depth_from_near_plane, ((long *)&from_light)[j], ((long *)&view)[j]);
	}
}
