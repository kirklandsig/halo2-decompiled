// @flags /O2 /Gr
/* Two changes to what a visibility query found, made before it is drawn: the lists cut down for the shadow of
   a single object, and the lists of a scene that is drawn inside the interface filled with its objects. */

#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "globals.h"
#include "visibility_object_lists.h"

/* A list of found items. In the flags, 0x1000 lets the light shine on the item and 0x2000 lets the item cast
   a shadow (visibility_pack_entry_flags). One place of the list always stays free. */
struct s_visibility_item_list
{
	long maximum_count;
	word count;
	byte unknown06[2];
	short *entry_flags;
	long *item_indices;
	long *unknown10;
	short *cluster_mask_indices;
};

/* The four pointers follow the order of the visibility query. */
struct s_visibility_object_lists
{
	byte unknown00[0xc];
	s_visibility_item_list *clusters;
	s_visibility_item_list *lights;
	s_visibility_item_list *objects;
	s_visibility_item_list *instances;
};

struct s_visibility_object_view
{
	long definition_index;
	dword unknown_flags : 31;
	dword has_lightmap_models : 1;
	byte unknown008[0xaa - 0x8];
	byte type;
};

struct s_visibility_object_header_view
{
	byte unknown00[8];
	s_visibility_object_view *object;
};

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

			for (i = 0; i < (short)lists->objects->count; i++)
			{
				s_visibility_item_list *list = lists->objects;

				if (list->item_indices[(short)i] == object_index)
				{
					short flags;

					/* Without a render model the selected object loses all flags. */
					if (*(long *)(g_tag_instances[definition->model_tag_index & 0xffff].bytes + 4) != NONE)
					{
						flags = list->entry_flags[(short)i];
					}
					else
					{
						flags = 0;
					}
					if (!receives_self_shadow)
					{
						flags &= ~0x1000;
					}
					list->entry_flags[(short)i] = flags;
				}
				else
				{
					long flags = lists->objects->entry_flags[(short)i] & ~0x2000;
					s_visibility_object_view *other = visibility_object_get(lists->objects->item_indices[(short)i]);

					if (!(type_mask & (1 << other->type)) && !TEST_FIELD_BIT(other->has_lightmap_models))
					{
						flags &= ~0x1000;
					}
					list->entry_flags[(short)i] = flags;
				}
			}
			for (i = 0; i < (short)lists->clusters->count; i++)
			{
				lists->clusters->entry_flags[(short)i] &= ~0x2000;
			}
			for (i = 0; i < (short)lists->instances->count; i++)
			{
				lists->instances->entry_flags[(short)i] &= ~0x2000;
			}
		}
		else
		{
			/* Without a model, clear the cluster list so the shadow pass skips this object. */
			lists->clusters->count = 0;
		}
	}
}

static inline void visibility_item_list_add(s_visibility_item_list *list, long item_index)
{
	if (list->count < list->maximum_count - 1)
	{
		list->item_indices[list->count] = item_index;
		list->entry_flags[list->count] = 0;
		list->unknown10[list->count] = 0;
		list->cluster_mask_indices[list->count] = NONE;
		list->count++;
	}
}

/* Fills the light and object lists and clears the cluster and instance lists. */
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
