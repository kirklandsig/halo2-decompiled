// @flags /O2 /Ob1 /arch:SSE /Gr
/* Controls, the devices that a unit switches by touch: a toggle switch, an on button, an off button and a
   call button, which asks for a set value. A control passes the value on to a device group.
   Placement also supplies flags and a text override. The prompt lookup uses the definition alone. */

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
	_tag_code_control = 'ctrl',
	k_scenario_controls_block_offset = 0xb8,
	k_scenario_control_palette_offset = 0xc0
};

#define k_scenario_control_usable_from_both_sides_flag 1
// Placement bit 4 becomes bit 1 on the live control. Its later effect is unknown.
#define k_scenario_control_copied_to_live_flag 0x10
#define k_control_copied_from_placement_flag 2
#define k_control_on_threshold 0.5f

struct s_control_object_view
{
	long definition_index;
	byte unknown004[0x13c - 4];
	long position_group_index;
	byte unknown140[0x1cc - 0x140];
	dword flags;
	short hud_override_index;
};
CHECK_OFFSET(s_control_object_view, position_group_index, 0x13c);

struct s_scenario_control_view
{
	byte unknown00[0x3c];
	dword flags;
	short hud_override_string_list_index;
};

struct s_control_definition_view
{
	byte unknown000[0x11c];
	short type;
	short trigger;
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

// Controls inherit the other callbacks from the base object and device.
struct s_control_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *unknown10[8];
	void (__stdcall *place)(long, s_scenario_control_view *);
	void *unknown34[20];
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

s_control_type_definition_view g_object_type_control =
{
	"control", _tag_code_control, sizeof(s_control_object_view),
	k_scenario_controls_block_offset, k_scenario_control_palette_offset, sizeof(s_scenario_control_view),
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	control_place_from_scenario,
	{ NULL },
	{ &g_object_type_base, &g_object_type_device, &g_object_type_control }
};
