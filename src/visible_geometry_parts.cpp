// @flags /O2 /arch:SSE /Gr
/* Marks which parts of the entries in the visible geometry list can be seen, or reached by a light, and puts
   these parts in the render queues. */

#include "material_records_storage.h"
#include "base_definitions.h"
#include "visibility_storage.h"
#include "globals.h"
#include "visible_geometry_frustums.h"
#include "shader_external_vector.h"
#include "index_cache_storage.h"
#include "visible_geometry_parts.h"
#include "render_device.h"
#include "render_queue.h"
#include "object_nodes_access.h"
#include "matrix_products.h"
#include "havok_tree_visibility.h"
#include "render_visibility_lists.h"

enum { k_visibility_sphere_result_capacity = 512 };

struct s_word_bit_iterator
{
	short count;
	short index;
	dword remaining;
	dword const *words;
};

template<long N> struct s_visibility_query_storage
{
	s_visibility_query_list list;
	dword indices[N];
};

// havok_tree_visibility.cpp reads these four values as one vector with the radius in lane four.
struct s_visibility_sphere_query
{
	point3f center;
	real radius;
};

void visible_entry_mark_parts_in_sphere(short entry_index, point3f const *center, real radius);

// Tests the entries that ask for it and have no visible part yet. The camera tests its own entries and each light
// or shadow tests only the entries it added. A sphere query transforms the center but keeps the radius.
// @retail 0x44720
void visible_entries_mark_parts(void)
{
	s_bit_vector_pool *state = g_material_records_storage.positions.state;
	// Camera entries precede the entries appended for a light or shadow.
	long end = g_material_records_storage.positions.previous;
	if (state->mode != _visibility_query_camera)
		end = g_material_records_storage.positions.current;
	end = (word)end;
	word index = (word)(state->mode != _visibility_query_camera ? g_material_records_storage.positions.previous : 0);
	while (index < end)
	{
		dword entry_flags = g_material_records_storage.visible_geometry_entries[(short)index].render_flags;
		if (!(entry_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit)) &&
			(entry_flags & VISIBLE_ENTRY_FLAG(_visible_entry_tests_parts_bit)))
		{
			s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[(short)index];
			if (state->query_type == _visibility_query_in_sphere)
			{
				point3f center = state->center;
				transform4x3f const *transform = VISIBLE_ENTRY_TRANSFORM(entry);
				if (transform)
				{
					if (transform->scale != 0.0f)
					{
						point3f local;
						local.x = center.x - transform->position.x;
						local.y = center.y - transform->position.y;
						local.z = center.z - transform->position.z;
						if (transform->scale != 1.0f)
						{
							real inverse = 1.0f / transform->scale;
							local.x *= inverse;
							local.y *= inverse;
							local.z *= inverse;
						}
						center.x = transform->forward.k * local.z + transform->forward.j * local.y + transform->forward.i * local.x;
						center.y = transform->left.k * local.z + transform->left.j * local.y + transform->left.i * local.x;
						center.z = transform->up.k * local.z + transform->up.j * local.y + transform->up.i * local.x;
					}
					else
					{
						center.x = 0.0f;
						center.y = 0.0f;
						center.z = 0.0f;
					}
				}
				visible_entry_mark_parts_in_sphere((short)index, &center, state->radius);
			}
			else if (entry_flags & VISIBLE_ENTRY_FLAG(_visible_entry_has_cluster_mask_bit))
			{
				// Each set bit gives a position in the query's visible clusters, not a level cluster index.
				long mask_index = VISIBLE_ENTRY_CLUSTER_MASK(entry);
				dword const *words = g_material_records_storage.positions.state->entries[mask_index];
				s_word_bit_iterator iterator =
				{
					(short)(sizeof(state->entries[mask_index]) / sizeof(dword)), 0, words[0], words
				};
				long cluster_position;
				while (word_bit_iterator_next(&iterator, &cluster_position))
					visible_entry_mark_parts_in_frustums((short)index, (short)cluster_position);
			}
			else
				visible_entry_mark_parts_in_frustums((short)index, VISIBLE_ENTRY_CLUSTER_MASK(entry));
		}
		++index;
	}
}

/* Queues parts of marked entries in one depth group. The entry must have nonzero opacity and a flag
   in selection_mask. Unlike visible_entries_queue_marked_parts, this tests no individual subpart bits.
   The caller or the entry can request the replacement material. */
// @retail 0x44c90
void __stdcall visible_entries_queue_parts(long group, dword selection_mask, long depth_group_index,
	dword and_mask, dword or_mask, dword fallback_and_mask, dword fallback_or_mask, bool force_material_override)
{
	long end = (word)(!group ? g_material_records_storage.positions.previous : g_material_records_storage.positions.current);
	long begin = !group ? 0 : (word)g_material_records_storage.positions.previous;
	for (long index = begin; index < end; ++index)
	{
		dword entry_flags = g_material_records_storage.visible_geometry_entries[(short)index].render_flags;
		s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[(short)index];
		if (!((entry_flags & selection_mask) & k_visible_entry_flags_mask) ||
			VISIBLE_ENTRY_DEPTH_GROUP(entry->flags) != depth_group_index ||
			!(entry_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit)) || VISIBLE_ENTRY_OPACITY(entry) <= 0)
			continue;
		byte weight = g_material_records_storage.positions.weights[index];
		long region_index = VISIBLE_ENTRY_REGION(entry->flags);
		byte material_index = g_material_records_storage.positions.material_indices[(short)index];
		long material = NONE;
		if (material_index != k_no_replacement_material)
			material = g_material_records_storage.positions.materials[material_index];
		s_draw_geometry *geometry = visible_entry_geometry(
			&g_material_records_storage.visible_geometry_entries[(short)index], entry_flags);
		if (!geometry)
			continue;
		// Full camouflage switches the draw stage masks for this and all subsequent entries in the call.
		if (VISIBLE_ENTRY_OBJECT(entry)->camouflage == k_visible_entry_full_camouflage)
		{
			and_mask = fallback_and_mask;
			or_mask = fallback_or_mask;
		}
		for (long part = 0; part < geometry->part_count; ++part)
		{
			s_visible_part_sort_context context;
			if (visible_part_get_sort_info((short)index, &context, (short)part, (short)region_index))
			{
				long selected = force_material_override ||
					(entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_overrides_material_bit)) ? material : NONE;
				render_queue_add_visible_part(index, part, group, weight, &context,
					selected, depth_group_index != k_no_depth_group, and_mask, or_mask);
			}
		}
	}
}

