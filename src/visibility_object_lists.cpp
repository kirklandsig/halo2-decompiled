// @flags /O2 /Gr
/* Restricts a shadow pass to one caster and its receivers. For a scene in the interface, supplies the
   lights and objects to draw and removes the level geometry. */

#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "globals.h"
#include "model_tag.h"
#include "visibility_storage.h"
#include "visibility_object_lists.h"

// Object creation sets the high bit for objects with lightmap models.
struct s_visibility_object_view
{
	long definition_index;
	dword : 31;
	dword has_lightmap_models : 1;
	byte unknown008[0xaa - 0x8];
	byte object_type;
};
CHECK_OFFSET(s_visibility_object_view, object_type, 0xaa);

struct s_visibility_object_header_view
{
	byte unknown00[8];
	s_visibility_object_view *object;
};
CHECK_SIZE(s_visibility_object_header_view, 0xc);

static inline s_visibility_object_view *visibility_object_get(long object_index)
{
	return ((s_visibility_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
}

/* Only the selected object can keep its shadow flag. It can receive its own shadow when receives_self_shadow is set.
   Other objects can receive it if they have lightmap models or their type bit is set in type_mask.
   Clusters and geometry instances keep their lighting flags. */
// @retail 0x165a20
void visibility_object_lists_update_flags(s_visibility_object_lists *lists, long object_index, bool receives_self_shadow,
	dword type_mask)
{
	if (object_index != NONE)
	{
		s_visibility_object_view *object = visibility_object_get(object_index);
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;

		if (definition->model_tag_index != NONE)
		{
			long i;

			// Keep the caster and filter the objects that can receive its shadow.
			for (i = 0; i < lists->objects->count; i++)
			{
				c_entry_list *list = lists->objects;

				if (list->item_indices[(short)i] == object_index)
				{
					short flags;

					// A model tag can lack a render model. In that case clear every flag.
					if (((s_model_tag_view *)g_tag_instances[
						definition->model_tag_index & 0xffff].bytes)->render_model_index != NONE)
					{
						flags = list->entry_flags[(short)i];
					}
					else
					{
						flags = 0;
					}
					if (!receives_self_shadow)
					{
						flags &= ~k_visible_item_is_lit_flag;
					}
					list->entry_flags[(short)i] = flags;
				}
				else
				{
					long flags = lists->objects->entry_flags[(short)i] & ~k_visible_item_casts_shadow_flag;
					s_visibility_object_view *other = visibility_object_get(lists->objects->item_indices[(short)i]);

					if (!(type_mask & (1 << other->object_type)) && !TEST_FIELD_BIT(other->has_lightmap_models))
					{
						flags &= ~k_visible_item_is_lit_flag;
					}
					list->entry_flags[(short)i] = flags;
				}
			}

			// Level geometry can receive this shadow but cannot cast it.
			for (i = 0; i < lists->clusters->count; i++)
			{
				lists->clusters->entry_flags[(short)i] &= ~k_visible_item_casts_shadow_flag;
			}
			for (i = 0; i < lists->instances->count; i++)
			{
				lists->instances->entry_flags[(short)i] &= ~k_visible_item_casts_shadow_flag;
			}
		}
		else
		{
			/* Without a model, clear the cluster list so the shadow pass skips this object. */
			lists->clusters->count = 0;
		}
	}
}

// As in c_entry_list::add, leave the last slot free.
static inline void visibility_item_list_add(c_entry_list *list, long item_index)
{
	if (list->unsigned_count < list->maximum_count - 1)
	{
		list->item_indices[list->unsigned_count] = item_index;
		list->entry_flags[list->unsigned_count] = 0;
		list->unused_values[list->unsigned_count] = 0;
		list->cluster_mask_indices[list->unsigned_count] = NONE;
		list->unsigned_count++;
	}
}

/* Append or replace each list for which the caller supplies lights or objects. A zero count leaves that
   list alone even when append is false. Always clear the cluster and instance lists. */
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
