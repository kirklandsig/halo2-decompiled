// @flags /O2 /Ob1 /arch:SSE /Gr
/* Controls, the devices that a unit switches by touch: a toggle switch, an on button, an off button and a
   call button, which asks for a set value. A control asks its position group to change the target
   shared by all devices that follow it.
   Placement supplies flags and a HUD prompt override. Nothing reads the override after placement.
   The prompt always comes from the control's definition. */

#include "base_definitions.h"
#include "globals.h"
#include "tag_links.h"
#include "object_datum.h"
#include "device_control.h"
#include "devices.h"
#include "object_base_type.h"

enum e_control_type
{
	_control_toggle_switch,
	_control_on_button,
	_control_off_button,
	_control_call_button
};

enum e_control_trigger
{
	_control_trigger_touch = 0
};

enum
{
	_tag_code_control = 'ctrl'
};

#define k_scenario_control_usable_from_both_sides_flag 1
// Placement bit 4 becomes bit 1 on the live control. Its later effect is unknown.
#define k_scenario_control_copied_to_live_flag 0x10
#define k_control_copied_from_placement_flag 2
// A group value above this counts as on.
#define k_control_on_threshold 0.5f

/* The object of a control: the common device data (s_device in devices.cpp), then its own flags and text override. */
struct s_control_object_view
{
	long definition_index;
	byte unknown004[0x13c - 4];
	long position_group_index;
	byte unknown140[0x1cc - 0x140];
	dword flags;
	short hud_override_index; /* the text override, counted from 0, or NONE */
};
CHECK_OFFSET(s_control_object_view, position_group_index, 0x13c);

/* The placement of a control in the scenario. */
struct s_scenario_control_view
{
	byte unknown00[0x3c];
	dword flags;
	short hud_override_string_list_index; /* the text override, counted from 1, or 0 for none */
};

/* The control's tag. The value is what a call button asks for. The effects can also be sounds. */
struct s_control_definition_view
{
	byte unknown000[0x11c];
	short type; /* e_control_type */
	short trigger; /* e_control_trigger */
	real call_value;
	long prompt_string_id;
	byte unknown128[4];
	long on_effect_index;
	byte unknown130[4];
	long off_effect_index;
	byte unknown138[4];
	long deny_effect_index;
};

#define CONTROL_DEFINITION_GET(index) ((s_control_definition_view *)g_tag_instances[(index) & k_tag_index_mask].bytes)

PRIVATE void control_activate(long control_index);

// Copies the flags and the text override of a control from its scenario placement, which counts the override
// from 1, with 0 for none.
// @retail 0x11b980
void __stdcall control_place_from_scenario(long control_index, s_scenario_control_view *placement)
{
	s_control_object_view *control = (s_control_object_view *)OBJECT_DATUM_AT(control_index);

	if (placement->flags & k_scenario_control_usable_from_both_sides_flag)
		control->flags |= k_control_usable_from_both_sides_flag;
	if (placement->flags & k_scenario_control_copied_to_live_flag)
		control->flags |= k_control_copied_from_placement_flag;
	control->hud_override_index = placement->hud_override_string_list_index - 1;
}

// Switches a control when a unit uses it, if its definition is triggered by touch.
// @retail 0x11b9d0
void control_touched_by_unit(long control_index, long unit_index)
{
	s_control_object_view *control = (s_control_object_view *)OBJECT_DATUM_AT(control_index);
	s_control_definition_view *definition = CONTROL_DEFINITION_GET(control->definition_index);

	if (definition->trigger == _control_trigger_touch)
		control_activate(control_index);
}

// Returns the prompt's string ID from the definition without consulting the placement override.
// @retail 0x11ba10
long control_get_prompt_text(long control_index)
{
	s_control_object_view *control = (s_control_object_view *)OBJECT_DATUM_AT(control_index);
	s_control_definition_view *definition = CONTROL_DEFINITION_GET(control->definition_index);
	return definition->prompt_string_id;
}

// Requests the position group value for this control type and plays the on, off or denied effect.
// A toggle tests the group's target even while the device is moving. An unchanged target or a group
// that has used its single change triggers the denied effect.
// @retail 0x11ba50
PRIVATE void control_activate(long control_index)
{
	s_control_object_view *control = (s_control_object_view *)OBJECT_DATUM_AT(control_index);
	s_control_definition_view *definition = CONTROL_DEFINITION_GET(control->definition_index);

	if (control->position_group_index != NONE)
	{
		s_device_group *group = DEVICE_GROUP_GET(control->position_group_index);
		real desired_value;

		switch (definition->type)
		{
		case _control_toggle_switch:
			desired_value = group->value > k_control_on_threshold ? 0.0f : 1.0f;
			break;
		case _control_on_button:
			desired_value = 1.0f;
			break;
		case _control_off_button:
			desired_value = 0.0f;
			break;
		case _control_call_button:
			desired_value = definition->call_value;
			break;
		default:
			__assume(0);
		}

		if (device_group_request_value(control->position_group_index, desired_value))
			device_play_effect(control_index, desired_value > k_control_on_threshold ?
				definition->on_effect_index : definition->off_effect_index);
		else
			device_play_effect(control_index, definition->deny_effect_index);
	}
}

// What the object system knows of controls: their data size, their place in the scenario and their callbacks. This is
// s_object_type_definition (object_dispatch.h) with a typed place callback. The other callbacks named there are null
// here, since those of the base object and of the device also run for a control. type_hierarchy lists these types.
struct s_control_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *callbacks_before_place[8];
	void (__stdcall *place)(long, s_scenario_control_view *);
	void *callbacks_after_place[20];
	void *type_hierarchy[3];
	byte remaining_hierarchy_and_next[0xc8 - 0x90];  /* 13 empty places of type_hierarchy, then next */
};
CHECK_SIZE(s_control_type_definition_view, 0xc8);
CHECK_OFFSET(s_control_type_definition_view, place, 0x30);
CHECK_OFFSET(s_control_type_definition_view, type_hierarchy, 0x84);

s_control_type_definition_view g_object_type_control =
{
	"control", _tag_code_control, sizeof(s_control_object_view),
	offsetof(s_loaded_scenario, control_placement_count), offsetof(s_loaded_scenario, control_palette_count),
	sizeof(s_scenario_control_view),
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	control_place_from_scenario,
	{ NULL },
	{ &g_object_type_base, &g_object_type_device, &g_object_type_control }
};
