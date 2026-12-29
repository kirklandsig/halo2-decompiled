/* Controls are switches and buttons. When a unit touches a control with a touch trigger and a position group,
   the control asks that group to take a new value. The HUD shows the control's prompt. */

#ifndef DEVICE_CONTROL_H
#define DEVICE_CONTROL_H

struct s_control_type_definition_view;

extern s_control_type_definition_view g_object_type_control;

/* Requests a change to the position group's value when a unit touches the control.
   Only controls with a touch trigger and a position group respond. A toggle requests 0 if
   the group's target is above 0.5 and 1 otherwise, even while the device is moving.
   A refused change plays the denied effect. The control ignores which unit touched it. */
void __fastcall control_touched_by_unit(long control_index, long unit_index);

/* Returns the prompt's string ID from the definition without consulting the placement override.
   Zero leaves the HUD without a control prompt. */
long __fastcall control_get_prompt_text(long control_index);

#endif
