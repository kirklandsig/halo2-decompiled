// @flags /O2 /Gr
/* UNKNOWN_11BDC0.CPP: scenario placement for light fixtures.
   See docs/unknown_11bdc0.md for the original-object mapping. */

#include "unknown_11c920.h"
#include "globals.h"
#include "data_array.h"
#include "unknown_0259d0.h"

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
void __stdcall function_11bdc0(long object_index, s_scenario_light_fixture_view *placement)
{
	s_light_fixture_object_view *local_d958a2 =
		((s_light_fixture_header_view *)g_4e0300->data)[object_index & 0xffff].object;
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

struct s_object_type_definition_0bb760;
extern s_object_type_definition_0bb760 g_4678e8;
struct s_device_type_definition;
extern s_device_type_definition g_468248;
extern s_light_fixture_type_definition_view g_4684a0;

s_light_fixture_type_definition_view g_4684a0 =
{
	"light_fixture", 'lifi', 0x1e4, 0xc8, 0xd0, 0x54,
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	NULL,
	function_11bdc0,
	{ NULL },
	{ &g_4678e8, &g_468248, &g_4684a0 }
};
