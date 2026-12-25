/* Two changes to what a visibility query found, made before it is drawn: the lists cut down for the shadow
   of a single object, and the lists of a scene that is drawn inside the interface filled with its
   objects. */

#ifndef VISIBILITY_OBJECT_LISTS_H
#define VISIBILITY_OBJECT_LISTS_H

#include "base_definitions.h"

struct s_visibility_object_lists;

/* Only the selected object can keep its shadow flag. */
void __fastcall visibility_object_lists_update_flags(
	s_visibility_object_lists *lists, long object_index, bool receives_self_shadow, dword type_mask);

/* Fills the light and object lists and clears the cluster and instance lists. */
void __fastcall visibility_object_lists_add(
	long const *light_indices, long light_count, s_visibility_object_lists *lists,
	long const *object_indices, long object_count, bool append);

#endif
