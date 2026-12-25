// @flags /O2 /arch:SSE /Gr
/* Finds the triangle of the level's or of an object's visible geometry at the point of a collision, and the
   place of the point in it, so that the baked lighting there can be sampled (object_surface_lighting.cpp). */

#include "collision_flags.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "geometry_materials.h"
#include "object_datum.h"
#include "real_math_types.h"
#include "globals.h"
#include "geometry_cache.h"
#include "structures.h"
#include "collision_queries.h"
#include "scenery.h"
#include "object_baked_lighting.h"
#include "vector_basis_and_quaternion.h"
#include "resource_requests.h"
#include "matrix_products.h"
#include "quaternion_and_segment_math.h"
#include "object_queries.h"
#include "cluster_decals.h"
#include "lightmap_object_lookup.h"
#include "collision_result.h"
#include "render_model_tag.h"
#include "render_geometry.h"

enum
{
	_collision_result_structure = 1,
	_collision_result_instanced_geometry = 3,
	k_geometry_cache_wait_flag = 1 << 0,
	k_geometry_cache_read_flag = 1 << 1,
	k_geometry_cache_wait_and_read_flags = k_geometry_cache_wait_flag | k_geometry_cache_read_flag,
	k_region_permutation_none = 0xff,
	k_render_model_section_none = 0xff,
	k_triangle_vertex_count = 3,
	k_lightmap_trace_maximum_attempts = 3
};

#define k_collision_plane_index_mask 0x7fff
#define k_lightmap_trace_retry_step 0.02f

/* A collision identifies a range of triangles in a cluster. The range covers count entries in
   triangle_references starting at first. */
struct s_structure_surface_range
{
	short cluster_index;
	short count;
	long first;
};

/* a triangle: its first index in the section's strip, its part of the lightmap and its collision surface */
struct s_structure_triangle_reference
{
	word first_index;
	word part_index;
	long surface_index;
};

/* a surface of a collision bsp, of which only the plane is read here */
struct s_structure_collision_surface
{
	short plane_index;
	byte unknown02[6];
};

struct s_structure_collision_bsp
{
	long surface_count;
	s_structure_collision_surface *surfaces;
	byte unknown08[0x40 - 0x08];
};

/* Vertex positions start at the byte offset given by offset in the data block. */
struct s_structure_vertex_block
{
	word unknown00;
	word count;
	byte unknown04[4];
	long offset;
	byte *data;
	byte unknown10[0x20 - 0x10];
};

/* A section of visible geometry: its parts, its strip indices and its vertices. geometry_part_list_find_index
   reads its start as a list of parts. */
struct s_structure_section
{
	long part_count;
	void *parts;
	byte unknown08[0x20 - 0x08];
	long strip_index_count;
	word *strip_indices;
	byte unknown28[0x38 - 0x28];
	long vertex_block_count;
	s_structure_vertex_block *vertex_blocks;
	byte unknown40[4];
};

/* A cluster and a definition of instanced geometry both keep their geometry in the same way:
   section_cache_info is the block of the cache file that the first section is read from. */
struct s_structure_cluster_view
{
	byte unknown00[0x28];
	s_geometry_block_info section_cache_info;
	byte unknown4c[4];
	s_structure_section *sections;
	byte unknown54[0xb0 - 0x54];
};

struct s_structure_instanced_geometry_definition
{
	byte unknown00[0x28];
	s_geometry_block_info section_cache_info;
	byte unknown4c[4];
	s_structure_section *sections;
	byte unknown54[0x74 - 0x54];
	s_structure_collision_surface *surfaces;
	byte unknown78[0xb8 - 0x78];
	long surface_range_count;
	s_structure_surface_range *surface_ranges;
	byte unknownc0[4];
	s_structure_triangle_reference *triangle_references;
};

struct s_structure_instance
{
	transform4x3f matrix;
	short definition_index;
	byte unknown36[0x58 - 0x36];
};

struct s_structure_bsp_view
{
	byte unknown000[0x18];
	s_structure_collision_bsp *collision_bsps;
	byte unknown01c[0x30 - 0x1c];
	s_structure_surface_range *surface_ranges;
	byte unknown034[0x50 - 0x34];
	s_structure_triangle_reference *triangle_references;
	byte unknown054[0xa0 - 0x54];
	s_structure_cluster_view *clusters;
	byte unknown0a4[0x13c - 0xa4];
	s_structure_instanced_geometry_definition *instanced_geometry_definitions;
	byte unknown140[4];
	s_structure_instance *instances;
};

