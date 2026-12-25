/* The operations shared by all object types. */

#ifndef OBJECT_BASE_TYPE_H
#define OBJECT_BASE_TYPE_H

#include "base_definitions.h"

struct color3f;
struct s_object_base_type_definition;

/* Returns the object that has a scenario object name at present, or NONE. There are at most 640 names. */
long __fastcall object_from_scenario_name(short index);

/* Stores the network entity of an object and tells the object's type of it. */
void __fastcall object_attach_simulation_entity(long object_index, long value);

/* Tells every object that a player is being removed, so that it can drop its references. */
void __fastcall objects_notify_player_removed(long a);

/* Puts an object on the garbage list or takes it off. */
void __fastcall object_garbage_update(long object_index, bool add, long delta);

/* Takes the tints selected by color_mask from colors. */
void __stdcall object_choose_tint_colors(long object_index, dword color_mask, color3f const *colors);

/* Returns the value of an object's named function, or 0 when the function is off. */
real __stdcall object_get_function_value_or_zero(long object_index, long name);

/* Returns the scale of an object's attachment: the value of the attachment's function, 1 when it names
   none. Bit 9 of the definition's flags multiplies it by the scale of the object. */
real __fastcall object_attachment_get_scale(long object_index, long attachment_index);

/* For each tint, the last blend replaces the base color, then all scale factors multiply the result.
   Returns true if at least one tint was evaluated, even if its color stayed the same. */
bool __stdcall object_update_tint_colors(long object_index);

extern long *g_object_indices_by_name;
extern s_object_base_type_definition g_object_type_base;

#endif
