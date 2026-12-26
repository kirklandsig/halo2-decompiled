/* The renderer narrows a visibility query for one object's shadow or supplies the lights and objects
   for a scene inside a menu. */

#ifndef VISIBILITY_OBJECT_LISTS_H
#define VISIBILITY_OBJECT_LISTS_H

#include "base_definitions.h"

struct s_visibility_object_lists;

/* Only the selected object can keep its shadow-casting flag. Clusters and instances can still receive
   the shadow. The caster can receive it if receives_self_shadow is set. Other objects need lightmap
   models or their type bit in type_mask. An object_index of NONE changes nothing. A missing model
   clears only the cluster list. A model without a render model loses all flags on the selected object. */
void __fastcall visibility_object_lists_update_flags(
	s_visibility_object_lists *lists, long object_index, bool receives_self_shadow, dword type_mask);

/* Appends or replaces lights and objects separately. A nonpositive count leaves that list alone.
   The last slot stays free and excess entries are dropped. Always clears clusters and instances. */
void __fastcall visibility_object_lists_add(
	long const *light_indices, long light_count, s_visibility_object_lists *lists,
	long const *object_indices, long object_count, bool append);

#endif