/* The result of a collision query, as read here. type is _collision_result_structure for the level itself
   and _collision_result_instanced_geometry for an instance. Other fields are read through
   s_collision_test_result, except the collision bsp key at 0x48. */
struct s_structure_collision_result
{
	long type;
	byte unknown04[4];
	point3f point;
	byte unknown14[0x3c - 0x14];
	long instance_index;
	byte unknown40[0x4c - 0x40];
	long surface_range_index;
	byte unknown50[4];
	long plane_index;
};

/* The triangle found. u and v are the weights of its second and third corner at the point. */
struct s_structure_lightmap_triangle
{
	long cluster_index;
	long instance_index;
	long object_index;
	long render_model_index;
	long animation_graph_index;
	long section_index;
	long unknown18;
	long region_index;
	long part_index;
	long part_offset;
	long lightmap_part_index;
	long vertex_node_index;
	real u;
	real v;
};

bool __stdcall render_model_get_lightmap_triangle(s_structure_collision_result const *collision,
	long model_index, s_structure_lightmap_triangle *triangle);

/* Whether there is a lightmap for the loaded structure bsp: its first entry must have a bitmap, and its
   checksum must match the structure's. */
static __forceinline bool structure_bsp_collision_available()
{
	return g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section &&
		g_level_baked_lighting->lighting->bitmap_tag_index != NONE &&
		g_level_baked_lighting->lighting->checksum == g_loaded_level_section->checksum;
}

// Finds the triangle at a collision point. On an object with lightmap models it is taken from the object's
// render model. For any other object the level is searched up to 1 unit straight below the point. Scenery
// whose lightmap policy is not 2 gives nothing.
// @retail 0x14b120
bool lightmap_triangle_from_collision(s_structure_collision_result const *collision, void *surface)
{
	bool result = false;
	byte local_collision[sizeof(s_collision_test_result)];
	((s_collision_test_result *)local_collision)->material_type = NONE;
	if (!structure_bsp_collision_available())
	{
		return false;
	}
	s_structure_lightmap_triangle *triangle = (s_structure_lightmap_triangle *)surface;
	triangle->cluster_index = NONE;
	triangle->instance_index = NONE;
	triangle->object_index = NONE;
	bool hit = collision->type == _collision_result_structure || collision->type == _collision_result_instanced_geometry;
	long object_index = ((s_collision_test_result const *)collision)->struck_object_index;
	if (object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		bool excluded = object->object_type == _object_kind_scenery &&
			scenery_get_lightmap_policy(object_index) != 2;
		hit = false;
		bool found = !excluded && object_get_lightmap_models(object_index, &triangle->render_model_index,
			&triangle->animation_graph_index);
		if (!found)
		{
			if (!(excluded | found))
			{
				hit = collision_trace_line(k_collision_level_geometry_skip_surface_mask_2_mask, &collision->point, g_real_math_down3d, NONE, NONE,
					(s_collision_test_result *)local_collision);
				collision = (s_structure_collision_result const *)local_collision;
			}
		}
		else
		{
			result = render_model_get_lightmap_triangle(collision, triangle->render_model_index, triangle);
		}
	}
	if (hit)
	{
		result = structure_get_lightmap_triangle(collision, triangle);
	}
	return result;
}

/* Copies a vertex position from the first block if the vertex array exists and the index is in range. */
static inline bool structure_section_get_vertex(s_structure_section const *section, long index, point3f *point)
{
	s_structure_vertex_block const *block = &section->vertex_blocks[0];
	point3f const *vertices = (point3f const *)(block->data + block->offset);

	/* The original leaves the result unset on a failure. Its three calls are inlined, share one flag and only
	   ever set it to true. */
#if GAME_BUILD
	bool result = false; /* the caller keeps the shared flag */
#else
	bool result;
#endif
	if (vertices && index >= 0 && index < block->count)
	{
		*point = vertices[index];
		result = true;
	}
	return result;
}

