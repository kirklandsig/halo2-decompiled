// @flags /O2 /arch:SSE /Gr
/* The decals that a level places on its own structure. Each cluster has a range of them, and they exist only
   while the cluster is active. Also here: reading the position of a vertex of a render model. */

#include "base_definitions.h"
#include "globals.h"
#include "vector_angles.h"
#include "tag_links.h"
#include "vertex_inputs.h"
#include "render_geometry.h"
#include "cluster_decals.h"
#include "decal_records.h"
#include "decal_placement.h"
#include "structure_geometry.h"

// Signed angle bytes span half a turn in yaw and a quarter turn in pitch at 127.
#define k_decal_yaw_radians_per_step 0.02473695f
#define k_decal_pitch_radians_per_step 0.012368475f
#define k_level_decal_radius_scale 1.0f
#define k_level_decal_deterministic 1
#define k_packed_position_half_step 0.000007629510946571827f
#define k_bits_per_dword_shift 5
#define k_bits_per_dword_mask 0x1f

struct s_cluster_decal_placement;

struct s_structure_decal_tables
{
	byte unknown00[0x9c];
	long cluster_count;
	s_level_cluster *clusters;
	byte unknowna4[0xf4 - 0xa4];
	long placement_count;
	s_cluster_decal_placement *placements;
};

CHECK_OFFSET(s_structure_decal_tables, clusters, 0xa0);
CHECK_OFFSET(s_structure_decal_tables, placements, 0xf8);

// Clear only the permanent decals placed by the level.
// @retail 0x23aa70
void decals_clear_structure_clusters(void)
{
	s_structure_decal_tables *structure = (s_structure_decal_tables *)g_loaded_level_section;

	if (structure->placement_count)
	{
		for (short i = 0; i < structure->cluster_count; i++)
		{
			s_level_cluster *cluster = &structure->clusters[i];

			if (cluster->first_decal != NONE && cluster->decal_count > 0)
			{
				decals_delete_permanent_in_cluster(i);
			}
		}
	}
}

struct s_cluster_decal_placement
{
	point3f position;
	byte palette_index;
	byte unknown0d;
	char yaw;
	char pitch;
};

CHECK_SIZE(s_cluster_decal_placement, 0x10);

struct s_decal_types_view
{
	byte unknown00[0x144];
	s_tag_reference *palette;
};

CHECK_OFFSET(s_decal_types_view, palette, 0x144);

#define CLUSTER_MASK_TEST(mask, index) \
	((mask)[(index) >> k_bits_per_dword_shift] & (1 << ((index) & k_bits_per_dword_mask)))

/* Places the level's decals in the clusters that have become active and deletes them in those that no longer
   are. The addresses are those of two masks with one bit per cluster. */
// @retail 0x23aad0
void __stdcall decals_update_active_clusters(long previous_mask_address, long current_mask_address, long cluster_count)
{
	s_structure_decal_tables *structure = (s_structure_decal_tables *)g_loaded_level_section;
	if (structure->placement_count)
	{
		for (short i = 0; i < cluster_count; i++)
		{
			s_level_cluster *cluster = &structure->clusters[i];
			if (cluster->first_decal != NONE && cluster->decal_count > 0)
			{
				dword const *previous_mask = (dword const *)previous_mask_address;
				dword const *current_mask = (dword const *)current_mask_address;
				if (CLUSTER_MASK_TEST(previous_mask, i) && !CLUSTER_MASK_TEST(current_mask, i))
				{
					decals_delete_permanent_in_cluster(i);
				}
				else if (!CLUSTER_MASK_TEST(previous_mask, i) && CLUSTER_MASK_TEST(current_mask, i))
				{
					for (long j = 0; j < cluster->decal_count; j++)
					{
						s_cluster_decal_placement *entry = &structure->placements[cluster->first_decal + j];
						long tag_index = ((s_decal_types_view *)g_scenario)->palette[entry->palette_index].tag_index;
						real yaw = entry->yaw * k_decal_yaw_radians_per_step;
						real pitch = entry->pitch * k_decal_pitch_radians_per_step;
						vector3f direction;
						direction_from_angles(&direction, yaw, pitch);
						// Seed the decal from its position so it looks the same on every visit.
						decal_place_at_point(&entry->position, NULL, tag_index, &direction,
							k_level_decal_radius_scale, k_level_decal_deterministic, NONE, 0);
					}
				}
			}
		}
	}
}

