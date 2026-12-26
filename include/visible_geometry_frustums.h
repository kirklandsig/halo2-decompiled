/* Looks up the geometry of a visible entry and provides storage for the tree search that finds
   its visible parts and subparts. */

#ifndef VISIBLE_GEOMETRY_FRUSTUMS_H
#define VISIBLE_GEOMETRY_FRUSTUMS_H

#include "material_records_storage.h"
#include "globals.h"
#include "render_visibility_lists.h"
#include "render_geometry.h"
#include "render_model_tag.h"
#include "structure_geometry.h"
#include "geometry_materials.h"

struct s_render_object_header
{
	byte identity_and_flags[8];
	long *object;
};

/* Both visible_geometry_mark_subparts and visible_geometry_mark_parts read this list of search results. */
struct s_geometry_visibility_list
{
	dword *indices;
	long count;
};

struct s_frustum_set_view;
struct s_visibility_plane_query
{
	long count;
	plane3f *planes;
};
/* The top bit of capacity stays set while indices points to the caller's storage. */
#define k_visibility_list_is_callers_flag 0x80000000
struct s_visibility_query_list
{
	dword *indices;
	long count;
	long capacity;
};

/* Physics allocator slot five releases the index array when the list owns its storage. */
PRIVATE __forceinline void release_visibility_list(s_visibility_query_list *list)
{
	if (!(list->capacity & k_visibility_list_is_callers_flag))
		g_havok_memory_allocator->release_block((long)list->indices, (list->capacity & ~k_visibility_list_is_callers_flag) * 4, 0x12);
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

/* Returns the geometry of an entry by its index, or NULL if it is not loaded. */
PRIVATE __forceinline s_draw_geometry *visible_entry_geometry(long index)
{
	s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
	s_draw_geometry *data;
	if (entry->tag != NONE)
	{
		s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[entry->tag & 0xffff].bytes;
		s_model_section_record *sections = definition->sections;
		data = TABLE_ENTRY(s_model_section_record, sections, VISIBLE_ENTRY_SECTION(entry->flags))->geometry;
	}
	else
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		if (!((byte)(entry->render_flags >> _visible_entry_is_instance_bit) & 1))
		{
			s_structure_section *cluster = &TABLE_ENTRY(s_level_cluster, structure->clusters, VISIBLE_ENTRY_SECTION(entry->flags))->section;
			data = cluster->geometry;
		}
		else
		{
			s_structure_geometry_instance *instances = structure->instances;
			short definition_index = TABLE_ENTRY(s_structure_geometry_instance, instances, VISIBLE_ENTRY_INSTANCE(entry->flags))->definition_index;
			data = (s_draw_geometry *)*(dword const *)&TABLE_ENTRY(s_structure_instance_definition, structure->instance_definitions, definition_index)->section.geometry;
		}
	}
	return data;
}

/* The same for an entry whose render flags the caller has read already. There are two versions to match the
   original's code. */
PRIVATE __forceinline s_draw_geometry *visible_entry_geometry(s_visible_geometry_entry *entry, dword entry_flags)
{
	s_draw_geometry *data;
	if (entry->tag != NONE)
	{
		s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[entry->tag & 0xffff].bytes;
		s_model_section_record *sections = definition->sections;
		data = TABLE_ENTRY(s_model_section_record, sections, VISIBLE_ENTRY_SECTION(entry->flags))->geometry;
	}
	else
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		if (!((byte)(entry_flags >> _visible_entry_is_instance_bit) & 1))
		{
			s_structure_section *cluster = &TABLE_ENTRY(s_level_cluster, structure->clusters, VISIBLE_ENTRY_SECTION(entry->flags))->section;
			data = cluster->geometry;
		}
		else
		{
			s_structure_geometry_instance *instances = structure->instances;
			short index = TABLE_ENTRY(s_structure_geometry_instance, instances, VISIBLE_ENTRY_INSTANCE(entry->flags))->definition_index;
			s_structure_section *definition = &TABLE_ENTRY(s_structure_instance_definition, structure->instance_definitions, index)->section;
			data = definition->geometry;
		}
	}
	return data;
}

void visible_geometry_mark_parts(short index, bool ranges, s_geometry_visibility_list const *first, s_geometry_visibility_list const *second);

/* Marks subparts visible through any view volume of the cluster at section_index. */
void __stdcall visible_entry_mark_parts_in_frustums(short entry_index, short section_index);

#endif
