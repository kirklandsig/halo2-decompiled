// @flags /O2 /Gr
/* Two changes to what a visibility query found, made before it is drawn: the lists cut down for the shadow of
   a single object, and the lists of a scene that is drawn inside the interface filled with its objects. */

#include "base_definitions.h"
#include "object_tag_definitions.h"
#include "globals.h"
#include "visibility_object_lists.h"

/* A list of found items. In the flags, 0x1000 lets the light shine on the item and 0x2000 lets the item cast
   a shadow (visibility_pack_entry_flags). One place of the list always stays free. */
struct s_visible_object_list
{
	long maximum_count;
	word count;
	byte unknown06[2];
	short *flags;
	long *object_indices;
	long *unknown10;
	short *cluster_mask_indices;
};

/* The four lists of a query (s_bit_vector_pool): lights holds the clusters, objects the lights, extra_objects
   the objects and effects the geometry instances of the level. */
struct s_visibility_object_lists
{
	byte unknown00[0xc];
	s_visible_object_list *lights;
	s_visible_object_list *objects;
	s_visible_object_list *extra_objects;
	s_visible_object_list *effects;
};

/* Here hidden is the bit that marks objects with lightmap models. */
struct s_visibility_object_view
{
	long definition_index;
	dword unknown_flags : 31;
	dword hidden : 1;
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

/* Only the selected object can keep its shadow flag. It can receive its own shadow only with field_b4.
   Other objects can receive it if they have lightmap models or their type bit is set in type_mask.
   Clusters and geometry instances keep their lighting flags. */
// @retail 0x165a20
void visibility_object_lists_update_flags(s_visibility_object_lists *lists, long object_index, bool field_b4,
	dword type_mask)
{
	if (object_index != NONE)
	{
		s_visibility_object_view *object = visibility_object_get(object_index);
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;

		if (definition->model_tag_index != NONE)
		{
			long i;

			for (i = 0; i < (short)lists->extra_objects->count; i++)
			{
				s_visible_object_list *list = lists->extra_objects;

				if (list->object_indices[(short)i] == object_index)
				{
					short flags;

					/* Without a render model the selected object loses all flags. */
					if (*(long *)(g_tag_instances[definition->model_tag_index & 0xffff].bytes + 4) != NONE)
					{
						flags = list->flags[(short)i];
					}
					else
					{
						flags = 0;
					}
					if (!field_b4)
					{
						flags &= ~0x1000;
					}
					list->flags[(short)i] = flags;
				}
				else
				{
					long flags = lists->extra_objects->flags[(short)i] & ~0x2000;
					s_visibility_object_view *other = visibility_object_get(lists->extra_objects->object_indices[(short)i]);

					if (!(type_mask & (1 << other->type)) && !TEST_FIELD_BIT(other->hidden))
					{
						flags &= ~0x1000;
					}
					list->flags[(short)i] = flags;
				}
			}
			for (i = 0; i < (short)lists->lights->count; i++)
			{
				lists->lights->flags[(short)i] &= ~0x2000;
			}
			for (i = 0; i < (short)lists->effects->count; i++)
			{
				lists->effects->flags[(short)i] &= ~0x2000;
			}
		}
		else
		{
			/* Without a model, clear the cluster list so the shadow pass skips this object. */
			lists->lights->count = 0;
		}
	}
}

static inline void visible_object_list_add(s_visible_object_list *list, long object_index)
{
	if (list->count < list->maximum_count - 1)
	{
		list->object_indices[list->count] = object_index;
		list->flags[list->count] = 0;
		list->unknown10[list->count] = 0;
		list->cluster_mask_indices[list->count] = NONE;
		list->count++;
	}
}

/* Fills the list of lights (object_indices) and the list of objects (extra_object_indices), and empties the
   lists of clusters and geometry instances. Without append, a list that gets anything is emptied first. */
// @retail 0x165bc0
void visibility_object_lists_add(long const *object_indices, long object_count, s_visibility_object_lists *lists,
	long const *extra_object_indices, long extra_object_count, bool append)
{
	long i;

	if (object_count > 0)
	{
		if (!append)
		{
			lists->objects->count = 0;
		}
		for (i = 0; i < object_count; i++)
		{
			visible_object_list_add(lists->objects, object_indices[i]);
		}
	}
	if (extra_object_count > 0)
	{
		if (!append)
		{
			lists->extra_objects->count = 0;
		}
		for (i = 0; i < extra_object_count; i++)
		{
			visible_object_list_add(lists->extra_objects, extra_object_indices[i]);
		}
	}
	lists->lights->count = 0;
	lists->effects->count = 0;
}
