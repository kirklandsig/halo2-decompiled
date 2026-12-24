// @flags /O2 /Gr
/* SCENARIO_LIGHT_FIXTURES.CPP: scenario placement for light fixtures.
   See docs/scenario_light_fixtures.md for the original-object mapping. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"

struct s_light_fixture_object_view
{
	byte unknown000[0x1cc];
	color3f color;
	real intensity;
	real falloff_angle;
	real cutoff_angle;
};

struct s_light_fixture_header_view
{
	byte unknown00[8];
	s_light_fixture_object_view *object;
};

struct s_scenario_light_fixture_view
{
	byte unknown00[0x3c];
	color3f color;
	real intensity;
	real falloff_angle;
	real cutoff_angle;
};

// Copies the color, intensity and cone angles of a light fixture from its scenario placement.
// @retail 0x11bdc0
void __stdcall light_fixture_place_from_scenario(long object_index, s_scenario_light_fixture_view *placement)
{
	s_light_fixture_object_view *local_d958a2 =
		((s_light_fixture_header_view *)g_object_headers->data)[object_index & 0xffff].object;
	local_d958a2->color = placement->color;
	local_d958a2->intensity = placement->intensity;
	local_d958a2->falloff_angle = placement->falloff_angle;
	local_d958a2->cutoff_angle = placement->cutoff_angle;
}

/* Actual light fixture type definition at 0x4684a0: callbacks through
   placement, then the type list (object, device, light fixture). */
struct s_light_fixture_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	short unknown0c;
	short unknown0e;
	void *unknown10[7];
	void *create;
	void (__stdcall *place)(long, s_scenario_light_fixture_view *);
	void *unknown34[20];
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
struct s_device_type_definition;
extern s_device_type_definition g_object_type_device;
extern s_light_fixture_type_definition_view g_object_type_light_fixture;

s_light_fixture_type_definition_view g_object_type_light_fixture =
{
	"light_fixture", 'lifi', 0x1e4, 0xc8, 0xd0, 0x54,
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	NULL,
	light_fixture_place_from_scenario,
	{ NULL },
	{ &g_object_type_base, &g_object_type_device, &g_object_type_light_fixture }
};
