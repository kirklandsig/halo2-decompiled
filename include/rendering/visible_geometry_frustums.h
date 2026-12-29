/* Looks up the geometry of a visible entry and provides storage for the tree search that finds
   its visible parts and subparts. */

#ifndef VISIBLE_GEOMETRY_FRUSTUMS_H
#define VISIBLE_GEOMETRY_FRUSTUMS_H

#include "physlib_tree_visibility.h"
#include "visible_geometry_list.h"
#include "globals.h"
#include "render_visibility_lists.h"
#include "render_geometry.h"
#include "render_model_tag.h"
#include "structure_geometry.h"
#include "geometry_materials.h"

enum
{
	k_subpart_word_shift = 5,
	k_subpart_bit_mask = 31
};

/* Both visible_geometry_mark_subparts and visible_geometry_mark_parts read this list of search results. */
struct s_geometry_visibility_list
{
	dword *indices;
	long count;
};

/* A list of indices that the tree search fills. The tree can grow the list. The top bit of capacity marks storage
   owned by the caller. */
struct s_visibility_query_list
{
	dword *indices;
	long count;
	long capacity;
};

/* Initial index storage on the caller's stack for a plane query. */
template<long N> struct __declspec(align(16)) s_visibility_plane_storage
{
	s_visibility_query_list list;
	dword indices[N];
};

/* Frees the array of a list if the tree has replaced the caller's storage with a larger one. */
PRIVATE __forceinline void release_visibility_list(s_visibility_query_list *list)
{
	if (!(list->capacity & k_physlib_array_unowned_flag))
		g_physlib_memory_allocator->release_block((long)list->indices,
			(list->capacity & ~k_physlib_array_unowned_flag) * (long)sizeof(dword),
			k_physlib_array_block_tag);
}

/* Returns the geometry of an entry by its index, or NULL if it is not loaded. */
PRIVATE __forceinline s_draw_geometry *visible_entry_geometry(long index)
{
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[index];
	s_draw_geometry *geometry;
	if (entry->tag != NONE)
	{
		s_render_model_tag_view *definition =
			(s_render_model_tag_view *)g_tag_instances[entry->tag & k_tag_index_mask].bytes;
		s_model_section_record *sections = definition->sections;
		geometry = TABLE_ENTRY(s_model_section_record, sections, VISIBLE_ENTRY_SECTION(entry->packed_indices))->geometry;
	}
	else
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		if (!((byte)(entry->render_flags >> _visible_entry_is_instance_bit) & 1))
		{
			s_structure_section *cluster =
				&TABLE_ENTRY(s_level_cluster, structure->clusters,
					VISIBLE_ENTRY_SECTION(entry->packed_indices))->section;
			geometry = cluster->geometry;
		}
		else
		{
			s_structure_geometry_instance *instances = structure->instances;
			short definition_index =
				TABLE_ENTRY(s_structure_geometry_instance, instances,
					VISIBLE_ENTRY_INSTANCE(entry->packed_indices))->definition_index;
			// The pointer is read as a dword here, unlike in the version below, to match the original's code.
			geometry =
				(s_draw_geometry *)*(dword const *)
				&TABLE_ENTRY(s_structure_instance_definition, structure->instance_definitions,
					definition_index)->section.geometry;
		}
	}
	return geometry;
}

/* Returns the geometry of an entry, or NULL if it is not loaded. The caller has read the entry's render flags already
   and passes them. There are two versions to match the original's code. */
PRIVATE __forceinline s_draw_geometry *visible_entry_geometry(s_visible_geometry_entry *entry, dword entry_flags)
{
	s_draw_geometry *geometry;
	if (entry->tag != NONE)
	{
		s_render_model_tag_view *definition =
			(s_render_model_tag_view *)g_tag_instances[entry->tag & k_tag_index_mask].bytes;
		s_model_section_record *sections = definition->sections;
		geometry = TABLE_ENTRY(s_model_section_record, sections, VISIBLE_ENTRY_SECTION(entry->packed_indices))->geometry;
	}
	else
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		if (!((byte)(entry_flags >> _visible_entry_is_instance_bit) & 1))
		{
			s_structure_section *cluster =
				&TABLE_ENTRY(s_level_cluster, structure->clusters,
					VISIBLE_ENTRY_SECTION(entry->packed_indices))->section;
			geometry = cluster->geometry;
		}
		else
		{
			s_structure_geometry_instance *instances = structure->instances;
			short definition_index =
				TABLE_ENTRY(s_structure_geometry_instance, instances,
					VISIBLE_ENTRY_INSTANCE(entry->packed_indices))->definition_index;
			s_structure_section *definition =
				&TABLE_ENTRY(s_structure_instance_definition, structure->instance_definitions,
					definition_index)->section;
			geometry = definition->geometry;
		}
	}
	return geometry;
}

/* Marks all subparts of each hit part of an entry. leaf_indices always holds individual part indices.
   With ranges set, each pair in enclosed names the first and last parts of a run in tree order, both inclusive.
   Otherwise enclosed also holds individual part indices. */
void visible_geometry_mark_parts(short index, bool ranges, s_geometry_visibility_list const *enclosed,
	s_geometry_visibility_list const *leaf_indices);

/* Marks subparts visible through any view volume of the cluster at cluster_position in the query.
   The camera uses an instance's whole-part tree when available. Without a tree, tests each unmarked subpart's
   bounding sphere after moving its center with the model node. */
void __stdcall visible_entry_mark_parts_in_frustums(short entry_index, short cluster_position);

#endif
