// @flags /O2 /arch:SSE /Gr
/* Equipment, one of the kinds of items: its object type, its placement from the scenario and its pickup
   sounds. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "layout_checks.h"
#include "equipment.h"
#include "object_datum.h"
#include "object_attachment.h"
#include "sound_play_requests.h"
#include "object_base_type.h"
#include "tag_groups.h"
#include "object_memory_and_update.h"
#include "items.h"

/* A bit of object_flags that keeps an object off the garbage list, whose members cleanup can delete. */
#define k_object_cannot_be_garbage_flag 0x8000
#define k_equipment_placement_lift_height 0.05f

/* Equipment carries the item flags immediately after the common object data. */
struct s_equipment_object_view
{
	s_object_common_datum object;
	struct
	{
		word : 7;
		word ignores_impulses : 1;
	} item_flags;
	byte unknown12e[0x184 - 0x12e];
};
CHECK_SIZE(s_equipment_object_view, 0x184);
CHECK_OFFSET(s_equipment_object_view, item_flags, 0x12c);

/* The placement of equipment in the scenario. */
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

/* The object includes the item flags. Its tag supplies the pickup sound. */
#define EQUIPMENT_GET(index) ((s_equipment_object_view *)OBJECT_DATUM_AT(index))
#define EQUIPMENT_DEFINITION_GET(index) ((s_pickup_equipment_tag *)g_tag_instances[(index) & k_tag_index_mask].bytes)

// Applies the scenario's placement flags to equipment. Placed equipment casts no shadow and is exempt
// from garbage collection. Unless does_accelerate is set, it ignores impulses until pickup.
// Equipment placed awake starts slightly higher.
// @retail 0xf8090
void __stdcall equipment_apply_scenario_placement(long equipment_index, s_scenario_equipment_view *placement)
{
	s_equipment_object_view *equipment = EQUIPMENT_GET(equipment_index);

	object_set_physics_at_rest(equipment_index, TEST_FIELD_BIT(placement->flags.created_at_rest));
	dword *flags = &equipment->object.object_flags;
	*flags |= k_object_cannot_be_garbage_flag;
	equipment->object.object_flags |= k_object_shadow_disabled;
	bool ignores_impulses = !placement->flags.does_accelerate;
	if (ignores_impulses)
		equipment->item_flags.ignores_impulses = true;
	else
		equipment->item_flags.ignores_impulses = false;

	if (!TEST_FIELD_BIT(placement->flags.created_at_rest))
		equipment->object.position.z += k_equipment_placement_lift_height;
}

// Plays the pickup sound of an equipment object, if its tag has one.
// @retail 0xf8110
void equipment_play_object_pickup_sound(long equipment_index)
{
	s_equipment_object_view *equipment = EQUIPMENT_GET(equipment_index);
	s_pickup_equipment_tag *definition = EQUIPMENT_DEFINITION_GET(equipment->object.definition_index);

	if (definition->pickup_sound_index != NONE)
		sound_play_nonspatial(1.0f, definition->pickup_sound_index);
}

// Plays the pickup sound of an equipment tag, if it has one.
// @retail 0xf8160
void equipment_play_tag_pickup_sound(long equipment_definition_index)
{
	s_pickup_equipment_tag *definition = EQUIPMENT_DEFINITION_GET(equipment_definition_index);

	if (definition->pickup_sound_index != NONE)
		sound_play_nonspatial(1.0f, definition->pickup_sound_index);
}

/* What the object system knows of equipment: its data size, its place in the scenario and its callbacks. This is
   s_object_type_definition (object_dispatch.h) with a typed place callback. The other callbacks named there are
   null here, since those of the base object and of the item also run for equipment. type_hierarchy lists these
   types. */
struct s_equipment_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *callbacks_before_place[8];
	void (__stdcall *place)(long, s_scenario_equipment_view *);
	void *callbacks_after_place[20];
	void *type_hierarchy[3];
	byte remaining_hierarchy_and_next[0xc8 - 0x90];  /* 13 empty places of type_hierarchy, then next */
};
CHECK_SIZE(s_equipment_type_definition_view, 0xc8);
CHECK_OFFSET(s_equipment_type_definition_view, place, 0x30);
CHECK_OFFSET(s_equipment_type_definition_view, type_hierarchy, 0x84);

s_equipment_type_definition_view g_object_type_equipment =
{
	"equipment", _tag_code_equipment, sizeof(s_equipment_object_view),
	offsetof(s_loaded_scenario, equipment_placement_count), offsetof(s_loaded_scenario, equipment_palette_count),
	sizeof(s_scenario_equipment_view),
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	equipment_apply_scenario_placement,
	{ NULL },
	{ &g_object_type_base, &g_object_type_item, &g_object_type_equipment }
};
