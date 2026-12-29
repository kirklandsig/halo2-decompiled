// @flags /O2 /Gr
/* Adjusts the lists from a visibility query before drawing. A shadow pass keeps one caster and its
   receivers. A scene in the interface gets its own lights and objects and drops the level geometry. */

#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "model_tag.h"
#include "visibility_query_record.h"
#include "visibility_object_lists.h"

// Returns the object with the given index.
static inline s_object_common_datum *visibility_object_get(long object_index)
{
	return ((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
}

/* Narrows the lists of a query to one object that casts a shadow and to what can receive it.
   With a model, only the selected object can keep its shadow flag. It can receive its own shadow when
   receives_self_shadow is set. Other objects can receive it if they have lightmap models or their type bit is set in
   type_mask.
   Clusters and geometry instances keep their lighting flags. */
// @retail 0x165a20
void visibility_object_lists_update_flags(s_visibility_object_lists *lists, long object_index, bool receives_self_shadow,
	dword type_mask)
{
	if (object_index != NONE)
	{
		s_object_common_datum *object = visibility_object_get(object_index);
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;

		if (definition->model_tag_index != NONE)
		{
			long i;

			// Keep the caster and filter the objects that can receive its shadow.
			for (i = 0; i < lists->objects->count; i++)
			{
				c_visible_item_list *list = lists->objects;

				if (list->item_indices[(short)i] == object_index)
				{
					short flags;

					// A model tag can lack a render model. In that case clear every flag.
					if (((s_model_tag_view *)g_tag_instances[
						definition->model_tag_index & k_tag_index_mask].bytes)->render_model_index != NONE)
					{
						flags = list->item_flags[(short)i];
					}
					else
					{
						flags = 0;
					}
					if (!receives_self_shadow)
					{
						flags &= ~k_visible_item_is_lit_flag;
					}
					list->item_flags[(short)i] = flags;
				}
				else
				{
					long flags = lists->objects->item_flags[(short)i] & ~k_visible_item_casts_shadow_flag;
					s_object_common_datum *other = visibility_object_get(lists->objects->item_indices[(short)i]);

					if (!(type_mask & (1 << other->object_type)) && !OBJECT_HAS_LIGHTMAP_MODELS(other))
					{
						flags &= ~k_visible_item_is_lit_flag;
					}
					list->item_flags[(short)i] = flags;
				}
			}

			// Level geometry can receive this shadow but cannot cast it.
			for (i = 0; i < lists->clusters->count; i++)
			{
				lists->clusters->item_flags[(short)i] &= ~k_visible_item_casts_shadow_flag;
			}
			for (i = 0; i < lists->instances->count; i++)
			{
				lists->instances->item_flags[(short)i] &= ~k_visible_item_casts_shadow_flag;
			}
		}
		else
		{
			/* Without a model, clear the cluster list so the shadow pass skips this object. */
			lists->clusters->count = 0;
		}
	}
}

// Appends an item without flags or a cluster mask. A full list drops it. As in c_visible_item_list::add the last slot stays
// free.
static inline void visibility_item_list_add(c_visible_item_list *list, long item_index)
{
	if (list->unsigned_count < list->maximum_count - 1)
	{
		list->item_indices[list->unsigned_count] = item_index;
		list->item_flags[list->unsigned_count] = 0;
		list->unused_values[list->unsigned_count] = 0;
		list->cluster_mask_indices[list->unsigned_count] = NONE;
		list->unsigned_count++;
	}
}

/* Appends lights and objects to the lists, or puts them in place of what is there if append is false. A zero count
   leaves that list alone either way. Always clears the cluster and instance lists. */
// @retail 0x165bc0
void visibility_object_lists_add(long const *light_indices, long light_count, s_visibility_object_lists *lists,
	long const *object_indices, long object_count, bool append)
{
	long i;

	if (light_count > 0)
	{
		if (!append)
		{
			lists->lights->count = 0;
		}
		for (i = 0; i < light_count; i++)
		{
			visibility_item_list_add(lists->lights, light_indices[i]);
		}
	}
	if (object_count > 0)
	{
		if (!append)
		{
			lists->objects->count = 0;
		}
		for (i = 0; i < object_count; i++)
		{
			visibility_item_list_add(lists->objects, object_indices[i]);
		}
	}
	lists->clusters->count = 0;
	lists->instances->count = 0;
}
