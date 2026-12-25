/* Controls, the devices that a unit switches by touch: a toggle switch, an on button, an off button and a
   call button, which asks for a set value. */

#ifndef DEVICE_CONTROL_H
#define DEVICE_CONTROL_H

struct s_control_type_definition_view;

/* Switches a control when a unit uses it, if its definition is triggered by touch (trigger 0). */
void __fastcall control_touched_by_unit(long control_index, long unit_index);

/* Returns the prompt's string ID from the definition without consulting the placement override. */
long __fastcall control_get_prompt_text(long control_index);

extern s_control_type_definition_view g_object_type_control;

#endif
