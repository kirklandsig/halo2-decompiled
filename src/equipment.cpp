// @flags /O2 /arch:SSE /Gr
/* Equipment, one of the kinds of items: its object type, its placement from the scenario and its pickup
   sounds. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "layout_checks.h"
#include "equipment.h"
#include "object_attachment.h"
#include "sound_play_requests.h"
#include "object_base_type.h"
#include "tag_groups.h"
#include "object_memory_and_update.h"
#include "items.h"

enum
{
	k_scenario_equipment_placements_offset = 0x80,
	k_scenario_equipment_palette_offset = 0x88
};

#define k_object_cannot_be_garbage_flag 0x8000
#define k_equipment_placement_lift_height 0.05f

/* the fields of an equipment object that this file uses; height is the z of its position */
struct s_equipment_object_view
{
	long definition_index;
	dword object_flag_bits;
	byte unknown08[0x6c - 0x08];
	real height;
	byte unknown70[0x12c - 0x70];
	struct
	{
		word : 7;
		word does_not_accelerate : 1;
	} item_flags;
	byte unknown12e[0x184 - 0x12e];
};
CHECK_SIZE(s_equipment_object_view, 0x184);
CHECK_OFFSET(s_equipment_object_view, item_flags, 0x12c);

struct s_equipment_header_view
{
	byte unknown00[8];
	s_equipment_object_view *object;
};

struct s_scenario_equipment_view
{
	byte unknown00[0x34];
	struct
	{
		dword created_at_rest : 1;
		dword : 1;
		dword does_accelerate : 1;
		dword : 29;
	} flags;
};

struct s_equipment_definition_view
{
	byte unknown00[0x138];
	long pickup_sound_index;
};

#define EQUIPMENT_GET(index) (((s_equipment_header_view *)g_object_headers->data)[(index) & 0xffff].object)
#define EQUIPMENT_DEFINITION_GET(index) ((s_equipment_definition_view *)g_tag_instances[(index) & 0xffff].bytes)

// Placement exempts equipment from garbage collection and disables its shadow. Unless does_accelerate
// is set, it ignores impulses until pickup. Equipment placed awake starts 0.05 world units higher.
// @retail 0xf8090
void __stdcall equipment_apply_scenario_placement(long equipment_index, s_scenario_equipment_view *placement)
{
	s_equipment_object_view *equipment = EQUIPMENT_GET(equipment_index);

	object_set_physics_at_rest(equipment_index, TEST_FIELD_BIT(placement->flags.created_at_rest));
	dword *flags = &equipment->object_flag_bits;
	*flags |= k_object_cannot_be_garbage_flag;
	equipment->object_flag_bits |= k_object_shadow_disabled;
	bool does_not_accelerate = !placement->flags.does_accelerate;
	if (does_not_accelerate)
		equipment->item_flags.does_not_accelerate = true;
	else
		equipment->item_flags.does_not_accelerate = false;

	if (!TEST_FIELD_BIT(placement->flags.created_at_rest))
		equipment->height += k_equipment_placement_lift_height;
}

// Plays the pickup sound of an equipment object, if its tag has one.
// @retail 0xf8110
void equipment_play_object_pickup_sound(long equipment_index)
{
	s_equipment_object_view *equipment = EQUIPMENT_GET(equipment_index);
	s_equipment_definition_view *definition = EQUIPMENT_DEFINITION_GET(equipment->definition_index);

	if (definition->pickup_sound_index != NONE)
		sound_play_nonspatial(1.0f, definition->pickup_sound_index);
}

// Plays the pickup sound of an equipment tag, if it has one.
// @retail 0xf8160
void equipment_play_tag_pickup_sound(long equipment_definition_index)
{
	s_equipment_definition_view *definition = EQUIPMENT_DEFINITION_GET(equipment_definition_index);

	if (definition->pickup_sound_index != NONE)
		sound_play_nonspatial(1.0f, definition->pickup_sound_index);
}

/* The object type definition of equipment: the size of its datum in bytes, its callbacks, of which only the
   placement from the scenario is set, and the types it consists of: object, item and equipment. */
struct s_equipment_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *unknown10[8];
	void (__stdcall *place)(long, s_scenario_equipment_view *);
	void *unknown34[20];
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

s_equipment_type_definition_view g_object_type_equipment =
{
	"equipment", _tag_code_equipment, sizeof(s_equipment_object_view),
	k_scenario_equipment_placements_offset, k_scenario_equipment_palette_offset,
	sizeof(s_scenario_equipment_view),
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	equipment_apply_scenario_placement,
	{ NULL },
	{ &g_object_type_base, &g_object_type_item, &g_object_type_equipment }
};