/* Searches the geometry tree for subparts touching the sphere. Without a tree, tests each subpart's
   bounding sphere in node space when node transforms are available. A missing bound counts as a hit. */
// @retail 0x45560
void visible_entry_mark_parts_in_sphere(short entry_index, point3f const *center, real radius)
{
	long index = entry_index;
	s_draw_geometry *geometry = visible_entry_geometry(&g_material_records_storage.visible_geometry_entries[index],
		g_material_records_storage.visible_geometry_entries[index].render_flags);
	s_visible_geometry_entry *entry = &g_material_records_storage.visible_geometry_entries[index];
	point3f test_center = *center;
	if (geometry)
	{
		if (geometry->tree_index_count > 0)
		{
			// leaf_indices gets the single subparts that the sphere touches, enclosed_ranges the runs that lie in it as a whole.
			__declspec(align(16)) s_visibility_query_storage<k_visibility_sphere_result_capacity> leaf_indices, enclosed_ranges;
			s_visibility_sphere_query query;
			enclosed_ranges.list.indices = enclosed_ranges.indices;
			enclosed_ranges.list.count = 0;
			enclosed_ranges.list.capacity = (long)(k_visibility_sphere_result_capacity | k_visibility_list_is_callers_flag);
			leaf_indices.list.indices = leaf_indices.indices;
			leaf_indices.list.count = 0;
			leaf_indices.list.capacity = (long)(k_visibility_sphere_result_capacity | k_visibility_list_is_callers_flag);
			point3f query_center;
			query_center.x = center->x;
			query_center.y = center->y;
			query_center.z = center->z;
			void *const &tree = geometry->visibility_tree;
			query.center.x = query_center.x;
			query.center.y = query_center.y;
			query.center.z = query_center.z;
			query.radius = radius;
			havok_tree_collect_in_sphere(tree, &query, &leaf_indices.list, &enclosed_ranges.list);
			visible_geometry_mark_subparts((short)index, true, (s_geometry_visibility_list *)&enclosed_ranges.list,
				(s_geometry_visibility_list *)&leaf_indices.list);
			release_visibility_list(&leaf_indices.list);
			release_visibility_list(&enclosed_ranges.list);
		}
		else
		{
			// Without a tree, test the bounds of each unmarked subpart. A missing bound passes.
			dword *visible = VISIBLE_ENTRY_SUBPARTS(entry);
			long cached_node = NONE;
			for (long subpart_index = 0; subpart_index < geometry->subpart_count; ++subpart_index)
			{
				if (!(visible[subpart_index >> k_subpart_word_shift] & (1 << (subpart_index & k_subpart_bit_mask))))
				{
					s_draw_subpart *subpart = &geometry->subparts[subpart_index];
					bool intersects = true;
					if (subpart->bound_index != k_no_subpart_bound)
					{
						s_visibility_bound_record *bound =
							TABLE_ENTRY(s_visibility_bound_record, geometry->bounds, subpart->bound_index);
						point3f position = bound->center;
						long tag = entry->tag;
						if (tag != NONE)
						{
							long object_index = VISIBLE_ENTRY_OBJECT(entry)->object_index;
							// Reuse the query center while successive bounds follow the same node.
							// The unsigned byte transform_index cannot equal -1.
							// The test against NONE is here to match the original's code.
							if (object_index != NONE && bound->transform_index != NONE && bound->transform_index != cached_node)
							{
								long node_count = 0;
								transform4x3f *nodes = object_nodes_get(object_index, &node_count);
								if (node_count)
								{
									transform4x3f transform;
									s_render_model_tag_view *definition =
										(s_render_model_tag_view *)g_tag_instances[tag & k_model_tag_index_mask].bytes;
									matrix4x3_concatenate(&nodes[bound->transform_index],
										&definition->nodes[bound->transform_index].inverse, &transform);
									matrix4x3_unapply_point(&transform, center, &test_center);
									cached_node = bound->transform_index;
								}
							}
						}
						real combined_radius = bound->radius + radius;
						real dx = test_center.x - position.x;
						real dy = test_center.y - position.y;
						real dz = test_center.z - position.z;
						intersects = dx * dx + dy * dy + dz * dz <= combined_radius * combined_radius;
					}
					if (intersects)
					{
						entry->render_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
						visible[subpart_index >> k_subpart_word_shift] |= 1 << (subpart_index & k_subpart_bit_mask);
					}
				}
			}
		}
	}
}
