/* Two changes to what a visibility query found, made before it is drawn: the lists cut down for the shadow
   of a single object, and the lists of a scene that is drawn inside the interface filled with its
   objects. */

#ifndef VISIBILITY_OBJECT_LISTS_H
#define VISIBILITY_OBJECT_LISTS_H

#include "base_definitions.h"

struct s_visibility_object_lists;

/* Only the selected object can keep its shadow flag. */
void __fastcall visibility_object_lists_update_flags(
	s_visibility_object_lists *lists, long object_index, bool field_b4, dword type_mask);

/* Fills the list of lights (object_indices) and the list of objects (extra_object_indices), and empties
   the lists of clusters and geometry instances. Without append, a list that gets anything is emptied
   first. */
void __fastcall visibility_object_lists_add(
	long const *object_indices, long object_count, s_visibility_object_lists *lists,
	long const *extra_object_indices, long extra_object_count, bool append);

#endif