struct s_vertex_position_bounds
{
	real x0, x1, y0, y1, z0, z1;
};

struct s_vertex_position_node
{
	point3f position;
	byte node;
	byte unknown0d[3];
};

struct s_packed_vertex_position
{
	short x, y, z;
};

struct s_packed_vertex_position_node
{
	short x, y, z;
	byte node;
	byte unknown07;
};

CHECK_SIZE(s_vertex_position_node, 0x10);
CHECK_SIZE(s_packed_vertex_position, 6);
CHECK_SIZE(s_packed_vertex_position_node, 8);

// Map the signed endpoints -32768 and 32767 to the lower and upper bounds.
PRIVATE __forceinline void render_model_expand_vertex_coordinates(short packed_x, short packed_y, short packed_z,
	s_vertex_position_bounds const *bounds, vector3f const *range, point3f *point)
{
	point3f result;
	result.x = (((real)packed_x * 2.0f + 1.0f) * k_packed_position_half_step + 0.5f) * range->i + bounds->x0;
	result.y = (((real)packed_y * 2.0f + 1.0f) * k_packed_position_half_step + 0.5f) * range->j + bounds->y0;
	result.z = (((real)packed_z * 2.0f + 1.0f) * k_packed_position_half_step + 0.5f) * range->k + bounds->z0;
	*point = result;
}

PRIVATE __forceinline void render_model_decode_vertex_position(short packed_x, short packed_y, short packed_z,
	s_vertex_position_bounds const *bounds, point3f *point)
{
	vector3f range = { bounds->x1 - bounds->x0, bounds->y1 - bounds->y0, bounds->z1 - bounds->z0 };
	render_model_expand_vertex_coordinates(packed_x, packed_y, packed_z, bounds, &range, point);
}

/* Reads the position of a vertex and, if node is given, the node that it moves with, 0 where the format has
   none. Only the packed formats use the bounds. An unknown format gives the origin. */
// @retail 0x23ac30
void render_model_read_vertex_position(s_mesh_vertex_source const *source, long index,
	s_vertex_position_bounds const *bounds, point3f *point, long *node)
{
	// The first stream holds positions. This lookup uses the device offset even for CPU reads.
	s_stream_description const *buffer = &((s_draw_geometry const *)source)->streams->description;
	switch (buffer->format)
	{
	case _vertex_layout_position:
		{
			point3f const *vertices = (point3f const *)(buffer->data + buffer->offset);
			*point = vertices[index];
			if (node)
				*node = 0;
		}
		break;
	case _vertex_layout_packed_position:
		{
			s_packed_vertex_position const *vertices = (s_packed_vertex_position const *)(buffer->data + buffer->offset);
			render_model_decode_vertex_position(vertices[index].x, vertices[index].y, vertices[index].z, bounds, point);
			if (node)
				*node = 0;
		}
		break;
	case _vertex_layout_position_and_node:
		{
			s_vertex_position_node const *vertices = (s_vertex_position_node const *)(buffer->data + buffer->offset);
			*point = vertices[index].position;
			if (node)
				*node = vertices[index].node;
		}
		break;
	case _vertex_layout_packed_position_and_node:
		{
			s_packed_vertex_position_node const *vertices =
				(s_packed_vertex_position_node const *)(buffer->data + buffer->offset);
			render_model_decode_vertex_position(vertices[index].x, vertices[index].y, vertices[index].z, bounds, point);
			if (node)
				*node = vertices[index].node;
		}
		break;
	default:
		*point = *g_real_math_origin3d;
		if (node)
			*node = 0;
		break;
	}
}