// Finds the triangle at a collision with the level or with an instance of its geometry, reading the geometry
// into memory first if needed. Of the triangles in the collision's range it takes the first whose surface
// lies in the plane of the hit and which holds the point.
// @retail 0x14ac60
bool structure_get_lightmap_triangle(s_structure_collision_result const *collision, s_structure_lightmap_triangle *triangle)
{
	point3f point = collision->point;
	bool result = false;
	s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_loaded_level_section;
	long surface_range_index = collision->surface_range_index;
	long plane_index = collision->plane_index & k_collision_plane_index_mask;
	s_structure_instanced_geometry_definition *definition = NULL;
	s_structure_section *section = NULL;
	long instance_index = collision->instance_index;
	s_structure_surface_range *range;

	// Resolve the surface range and load the visible geometry for the hit cluster or instance.
	if (collision->type == _collision_result_structure)
	{
		range = &bsp->surface_ranges[surface_range_index];
		s_structure_cluster_view *cluster = &bsp->clusters[range->cluster_index];

		if (geometry_cache_block_acquire(&cluster->section_cache_info, k_geometry_cache_wait_and_read_flags))
		{
			section = &cluster->sections[0];
		}
	}
	else if (collision->type == _collision_result_instanced_geometry)
	{
		s_structure_instance *instance = &bsp->instances[instance_index];

		definition = &bsp->instanced_geometry_definitions[instance->definition_index];
		if (definition->surface_range_count == 0)
		{
			return false;
		}
		range = &definition->surface_ranges[surface_range_index];
		matrix4x3_unapply_point(&instance->matrix, &point, &point);
		if (geometry_cache_block_acquire(&definition->section_cache_info, k_geometry_cache_wait_and_read_flags))
		{
			section = &definition->sections[0];
		}
	}
	else
	{
		/* An empty statement, written this way to match the original's code. */
		do {} while (false);
	}

#if GAME_BUILD
	/* The original has one flag for the corners of all triangles and only ever sets it to true. Once a corner
	   has been read, a later one that cannot be read keeps its point from the triangle before. The PC version
	   spells this out. */
	bool any_corner = false;
	point3f vertices[k_triangle_vertex_count] = {};
#endif
	triangle->unknown18 = 0;
	// Find the first triangle in the range on the hit plane that contains the point.
	if (section)
	{
		for (long reference_index = range->first; reference_index < range->first + range->count; reference_index++)
		{
			s_structure_triangle_reference *reference = instance_index == NONE ?
				&bsp->triangle_references[reference_index] :
				&definition->triangle_references[reference_index];

			if (reference->surface_index == NONE)
			{
				continue;
			}

			s_structure_collision_surface *surface = instance_index == NONE ?
				&bsp->collision_bsps[0].surfaces[reference->surface_index] :
				&definition->surfaces[reference->surface_index];

			if (surface->plane_index != plane_index)
			{
				continue;
			}

			word *indices = &section->strip_indices[reference->first_index];
			long unknown;
			long part_index;
			long part_offset;
#if !GAME_BUILD
			point3f vertices[k_triangle_vertex_count];
#endif
			bool valid = true;

			// Look up the triangle's part, load its vertices and test whether they contain the hit point.
			geometry_part_list_find_index(reference->first_index, (s_geometry_part_list const *)section, &unknown, &part_index, &part_offset);
			for (long vertex = 0; vertex < k_triangle_vertex_count; vertex++)
			{
#if GAME_BUILD
				if (valid)
				{
					any_corner |= structure_section_get_vertex(section, indices[vertex], &vertices[vertex]);
					valid = any_corner;
				}
#else
				valid = valid && structure_section_get_vertex(section, indices[vertex], &vertices[vertex]);
#endif
			}
			if (valid && point_is_on_triangle(&point, &vertices[0], &vertices[1], &vertices[2], &triangle->u, &triangle->v))
			{
				triangle->part_offset = part_offset;
				triangle->lightmap_part_index = reference->part_index;
				triangle->unknown18 = unknown;
				triangle->part_index = part_index;
				triangle->cluster_index = range->cluster_index;
				triangle->instance_index = collision->instance_index;
				result = true;
				break;
			}
		}
	}
	return result;
}

#include "collision_model_lookup.h"

struct s_mesh_vertex_source;
struct s_vertex_position_bounds;

/* the object that was hit, read anew at each use to match the original's code */
#define COLLISION_OBJECT_14A8E0 (((s_collision_test_result const *)collision)->struck_object_index)

