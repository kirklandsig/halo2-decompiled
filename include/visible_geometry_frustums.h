#ifndef VISIBLE_GEOMETRY_FRUSTUMS_H
#define VISIBLE_GEOMETRY_FRUSTUMS_H

#include "material_records_storage.h"
#include "globals.h"

struct s_render_object_header
{
	byte identity_and_flags[8];
	long *object;
};

struct s_geometry_visibility_list
{
	dword *indices;
	long count;
};

struct s_frustum_set_view;
bool frustum_set_test_sphere(s_frustum_set_view const *set, long section_index, point3f const *center, real radius, bool *contained);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
struct s_visibility_plane_query
{
    long count;
    plane3f *planes;
};
struct s_visibility_query_list
{
    dword *indices;
    long count;
    long capacity;
};

/* frees a list's indices unless they are its own storage (the capacity's top bit set) */
PRIVATE __forceinline void release_visibility_list(s_visibility_query_list *list)
{
    if (!(list->capacity & 0x80000000))
        g_havok_memory_allocator->allocate((long)list->indices, (list->capacity & 0x7fffffff) * 4, 0x12);
}

void __cdecl havok_tree_collect_in_planes(void *data, s_visibility_plane_query const *query,
    s_visibility_query_list *second, s_visibility_query_list *first);
template<long N> struct __declspec(align(16)) s_visibility_plane_storage
{
    s_visibility_query_list list;
    dword indices[N];
};
struct s_visibility_query_workspace
{
    s_visibility_plane_storage<1024> first, second;
    s_visibility_plane_storage<2048> third;
    union
    {
        s_visibility_plane_storage<2048> fourth;
        transform4x3f transforms[255];
    };
};


/* the geometry data of a visible entry; shared by visible_geometry_mark_subparts, visible_geometry_mark_parts,
   render_queue_add_visible_part and visible_entry_mark_parts_in_frustums */
PRIVATE __forceinline byte *visible_entry_geometry(long index)
{
	s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
	byte *data;
	if (entry->tag != NONE)
	{
		byte *definition = g_tag_instances[entry->tag & 0xffff].bytes;
		byte *sections = *(byte **)(definition + 0x28);
		data = *(byte **)(sections + ((entry->flags >> 9) & 0x1ff) * 0x5c + 0x34);
	}
	else
	{
		byte *structure = (byte *)g_loaded_level_section;
		if (!((byte)(entry->render_flags >> 12) & 1))
		{
			byte *section = *(byte **)(structure + 0xa0) + ((entry->flags >> 9) & 0x1ff) * 0xb0;
			data = *(byte **)(section + 0x50);
		}
		else
		{
			byte *instances = *(byte **)(structure + 0x144);
			short definition_index = *(short *)(instances + ((entry->flags >> 18) & 0x7ff) * 0x58 + 0x34);
			data = (byte *)*(dword const *)(*(byte **)(structure + 0x13c) + definition_index * 0xc8 + 0x50);
		}
	}
	return data;
}

/* the geometry of an entry, as one result; entry_flags is the entry's first word,
   which every caller has already read; shared by visible_entries_queue_parts,
   visible_entry_mark_parts_in_sphere and visible_part_draw_record */
PRIVATE __forceinline byte *visible_entry_geometry(s_visible_geometry_entry *entry, dword entry_flags)
{
	byte *data;
	if (entry->tag != NONE)
	{
		byte *definition = g_tag_instances[entry->tag & 0xffff].bytes;
		byte *sections = *(byte **)(definition + 0x28);
		data = *(byte **)(sections + ((entry->flags >> 9) & 0x1ff) * 0x5c + 0x34);
	}
	else
	{
		byte *structure = (byte *)g_loaded_level_section;
		if (!((byte)(entry_flags >> 12) & 1))
		{
			byte *section = *(byte **)(structure + 0xa0) + ((entry->flags >> 9) & 0x1ff) * 0xb0;
			data = *(byte **)(section + 0x50);
		}
		else
		{
			byte *instances = *(byte **)(structure + 0x144);
			short index = *(short *)(instances + ((entry->flags >> 18) & 0x7ff) * 0x58 + 0x34);
			byte *section = *(byte **)(structure + 0x13c) + index * 0xc8;
			data = *(byte **)(section + 0x50);
		}
	}
	return data;
}

void visible_geometry_mark_subparts(short index, bool ranges, s_geometry_visibility_list const *first, s_geometry_visibility_list const *second);
void visible_geometry_mark_parts(short index, bool ranges, s_geometry_visibility_list const *first, s_geometry_visibility_list const *second);

#endif
