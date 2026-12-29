// @flags /O2 /Gr /arch:SSE
/* Finds the parts of an entry of the visible geometry list that lie in the view volumes of the current
   visibility query. A frustum is the space inside six planes bounding a camera view.
   A cluster is a region of the level. Several frustums can reach it through different openings.
   A part holds the indices of one material. Its subparts are runs of these indices, and each subpart has its own
   bit that says whether it can be seen. */
#include "visible_geometry_frustums.h"
#include "shader_external_vector.h"
#include "object_datum.h"
#include "matrix_products.h"
#include "frustum_set.h"
#include "visible_clusters.h"
#include "visibility_query_record.h"

enum
{
	k_visibility_plane_result_capacity = 1024,
	k_visibility_plane_scratch_capacity = 2048,
	k_visibility_tree_indices_per_subpart = 2,
	k_visibility_node_transform_limit = 255,
	k_tree_code_alignment_mask = 15
};

// The start of a tree of bounds, which finds the subparts or parts in a view volume. Successive trees start on
// 16-byte boundaries. The size includes the header.
struct s_visibility_tree_header
{
	byte unknown00[0x20];
	long size;
};
CHECK_OFFSET(s_visibility_tree_header, size, 0x20);

/* Find a cluster in the query and count the view volumes that reach it from one camera.
   VISIBLE_CLUSTER_AT reads collection->clusters[place]. VISIBLE_CLUSTER_VOLUME_COUNT reads cluster->counts[camera].
   The first short in the cluster is the level's cluster index. The counts follow it.
   The macros locate the cluster by byte offset and read the counts as shorts to match the original's code. */
#define VISIBLE_CLUSTER_AT(collection, place) ((s_visible_cluster_volumes *)((byte *)(collection) + \
	(place) * sizeof(s_visible_cluster_volumes) + offsetof(s_visible_cluster_collection, clusters)))
#define VISIBLE_CLUSTER_VOLUME_COUNT(cluster, camera) (((short *)(cluster))[(camera) + 1])

