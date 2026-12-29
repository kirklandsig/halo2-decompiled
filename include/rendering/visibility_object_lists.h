/* The renderer narrows a visibility query for one object's shadow or supplies the lights and objects
   for a scene inside a menu. */

#ifndef VISIBILITY_OBJECT_LISTS_H
#define VISIBILITY_OBJECT_LISTS_H

#include "base_definitions.h"

struct s_visibility_object_lists;

/* Object creation sets the high bit of object_flags for objects with lightmap models. Those have a collision model,
   and a render model with vertex lighting weights and triangle lookup tables (object_surface_lighting.h). */
struct s_visibility_object_flags
{
	dword : 31;
	dword has_lightmap_models : 1;
};
#define OBJECT_HAS_LIGHTMAP_MODELS(object) \
	TEST_FIELD_BIT(((s_visibility_object_flags const *)&(object)->object_flags)->has_lightmap_models)

/* Filters the visibility lists for one object's shadow. Only the selected object can keep its
   shadow-casting flag. Clusters and instances can still receive the shadow. The caster can receive
   it if receives_self_shadow is set. Other objects need lightmap models or their type bit in type_mask.
   An object_index of NONE changes nothing. A missing model clears only the cluster list.
   If the model has no render model, the selected object loses all its flags. */
void __fastcall visibility_object_lists_update_flags(
	s_visibility_object_lists *lists, long object_index, bool receives_self_shadow, dword type_mask);

/* Appends or replaces lights and objects separately. A nonpositive count leaves that list alone.
   The last slot stays free and excess entries are dropped. Always clears clusters and instances. */
void __fastcall visibility_object_lists_add(
	long const *light_indices, long light_count, s_visibility_object_lists *lists,
	long const *object_indices, long object_count, bool append);

#endif
