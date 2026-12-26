/* The renderer narrows a visibility query for one object's shadow or supplies the lights and objects
   for a scene inside a menu. */

#ifndef VISIBILITY_OBJECT_LISTS_H
#define VISIBILITY_OBJECT_LISTS_H

#include "base_definitions.h"

struct s_visibility_object_lists;

/* Only the selected object can cast. It can receive its own shadow if receives_self_shadow is set.
   Other objects need lightmap models or a type in type_mask to receive it. NONE changes nothing.
   A missing model clears the cluster list. A model without a render model loses all flags on the object. */
void __fastcall visibility_object_lists_update_flags(
	s_visibility_object_lists *lists, long object_index, bool receives_self_shadow, dword type_mask);

/* Appends or replaces lights and objects separately. A nonpositive count leaves that list alone.
   The last slot stays free and excess entries are dropped. Always clears clusters and instances. */
void __fastcall visibility_object_lists_add(
	long const *light_indices, long light_count, s_visibility_object_lists *lists,
	long const *object_indices, long object_count, bool append);

#endif
