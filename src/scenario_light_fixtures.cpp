// @flags /O2 /Gr
/* The light fixture placement callback applies the scenario's color, intensity and cone angles to the
   new fixture. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "scenario_light_fixtures.h"
#include "object_base_type.h"
#include "devices.h"

enum
{
	_tag_code_light_fixture = 'lifi',
	k_scenario_light_fixture_placements_offset = 0xc8,
	k_scenario_light_fixture_palette_offset = 0xd0
};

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

// @retail 0x11bdc0
void __stdcall light_fixture_place_from_scenario(long object_index, s_scenario_light_fixture_view *placement)
{
	s_light_fixture_object_view *fixture =
		((s_light_fixture_header_view *)g_object_headers->data)[object_index & 0xffff].object;
	fixture->color = placement->color;
	fixture->intensity = placement->intensity;
	fixture->falloff_angle = placement->falloff_angle;
	fixture->cutoff_angle = placement->cutoff_angle;
}

/* Light fixtures inherit the object and device callbacks. */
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

s_light_fixture_type_definition_view g_object_type_light_fixture =
{
	"light_fixture",
	_tag_code_light_fixture,
	sizeof(s_light_fixture_object_view),
	k_scenario_light_fixture_placements_offset,
	k_scenario_light_fixture_palette_offset,
	sizeof(s_scenario_light_fixture_view),
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	NULL,
	light_fixture_place_from_scenario,
	{ NULL },
	{ &g_object_type_base, &g_object_type_device, &g_object_type_light_fixture }
};