// Marks subparts visible through any view volume of the cluster at its position in the query.
// In the camera pass an instance uses a second tree of whole parts if the index list has more than
// two entries per subpart. A hit then marks every subpart of that part.
// @retail 0x44e90
void __stdcall visible_entry_mark_parts_in_frustums(short entry_index, short cluster_position)
{
	long index = entry_index;
	s_visible_geometry_entry *entry = &g_visible_geometry.visible_geometry_entries[index];
	s_draw_geometry *geometry = visible_entry_geometry(index);
	s_visible_cluster_collection *visible = g_visible_geometry.list.query->found_clusters;
	s_visible_cluster_volumes *cluster = VISIBLE_CLUSTER_AT(visible, cluster_position);
	if (geometry->tree_index_count > 0)
	{
		// The first table lists subparts in tree order. The second gives each subpart's place in that order.
		// Extra indices indicate a whole-part tree.
		bool use_part_tree = g_visible_geometry.list.query->mode == _visibility_query_camera &&
			(entry->render_flags & VISIBLE_ENTRY_FLAG(_visible_entry_is_instance_bit)) &&
			geometry->tree_index_count > k_visibility_tree_indices_per_subpart * geometry->subpart_count;
		byte *const &tree = geometry->visibility_tree;
		byte *query_tree;
		if (!use_part_tree)
			query_tree = tree;
		else
			query_tree = tree + ((((s_visibility_tree_header *)tree)->size + k_tree_code_alignment_mask) &
				~k_tree_code_alignment_mask);

		// The collector returns individual indices and pairs delimiting fully enclosed runs.
		__declspec(align(16)) plane3f planes[k_view_volume_plane_count];
		s_visibility_plane_query query;
		s_visibility_plane_storage<k_visibility_plane_result_capacity> enclosed_ranges, leaf_indices;
		// Both empty scratch lists are initialized and released to match the original's code.
		// Neither list is passed to the collector.
		s_visibility_plane_storage<k_visibility_plane_scratch_capacity> scratch_b, scratch_a;
		enclosed_ranges.list.indices = enclosed_ranges.indices;
		enclosed_ranges.list.capacity = (long)(k_visibility_plane_result_capacity | k_physlib_array_unowned_flag);
		leaf_indices.list.indices = leaf_indices.indices;
		leaf_indices.list.capacity = (long)(k_visibility_plane_result_capacity | k_physlib_array_unowned_flag);
		scratch_b.list.indices = scratch_b.indices;
		scratch_b.list.capacity = (long)(k_visibility_plane_scratch_capacity | k_physlib_array_unowned_flag);
		scratch_a.list.indices = scratch_a.indices;
		scratch_a.list.capacity = (long)(k_visibility_plane_scratch_capacity | k_physlib_array_unowned_flag);
		query.planes = planes;
		enclosed_ranges.list.count = 0;
		leaf_indices.list.count = 0;
		scratch_b.list.count = 0;
		scratch_a.list.count = 0;
		query.count = k_view_volume_plane_count;

		// The collector appends hits from each volume. Both lists carry over from one camera to the next.
		for (long camera_index = 0; camera_index < visible->camera_count; ++camera_index)
		{
			for (long volume_offset = 0; volume_offset < VISIBLE_CLUSTER_VOLUME_COUNT(cluster, camera_index); ++volume_offset)
			{
				s_view_volume const *volume = &visible->volumes[cluster->heads[camera_index] + volume_offset];
				transform4x3f const *transform = VISIBLE_ENTRY_TRANSFORM(entry);
				// Move planes into model space and reverse the sign of the distance for the tree.
				long plane_index = 0;
				do
				{
					plane3f plane = volume->planes[plane_index];
					if (transform)
						matrix4x3_unapply_plane(transform, &plane, &plane);
					real normal_x = plane.i;
					real normal_z = plane.k;
					real normal_y = plane.j;
					vector3f_assign(&planes[plane_index].n, normal_x, normal_y, normal_z);
					planes[plane_index].d = -plane.d;
					++plane_index;
				}
				while (plane_index < k_view_volume_plane_count);
				physlib_tree_collect_in_planes(query_tree, &query, &leaf_indices.list, &enclosed_ranges.list);
			}
			// The marking functions use only the indices and count at the start of each list.
			// Whole-part hits also mark every subpart of the hit part.
			if (!use_part_tree)
				visible_geometry_mark_subparts((short)index, true, (s_geometry_visibility_list *)&enclosed_ranges.list,
					(s_geometry_visibility_list *)&leaf_indices.list);
			else
				visible_geometry_mark_parts((short)index, true, (s_geometry_visibility_list *)&enclosed_ranges.list,
					(s_geometry_visibility_list *)&leaf_indices.list);
		}
		release_visibility_list(&scratch_a.list);
		release_visibility_list(&scratch_b.list);
		release_visibility_list(&leaf_indices.list);
		release_visibility_list(&enclosed_ranges.list);
	}
	else
	{
		// The path without a tree assumes an object model and a bound for every unmarked subpart.
		// Move each sphere center from the model's default pose to the current pose. Its radius stays unchanged.
		transform4x3f transforms[k_visibility_node_transform_limit];
		s_render_model_tag_view *model =
			(s_render_model_tag_view *)g_tag_instances[entry->tag & k_tag_index_mask].bytes;
		dword *visible_bits = VISIBLE_ENTRY_SUBPARTS(entry);
		long object_index = VISIBLE_ENTRY_OBJECT(entry)->object_index;
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		long node_count = object->node_matrices_size / sizeof(transform4x3f);
		transform4x3f const *nodes = (transform4x3f *)((byte *)object + object->node_matrices_offset);
		for (long i = 0; i < node_count; ++i)
			matrix4x3_concatenate(&nodes[i], &model->nodes[i].inverse, &transforms[i]);

		// Skip subparts already seen through another cluster.
		for (long subpart = 0; subpart < geometry->subpart_count; ++subpart)
		{
			if (!(visible_bits[subpart >> k_subpart_word_shift] & (1 << (subpart & k_subpart_bit_mask))))
			{
				bool contained = false;
				word bound_index = geometry->subparts[subpart].bound_index;
				s_visibility_bound_record const *bound = geometry->bounds + bound_index;
				transform4x3f const *transform = &transforms[bound->transform_index];
				real x = bound->center.x;
				real y = bound->center.y;
				real z = bound->center.z;
				if (transform->scale != 1.0f)
				{
					x = transform->scale * x;
					y = transform->scale * y;
					z = transform->scale * z;
				}
				point3f center;
				center.x = transform->up.i * z + transform->left.i * y + transform->forward.i * x + transform->position.x;
				center.y = transform->up.j * z + transform->left.j * y + transform->forward.j * x + transform->position.y;
				center.z = transform->up.k * z + transform->left.k * y + transform->forward.k * x + transform->position.z;
				if (frustum_set_test_sphere(visible, cluster_position, &center, bound->radius, &contained))
				{
					entry->render_flags |= VISIBLE_ENTRY_FLAG(_visible_entry_is_marked_bit);
					visible_bits[subpart >> k_subpart_word_shift] |= 1 << (subpart & k_subpart_bit_mask);
				}
			}
		}
	}
}
