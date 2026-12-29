// @flags /O2 /Gr
/* The light fixture placement callback applies the scenario's color, intensity and cone angles to the
   new fixture. */

#include <stddef.h>
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "scenario_light_fixtures.h"
#include "object_base_type.h"
#include "object_dispatch.h"
#include "devices.h"

enum
{
	_tag_code_light_fixture = 'lifi',
	k_scenario_light_fixture_placements_offset = 0xc8,
	k_scenario_light_fixture_palette_offset = 0xd0
};

// The first 0x1cc bytes hold the common device data (s_device in devices.cpp).
struct s_light_fixture_object_view
{
	byte unknown000[0x1cc];
	color3f color;
	real intensity;
	real falloff_angle;
	real cutoff_angle;
};
CHECK_OFFSET(s_light_fixture_object_view, color, 0x1cc);
CHECK_SIZE(s_light_fixture_object_view, 0x1e4);

struct s_scenario_light_fixture_view
{
	byte unknown00[0x3c];
	color3f color;
	real intensity;
	real falloff_angle;
	real cutoff_angle;
};
CHECK_OFFSET(s_scenario_light_fixture_view, color, 0x3c);
CHECK_SIZE(s_scenario_light_fixture_view, 0x54);

// @retail 0x11bdc0
void __stdcall light_fixture_place_from_scenario(long object_index, s_scenario_light_fixture_view *placement)
{
	s_light_fixture_object_view *fixture = (s_light_fixture_object_view *)OBJECT_DATUM_AT(object_index);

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
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *callbacks_before_create[(offsetof(s_object_type_definition, create) -
		offsetof(s_object_type_definition, initialize)) / sizeof(void *)];
	void *create;
	void (__stdcall *place)(long, s_scenario_light_fixture_view *);
	void *callbacks_after_place[(offsetof(s_object_type_definition, type_hierarchy) -
		offsetof(s_object_type_definition, place)) / sizeof(void *) - 1];
	void *type_hierarchy[k_object_type_hierarchy_size];
	s_object_type_definition *next;
};
CHECK_SIZE(s_light_fixture_type_definition_view, sizeof(s_object_type_definition));
CHECK_OFFSET(s_light_fixture_type_definition_view, place, offsetof(s_object_type_definition, place));
CHECK_OFFSET(s_light_fixture_type_definition_view, type_hierarchy, offsetof(s_object_type_definition, type_hierarchy));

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
