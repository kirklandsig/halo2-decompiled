// port/compat/two_forms/light_view.cpp: a light's view, light_build_projection_constants.
// @part a agree: a light's view, the two modes that the source names
// @part b differ: a light's view, any other mode

#include "../../../src/contrail_rendering.cpp"
#include "numbers.h"

s_render_view_storage g_render_view_storage;
static vector3f port_zero;
vector3f *g_real_math_zero_vector3d = &port_zero;

/* a switch's default: the port reports the place and goes on */
extern "C" void __cdecl port_assume_reached(char const *, int, char const *) {}

struct s_port_view
{
	s_light_projection_constants result;
	vector4f old20, old30;
	long mode;
};

static void port_view(s_port_view *out, s_light_shape_view *source, s_light_frame_view *camera, short view_mode,
	vector3f const *a, vector3f const *b)
{
	s_light_projection_definition flags = { 0 };

	memset(out, 0, sizeof(*out));
	flags.projection_mode = view_mode;
	port_dirty((long)port_step());
	light_build_projection_constants(source, &out->result, camera, &flags, a, b, 1.5f, &out->mode, &out->old20, &out->old30);
}

static void port_test(void)
{
	for (int i = 0; i < 4000; i++)
	{
		s_light_shape_view source;
		s_light_frame_view camera;
		vector3f colour[2];
		s_port_view view, second;
		short mode = (short)(i & 3);

		for (unsigned int j = 0; j < sizeof(source) / 4; j++)
			((real *)&source)[j] = port_between(0.5f, 4.0f);
		for (unsigned int j = 0; j < sizeof(camera) / 4; j++)
			((real *)&camera)[j] = port_between(-1.0f, 1.0f);
		for (int j = 0; j < 6; j++)
			((real *)colour)[j] = port_between(0.0f, 2.0f);
		source.kind = mode == 1 ? 2 : i & 4 ? 2 : 0; /* mode 1 is for the second shape alone */
		port_view(&view, &source, &camera, mode, &colour[0], &colour[1]);
		port_view(&second, &source, &camera, 2, &colour[0], &colour[1]);
		/* the console tests for mode 1 alone: any other gives what mode 2 gives */
		for (unsigned int j = 0; j < sizeof(view) / 4; j++)
			port_put(mode == 1 || mode == 2 ? 'a' : 'b', mode != 1, ((long *)&second)[j], ((long *)&view)[j]);
	}
}
