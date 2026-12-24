// @flags /O2 /arch:SSE /Gr
/* The decals that a level places on its own structure. Each cluster has a range of them, and they exist only
   while the cluster is active. Also here: reading the position of a vertex of a render model. */

#include "base_definitions.h"
#include "globals.h"
#include "vector_angles.h"
#include <math.h>

/* a cluster of the structure as this file reads it: its range of decal placements */
struct s_cluster_decal_range
{
	byte unknown00[0x7c];
	short start_entry_index;
	word decal_count;
	byte unknown80[0xb0 - 0x80];
};

struct s_cluster_decal_placement;

struct s_structure_decal_tables
{
	byte unknown00[0x9c];
	long cluster_count;
	s_cluster_decal_range *clusters;
	byte unknowna4[0xf4 - 0xa4];
	long entry_count;
	s_cluster_decal_placement *entries;
};

void decals_delete_permanent_in_cluster(short cluster_index);

/* deletes the level's decals in every cluster that has placements */
// @retail 0x23aa70
void decals_clear_structure_clusters(void)
{
	s_structure_decal_tables *structure = (s_structure_decal_tables *)g_loaded_level_section;

	if (structure->entry_count)
	{
		for (short i = 0; i < structure->cluster_count; i++)
		{
			s_cluster_decal_range *cluster = &structure->clusters[i];

			if (cluster->start_entry_index != NONE && cluster->decal_count > 0)
			{
				decals_delete_permanent_in_cluster(i);
			}
		}
	}
}

/* yaw is in 127ths of half a turn and pitch in 127ths of a quarter turn */
struct s_cluster_decal_placement
{
	point3f position;
	byte palette_index;
	byte unknown0d;
	char yaw;
	char pitch;
};

struct s_scenario_decal_reference
{
	long unused;
	long tag_index;
};

struct s_decal_types_view
{
	byte unknown00[0x144];
	s_scenario_decal_reference *types;
};

struct s_effect_source;
void decal_place_at_point(point3f const *point, s_effect_source *source, long tag_index,
	vector3f const *direction, real radius, bool first, long second, long third);

/* a cluster's bit in a mask with one bit per cluster */
#define CLUSTER_MASK_TEST(mask, index) ((mask)[(index) >> 5] & (1 << ((index) & 0x1f)))

/* Places the level's decals in the clusters that have become active and deletes them in those that no longer
   are. The addresses are those of two masks with one bit per cluster. */
// @retail 0x23aad0
void __stdcall decals_update_active_clusters(long previous_address, long current_address, long count)
{
	s_structure_decal_tables *structure = (s_structure_decal_tables *)g_loaded_level_section;
	if (structure->entry_count)
	{
		for (short i = 0; i < count; i++)
		{
			s_cluster_decal_range *cluster = &structure->clusters[i];
			if (cluster->start_entry_index != NONE && cluster->decal_count > 0)
			{
				dword const *previous_mask = (dword const *)previous_address;
				dword const *current_mask = (dword const *)current_address;
				if (CLUSTER_MASK_TEST(previous_mask, i) && !CLUSTER_MASK_TEST(current_mask, i))
				{
					decals_delete_permanent_in_cluster(i);
				}
				else if (!CLUSTER_MASK_TEST(previous_mask, i) && CLUSTER_MASK_TEST(current_mask, i))
				{
					for (long j = 0; j < cluster->decal_count; j++)
					{
						s_cluster_decal_placement *entry = &structure->entries[cluster->start_entry_index + j];
						long tag_index = ((s_decal_types_view *)g_scenario)->types[entry->palette_index].tag_index;
						real yaw = entry->yaw * 0.02473695f;
						real pitch = entry->pitch * 0.012368475f;
						vector3f direction;
						direction_from_angles(&direction, yaw, pitch);
						decal_place_at_point(&entry->position, 0, tag_index, &direction, 1.0f, 1, NONE, 0);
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

/* format: 1 plain positions, 2 packed positions, 3 and 4 the same with a node for each vertex */
struct s_vertex_position_buffer
{
	byte format;
	byte unknown01[7];
	long offset;
	byte const *data;
};

struct s_mesh_vertex_source
{
	byte unknown00[0x3c];
	s_vertex_position_buffer const *buffer;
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

/* turns packed coordinates into a point: -32768 is the lower end of the bounds and 32767 the upper */
PRIVATE __forceinline void render_model_expand_vertex_coordinates(short x, short y, short z,
	s_vertex_position_bounds const *bounds, vector3f const *range, point3f *point)
{
	point3f result;
	result.x = (((real)x * 2.0f + 1.0f) * 0.000007629510946571827f + 0.5f) * range->i + bounds->x0;
	result.y = (((real)y * 2.0f + 1.0f) * 0.000007629510946571827f + 0.5f) * range->j + bounds->y0;
	result.z = (((real)z * 2.0f + 1.0f) * 0.000007629510946571827f + 0.5f) * range->k + bounds->z0;
	*point = result;
}

PRIVATE __forceinline void render_model_decode_vertex_position(short x, short y, short z,
	s_vertex_position_bounds const *bounds, point3f *point)
{
	vector3f range = { bounds->x1 - bounds->x0, bounds->y1 - bounds->y0, bounds->z1 - bounds->z0 };
	render_model_expand_vertex_coordinates(x, y, z, bounds, &range, point);
}

/* Reads the position of a vertex and, if node is given, the node that it moves with, 0 where the format has
   none. Only the packed formats use the bounds. An unknown format gives the origin. */
// @retail 0x23ac30
void render_model_read_vertex_position(s_mesh_vertex_source const *source, long index,
	s_vertex_position_bounds const *bounds, point3f *point, long *node)
{
	s_vertex_position_buffer const *buffer = source->buffer;
	switch (buffer->format)
	{
	case 1:
		{
			point3f const *vertices = (point3f const *)(buffer->data + buffer->offset);
			*point = vertices[index];
			if (node) *node = 0;
		}
		break;
	case 2:
		{
			s_packed_vertex_position const *vertices = (s_packed_vertex_position const *)(buffer->data + buffer->offset);
			render_model_decode_vertex_position(vertices[index].x, vertices[index].y, vertices[index].z, bounds, point);
			if (node) *node = 0;
		}
		break;
	case 3:
		{
			s_vertex_position_node const *vertices = (s_vertex_position_node const *)(buffer->data + buffer->offset);
			*point = vertices[index].position;
			if (node) *node = vertices[index].node;
		}
		break;
	case 4:
		{
			s_packed_vertex_position_node const *vertices = (s_packed_vertex_position_node const *)(buffer->data + buffer->offset);
			render_model_decode_vertex_position(vertices[index].x, vertices[index].y, vertices[index].z, bounds, point);
			if (node) *node = vertices[index].node;
		}
		break;
	default:
		*point = *g_real_math_origin3d;
		if (node) *node = 0;
		break;
	}
}
