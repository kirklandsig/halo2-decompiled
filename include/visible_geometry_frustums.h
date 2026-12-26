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

enum
{
	k_visibility_index_allocation = 0x12,
	k_subpart_word_shift = 5,
	k_subpart_bit_mask = 31
};

#define k_visibility_list_is_callers_flag 0x80000000

/* The renderer reads the object pointer from each entry in g_object_headers. */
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

/* Up to 32 outward-facing planes in the geometry tree's coordinates. A point inside satisfies
   dot(normal, point) + d < 0. The renderer negates the view plane's distance to get d. */
struct s_visibility_plane_query
{
	long count;
	plane3f *planes;
};

/* The tree can grow the list. The top bit of capacity marks storage owned by the caller. */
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

/* Free only the replacement array, if the tree outgrew the caller's storage. */
PRIVATE __forceinline void release_visibility_list(s_visibility_query_list *list)
{
	if (!(list->capacity & k_visibility_list_is_callers_flag))
		g_havok_memory_allocator->release_block((long)list->indices,
			(list->capacity & ~k_visibility_list_is_callers_flag) * (long)sizeof(dword),
			k_visibility_index_allocation);
}

/* Append individual leaf indices to leaf_indices and pairs of first and last leaf indices to
   enclosed_ranges for branches entirely inside the planes. Both counts are numbers of indices. */
void __cdecl havok_tree_collect_in_planes(void *tree_data, s_visibility_plane_query const *query,
	s_visibility_query_list *leaf_indices, s_visibility_query_list *enclosed_ranges);

/* Returns the geometry of an entry by its index, or NULL if it is not loaded. */
PRIVATE __forceinline s_draw_geometry *visible_entry_geometry(long index)
{
	s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
	s_draw_geometry *geometry;
	if (entry->tag != NONE)
	{
		s_render_model_tag_view *definition =
			(s_render_model_tag_view *)g_tag_instances[entry->tag & k_model_tag_index_mask].bytes;
		s_model_section_record *sections = definition->sections;
		geometry = TABLE_ENTRY(s_model_section_record, sections, VISIBLE_ENTRY_SECTION(entry->flags))->geometry;
	}
	else
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		if (!((byte)(entry->render_flags >> _visible_entry_is_instance_bit) & 1))
		{
			s_structure_section *cluster =
				&TABLE_ENTRY(s_level_cluster, structure->clusters,
					VISIBLE_ENTRY_SECTION(entry->flags))->section;
			geometry = cluster->geometry;
		}
		else
		{
			s_structure_geometry_instance *instances = structure->instances;
			short definition_index =
				TABLE_ENTRY(s_structure_geometry_instance, instances,
					VISIBLE_ENTRY_INSTANCE(entry->flags))->definition_index;
			geometry =
				(s_draw_geometry *)*(dword const *)
				&TABLE_ENTRY(s_structure_instance_definition, structure->instance_definitions,
					definition_index)->section.geometry;
		}
	}
	return geometry;
}

/* The same for an entry whose render flags the caller has read already. There are two versions to match the
   original's code. */
PRIVATE __forceinline s_draw_geometry *visible_entry_geometry(s_visible_geometry_entry *entry, dword entry_flags)
{
	s_draw_geometry *geometry;
	if (entry->tag != NONE)
	{
		s_render_model_tag_view *definition =
			(s_render_model_tag_view *)g_tag_instances[entry->tag & k_model_tag_index_mask].bytes;
		s_model_section_record *sections = definition->sections;
		geometry = TABLE_ENTRY(s_model_section_record, sections, VISIBLE_ENTRY_SECTION(entry->flags))->geometry;
	}
	else
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		if (!((byte)(entry_flags >> _visible_entry_is_instance_bit) & 1))
		{
			s_structure_section *cluster =
				&TABLE_ENTRY(s_level_cluster, structure->clusters,
					VISIBLE_ENTRY_SECTION(entry->flags))->section;
			geometry = cluster->geometry;
		}
		else
		{
			s_structure_geometry_instance *instances = structure->instances;
			short definition_index =
				TABLE_ENTRY(s_structure_geometry_instance, instances,
					VISIBLE_ENTRY_INSTANCE(entry->flags))->definition_index;
			s_structure_section *definition =
				&TABLE_ENTRY(s_structure_instance_definition, structure->instance_definitions,
					definition_index)->section;
			geometry = definition->geometry;
		}
	}
	return geometry;
}

/* Mark all subparts of each hit part. With ranges set, the first list holds inclusive tree ranges.
   Otherwise both lists hold individual part indices. */
void visible_geometry_mark_parts(short index, bool ranges, s_geometry_visibility_list const *enclosed_ranges,
	s_geometry_visibility_list const *leaf_indices);

/* Marks subparts visible through any view volume of the cluster at cluster_position in the query.
   The camera uses an instance's whole-part tree when available. Without a tree, test each unmarked
   subpart's bounding sphere after moving its center with the model node. */
void __stdcall visible_entry_mark_parts_in_frustums(short entry_index, short cluster_position);

#endif