// Searches the current section of the hit region for a triangle on the hit node and plane.
// When node transforms are available, it moves the hit point into model space to test the vertices.
// @retail 0x14a8e0
bool __stdcall render_model_get_lightmap_triangle(s_structure_collision_result const *collision,
	long model_index, s_structure_lightmap_triangle *triangle)
{
	bool result = false;
	{
		triangle->unknown18 = NONE;
		triangle->object_index = NONE;
		triangle->section_index = NONE;
		triangle->part_index = NONE;
		triangle->part_offset = NONE;
		triangle->lightmap_part_index = NONE;
		triangle->render_model_index = NONE;
		triangle->animation_graph_index = NONE;

		// Look up the hit region's current permutation and load its render model section.
		byte *model = g_tag_instances[model_index & 0xffff].bytes;
		byte *regions;
		long region_count;
		object_get_region_arrays(COLLISION_OBJECT_14A8E0, &region_count, &regions, NULL, NULL);
		byte *region_data = *(byte **)(model + 0x20) + ((s_collision_test_result const *)collision)->region_index * 16;
		if (regions[((s_collision_test_result const *)collision)->region_index] != k_region_permutation_none)
		{
			triangle->section_index =
				*(short *)(*(byte **)(region_data + 0xc) + (char)regions[((s_collision_test_result const *)collision)->region_index] * 16 + 0xc);
		}
		else
		{
			triangle->section_index = k_render_model_section_none;
		}
		long section_index = triangle->section_index;
		if (section_index == k_render_model_section_none)
		{
			goto done;
		}
		byte *section = *(byte **)(model + 0x28) + section_index * 0x5c;
		// Reading the bounds early and using a pointer to lookup match the original's code.
		s_vertex_position_bounds const *bounds = *(s_vertex_position_bounds const **)(model + 0x18);
		if (!geometry_cache_block_acquire((s_geometry_block_info *)(section + 0x38), k_geometry_cache_wait_and_read_flags))
		{
			goto done;
		}

		// Transform the hit point from world space into model space using the hit node.
		s_object_common_datum *object = OBJECT_DATUM_AT(COLLISION_OBJECT_14A8E0);
		point3f point = collision->point;
		long transform_count = object->node_matrices_size / sizeof(transform4x3f);
		if (transform_count > 0)
		{
			transform4x3f *matrix = (transform4x3f *)((byte *)object + object->node_matrices_offset) + ((s_collision_test_result const *)collision)->node_index;
			matrix4x3_unapply_point(matrix, &collision->point, &point);
			matrix = &((s_render_model_tag_view *)model)->nodes[((s_collision_test_result const *)collision)->node_index].inverse;
			matrix4x3_unapply_point(matrix, &point, &point);
		}

		// Resolve the collision surface set and match the hit node to its section group.
		s_collision_model_lookup lookup;
		s_collision_model_lookup *lookup_pointer = &lookup;
		if (!lookup_pointer->initialize(COLLISION_OBJECT_14A8E0))
		{
			goto done;
		}
		byte *surface_set = (byte *)collision_model_object_resolve_bsp_key((s_table_holder *)lookup_pointer,
			*(dword *)((byte const *)collision + 0x48));
		byte *section_groups = *(byte **)(model + 0x80) + triangle->section_index * 8;
		byte *section_mesh = *(byte **)(section + 0x34);
		long node_count = *(long *)(section_mesh + 0x64);
		if (node_count <= 0)
		{
			goto done;
		}
		byte *nodes = *(byte **)(section_mesh + 0x68);
		long node_index = NONE;
		for (long node = 0; node < node_count; ++node)
		{
			if (nodes[node] == ((s_collision_test_result const *)collision)->node_index)
			{
				node_index = node;
				break;
			}
		}
		if (node_index == NONE)
		{
			goto done;
		}
		byte *surface_group = *(byte **)(section_groups + 4) + node_index * 16;
		if (*(long *)surface_group != *(long *)(surface_set + 0x10))
		{
			goto done;
		}

		// Test each triangle in the range on the hit plane to find the one containing the point.
		s_structure_surface_range *range = (s_structure_surface_range *)*(byte **)(surface_group + 4)
			+ collision->surface_range_index;
		for (long reference_index = range->first; reference_index < range->first + range->count; ++reference_index)
		{
			if (reference_index < 0 || reference_index >= *(long *)(surface_group + 8))
			{
				continue;
			}
			s_structure_triangle_reference *reference =
				(s_structure_triangle_reference *)*(byte **)(surface_group + 0xc) + reference_index;
			long surface = reference->surface_index;
			if (surface == NONE)
			{
				goto done;
			}
			if (surface >= *(long *)surface_set)
			{
				continue;
			}
			byte *surfaces = *(byte **)(surface_set + 4);
			if (*(word *)(surfaces + surface * (long)sizeof(s_structure_collision_surface)) != (collision->plane_index & k_collision_plane_index_mask))
			{
				continue;
			}
			section_mesh = *(byte **)(section + 0x34);
			word *indices = ((s_draw_geometry *)section_mesh)->indices + reference->first_index;
			point3f vertices[k_triangle_vertex_count];
			long vertex_node;
			long vertex = 0;
			do
			{
				render_model_read_vertex_position((s_mesh_vertex_source const *)section_mesh, indices[vertex],
					bounds, &vertices[vertex], &vertex_node);
				++vertex;
			} while (vertex < k_triangle_vertex_count);
			if (point_is_on_triangle(&point, &vertices[0], &vertices[1], &vertices[2], &triangle->u, &triangle->v))
			{
				triangle->unknown18 = NONE;
				triangle->object_index = COLLISION_OBJECT_14A8E0;
				// The original searches while part_offset is still NONE, so part_index stays 0.
				triangle->part_index = 0;
				result = true;
				s_geometry_part_list const *parts = (s_geometry_part_list const *)section_mesh;
				for (long part = 0; part < parts->count; ++part)
				{
					s_geometry_part_range const *part_range = &parts->ranges[part];
					if (triangle->part_offset >= part_range->first &&
						triangle->part_offset < part_range->first + part_range->count)
					{
						triangle->part_index = part;
						break;
					}
				}
				triangle->part_offset = reference->first_index;
				triangle->lightmap_part_index = reference->part_index;
				triangle->render_model_index = model_index;
				triangle->region_index = ((s_collision_test_result const *)collision)->region_index;
				triangle->vertex_node_index = vertex_node;
				goto done;
			}
		}
	}
done:
	return result;
}

#undef COLLISION_OBJECT_14A8E0

/* Finds a lightmap triangle along the line. With include_objects, any object type with lightmap models
   can be hit. Otherwise only scenery and machines can be hit besides level geometry. Scenery requires
   lightmap policy 2. The probe receives the starting point of the last attempt. */
// @retail 0x14af40
bool lightmap_trace_triangle(bool include_objects, point3f const *point, vector3f const *direction,
	long ignore_object_index, bool excluded, void *surface, point3f *probe)
{
	s_structure_lightmap_triangle *triangle = (s_structure_lightmap_triangle *)surface;
	long flags;
	long attempts;
	byte collision[sizeof(s_collision_test_result)];
	((s_collision_test_result *)collision)->material_type = NONE;
	bool result = false;
	*probe = *point;
	flags = include_objects ? k_collision_lightmap_objects_mask : k_collision_lightmap_scenery_machines_mask;
	if (!structure_bsp_collision_available())
	{
		return false;
	}
	triangle->cluster_index = NONE;
	triangle->instance_index = NONE;
	triangle->object_index = NONE;
	attempts = 0;
	bool retry;
	// Trace along the line and resolve each hit to a render model or structure triangle.
	do
	{
		retry = false;
		if (!collision_trace_line(flags, probe, direction, ignore_object_index, NONE,
			(s_collision_test_result *)collision))
		{
			break;
		}
		long object_index = ((s_collision_test_result *)collision)->struck_object_index;
		bool hit = true;
		if (object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			// The original uses excluded as a local variable and ignores its incoming value.
			excluded = object->object_type == _object_kind_scenery &&
				*(short *)(g_tag_instances[object->definition_index & 0xffff].bytes + 0xc0) != 2;
			hit = false;
			bool found = !excluded && object_get_lightmap_models(object_index, &triangle->render_model_index,
				&triangle->animation_graph_index);
			if (!found)
			{
				if (!(excluded | found))
				{
					// Retry from the same start, ignoring objects for this and later attempts.
					flags = k_collision_level_geometry_skip_surface_mask_2_mask;
					hit = collision_trace_line(flags, probe, direction, NONE, NONE,
						(s_collision_test_result *)collision);
				}
			}
			else
			{
				result = render_model_get_lightmap_triangle((s_structure_collision_result *)collision,
					triangle->render_model_index, triangle);
			}
		}
		if (hit)
		{
			result = structure_get_lightmap_triangle((s_structure_collision_result *)collision, triangle);
		}
		// Surface flag 1 allows two retries, each starting 2 percent of the line length farther along.
		if (!result && (((s_collision_test_result *)collision)->bsp_surface_flags[0] & 1) && ++attempts < k_lightmap_trace_maximum_attempts)
		{
			probe->x += direction->i * k_lightmap_trace_retry_step;
			probe->y += direction->j * k_lightmap_trace_retry_step;
			probe->z += direction->k * k_lightmap_trace_retry_step;
			retry = true;
		}
	} while (retry);
	return result;
}
