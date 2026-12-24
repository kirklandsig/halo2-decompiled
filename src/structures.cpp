// @flags /O2 /arch:SSE /Gr
/* STRUCTURES.CPP: queries of the structure bsp's render geometry: the
   lightmap triangle under a collision point */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "geometry_cache.h"

struct s_collision_test_result;
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
short scenery_get_lightmap_policy(long object_index);
bool object_get_lightmap_models(long object_index, long *render_index, long *animation_index);
extern vector3f *g_real_math_down3d;

/* a range of a section's triangles: the cluster (or instance definition)
   it is in, and its first triangle reference (8 bytes) */
struct s_structure_surface_range
{
	short cluster_index;
	short count;
	long first;
};

/* a triangle reference: its first index in the section's strip, its
   lightmap part, and its collision surface (8 bytes) */
struct s_structure_triangle_reference
{
	word first_index;
	word part_index;
	long surface_index;
};

/* a collision bsp's surfaces, as read here: the plane first (8 bytes) */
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

/* a section's vertices: the count and the data, at an offset in the
   section's block (0x20 bytes) */
struct s_structure_vertex_block
{
	word unknown00;
	word count;
	byte unknown04[4];
	long offset;
	byte *data;
	byte unknown10[0x20 - 0x10];
};

/* a section of render geometry (0x44 bytes): its parts (the list
   geometry_part_list_find_index searches), its strip indices and its vertices */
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

/* a cluster (0xb0 bytes) and an instanced geometry definition (0xc8 bytes)
   both start their geometry the same way */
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

/* a collision result, as read here */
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

/* the lightmap triangle found */
struct s_structure_lightmap_triangle
{
	long cluster_index;
	long instance_index;
	byte unknown08[0x18 - 0x08];
	long unknown18;
	byte unknown1c[4];
	long part_index;
	long part_offset;
	long lightmap_part_index;
	byte unknown2c[4];
	real u;
	real v;
};

bool structure_get_lightmap_triangle(s_structure_collision_result const *collision,
    s_structure_lightmap_triangle *triangle);
bool __stdcall render_model_get_lightmap_triangle(s_structure_collision_result const *collision,
    long model_index, s_structure_lightmap_triangle *triangle);

/* whether the current structure bsp is loaded and its collision usable */
static __forceinline bool structure_bsp_collision_available()
{
    return g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section &&
        *(long const *)((byte const *)g_level_baked_lighting->bsp + 0x1c) != NONE &&
        *(long const *)((byte const *)g_level_baked_lighting->bsp + 4) == *(long const *)((byte const *)g_loaded_level_section + 8);
}

// Finds the model or structure triangle at a collision point for a lighting sample.
// @retail 0x14b120
bool lightmap_triangle_from_collision(s_structure_collision_result const *collision, void *surface)
{
    bool result = false;
    byte local_collision[0x5c];
    *(short *)(local_collision + 0x24) = NONE;
    if (!structure_bsp_collision_available())
        return false;
    s_structure_lightmap_triangle *triangle = (s_structure_lightmap_triangle *)surface;
    triangle->cluster_index = NONE;
    triangle->instance_index = NONE;
    *(long *)((byte *)triangle + 8) = NONE;
    bool hit = collision->type == 1 || collision->type == 3;
    long object_index = *(long const *)((byte const *)collision + 0x40);
    if (object_index != NONE)
    {
        byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
        bool excluded = object[0xaa] == 6 && scenery_get_lightmap_policy(object_index) != 2;
        hit = false;
        bool found = !excluded && object_get_lightmap_models(object_index, (long *)((byte *)triangle + 0xc),
            (long *)((byte *)triangle + 0x10));
        if (!found)
        {
            if (!(excluded | found))
            {
                hit = collision_trace_line(0x4800005, &collision->point, g_real_math_down3d, NONE, NONE,
                    (s_collision_test_result *)local_collision);
                collision = (s_structure_collision_result const *)local_collision;
            }
        }
        else
            result = render_model_get_lightmap_triangle(collision, *(long *)((byte *)triangle + 0xc), triangle);
    }
    if (hit)
        result = structure_get_lightmap_triangle(collision, triangle);
    return result;
}

/* a list of ranges (0x48 bytes each), as resource_requests.cpp defines it */
struct s_geometry_part_range
{
	byte unknown00[6];
	word first;
	word count;
	byte unknown0a[0x48 - 0xa];
};

struct s_geometry_part_list
{
	long count;
	s_geometry_part_range *ranges;
};

void geometry_part_list_find_index(long value, s_geometry_part_list const *list, long *unknown, long *range_index, long *offset);
point3f *matrix4x3_unapply_point(transform4x3f const *matrix, point3f const *point, point3f *out);
bool point_is_on_triangle(point3f const *p, point3f const *a, point3f const *b, point3f const *c, real *u, real *v);

static inline bool structure_section_get_vertex(s_structure_section const *section, long index, point3f *point)
{
	s_structure_vertex_block const *block = &section->vertex_blocks[0];
	point3f const *vertices = (point3f const *)(block->data + block->offset);

	/* retail leaves the result unset on a miss: its three expanded calls share the
	   flag's byte and only ever store true to it */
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
// @retail 0x14ac60
bool structure_get_lightmap_triangle(s_structure_collision_result const *collision, s_structure_lightmap_triangle *triangle)
{
	point3f point = collision->point;
	bool result = false;
	s_structure_bsp_view *bsp = (s_structure_bsp_view *)g_loaded_level_section;
	long surface_range_index = collision->surface_range_index;
	long plane_index = collision->plane_index & 0x7fff;
	s_structure_instanced_geometry_definition *definition = NULL;
	s_structure_section *section = NULL;
	long instance_index = collision->instance_index;
	s_structure_surface_range *range;

	if (collision->type == 1)
	{
		range = &bsp->surface_ranges[surface_range_index];
		s_structure_cluster_view *cluster = &bsp->clusters[range->cluster_index];

		if (geometry_cache_block_acquire(&cluster->section_cache_info, 3))
		{
			section = &cluster->sections[0];
		}
	}
	else if (collision->type == 3)
	{
		s_structure_instance *instance = &bsp->instances[instance_index];

		definition = &bsp->instanced_geometry_definitions[instance->definition_index];
		if (definition->surface_range_count == 0)
		{
			return false;
		}
		range = &definition->surface_ranges[surface_range_index];
		matrix4x3_unapply_point(&instance->matrix, &point, &point);
		if (geometry_cache_block_acquire(&definition->section_cache_info, 3))
		{
			section = &definition->sections[0];
		}
	}
	else
	{
		/* a statement the release build compiles out: retail keeps this arm's join as
		   its own block (the range is re-read there for the paths that skip type 1) */
		do {} while (false);
	}

#if GAME_BUILD
	/* retail's flag byte, one for all the corners of every surface and only ever set to true, and its three corners,
	   which keep the surface before's points */
	bool any_corner = false;
	point3f vertices[3] = {};
#endif
	triangle->unknown18 = 0;
	if (section)
	{
		for (long i = range->first; i < range->first + range->count; i++)
		{
			s_structure_triangle_reference *reference = instance_index == NONE ?
				&bsp->triangle_references[i] :
				&definition->triangle_references[i];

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
			point3f vertices[3];
#endif
			bool valid = true;

			geometry_part_list_find_index(reference->first_index, (s_geometry_part_list const *)section, &unknown, &part_index, &part_offset);
			for (long vertex = 0; vertex < 3; vertex++)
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

#include "havok_bsp_surface_keys.h"

struct s_mesh_vertex_source;
struct s_vertex_position_bounds;
struct s_table_holder;
void *collision_model_object_resolve_bsp_key(s_table_holder *holder, dword position);
void object_get_region_arrays(long object_index, long *state_count, byte **states, long *a, long *b);
void render_model_read_vertex_position(s_mesh_vertex_source const *source, long index,
	s_vertex_position_bounds const *bounds, point3f *point, long *node);

/* the collision record's object index, re-read at each use as retail does (no local copy) */
#define COLLISION_OBJECT_14A8E0 (*(long *)((byte const *)collision + 0x40))

// The vertex-bounds read sits before the geometry-block call (retail reads it there and spills it) and the lookup's
// address is a named pointer (retail keeps it in ESI for the second call); matched once point_is_on_triangle took the point first.
// @retail 0x14a8e0
bool __stdcall render_model_get_lightmap_triangle(s_structure_collision_result const *collision,
	long model_index, s_structure_lightmap_triangle *triangle)
{
	bool result = false;
	{
		triangle->unknown18 = NONE;
		*(long *)((byte *)triangle + 8) = NONE;
		*(long *)((byte *)triangle + 0x14) = NONE;
		triangle->part_index = NONE;
		triangle->part_offset = NONE;
		triangle->lightmap_part_index = NONE;
		*(long *)((byte *)triangle + 0xc) = NONE;
		*(long *)((byte *)triangle + 0x10) = NONE;
		byte *model = g_tag_instances[model_index & 0xffff].bytes;
		byte *regions;
		long region_count;
		object_get_region_arrays(COLLISION_OBJECT_14A8E0, &region_count, &regions, NULL, NULL);
		byte *region_data = *(byte **)(model + 0x20) + (*(short *)((byte const *)collision + 0x44)) * 16;
		if (regions[(*(short *)((byte const *)collision + 0x44))] != 0xff)
		{
			*(long *)((byte *)triangle + 0x14) =
				*(short *)(*(byte **)(region_data + 0xc) + (char)regions[(*(short *)((byte const *)collision + 0x44))] * 16 + 0xc);
		}
		else
			*(long *)((byte *)triangle + 0x14) = 0xff;
		long section_index = *(long *)((byte *)triangle + 0x14);
		if (section_index == 0xff) goto done;
		byte *section = *(byte **)(model + 0x28) + section_index * 0x5c;
		s_vertex_position_bounds const *bounds = *(s_vertex_position_bounds const **)(model + 0x18);
		if (!geometry_cache_block_acquire((s_geometry_block_info *)(section + 0x38), 3)) goto done;
		byte *object = *(byte **)(g_object_headers->data + (COLLISION_OBJECT_14A8E0 & 0xffff) * 12 + 8);
		point3f point = collision->point;
		long transform_count = *(short *)(object + 0x114) / sizeof(transform4x3f);
		if (transform_count > 0)
		{
			transform4x3f *matrix = (transform4x3f *)(object + *(short *)(object + 0x116)) + (*(short *)((byte const *)collision + 0x46));
			matrix4x3_unapply_point(matrix, &collision->point, &point);
			matrix = (transform4x3f *)(*(byte **)(model + 0x4c) + (*(short *)((byte const *)collision + 0x46)) * 0x60 + 0x28);
			matrix4x3_unapply_point(matrix, &point, &point);
		}
		s_lookup lookup;
		s_lookup *lookup_pointer = &lookup;
		if (!lookup_pointer->initialize(COLLISION_OBJECT_14A8E0)) goto done;
		byte *surface_set = (byte *)collision_model_object_resolve_bsp_key((s_table_holder *)lookup_pointer,
			*(dword *)((byte const *)collision + 0x48));
		byte *section_groups = *(byte **)(model + 0x80) + *(long *)((byte *)triangle + 0x14) * 8;
		byte *section_mesh = *(byte **)(section + 0x34);
		long node_count = *(long *)(section_mesh + 0x64);
		if (node_count <= 0) goto done;
		byte *nodes = *(byte **)(section_mesh + 0x68);
		long node_index = NONE;
		for (long node = 0; node < node_count; ++node)
		{
			if (nodes[node] == (*(short *)((byte const *)collision + 0x46)))
			{
				node_index = node;
				break;
			}
		}
		if (node_index == NONE) goto done;
		byte *surface_group = *(byte **)(section_groups + 4) + node_index * 16;
		if (*(long *)surface_group != *(long *)(surface_set + 0x10)) goto done;
		s_structure_surface_range *range = (s_structure_surface_range *)*(byte **)(surface_group + 4)
			+ collision->surface_range_index;
		for (long reference_index = range->first; reference_index < range->first + range->count; ++reference_index)
		{
			if (reference_index < 0 || reference_index >= *(long *)(surface_group + 8)) continue;
			s_structure_triangle_reference *reference =
				(s_structure_triangle_reference *)*(byte **)(surface_group + 0xc) + reference_index;
			long surface = reference->surface_index;
			if (surface == NONE) goto done;
			if (surface >= *(long *)surface_set) continue;
			byte *surfaces = *(byte **)(surface_set + 4);
			if (*(word *)(surfaces + surface * 8) != (collision->plane_index & 0x7fff)) continue;
			section_mesh = *(byte **)(section + 0x34);
			word *indices = *(word **)(section_mesh + 0x24) + reference->first_index;
			point3f vertices[3];
			long vertex_node;
			long vertex = 0;
			do
			{
				render_model_read_vertex_position((s_mesh_vertex_source const *)section_mesh, indices[vertex],
					bounds, &vertices[vertex], &vertex_node);
				++vertex;
			} while (vertex < 3);
			if (point_is_on_triangle(&point, &vertices[0], &vertices[1], &vertices[2], &triangle->u, &triangle->v))
			{
				triangle->unknown18 = NONE;
				*(long *)((byte *)triangle + 8) = COLLISION_OBJECT_14A8E0;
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
				*(long *)((byte *)triangle + 0xc) = model_index;
				*(long *)((byte *)triangle + 0x1c) = (*(short *)((byte const *)collision + 0x44));
				*(long *)((byte *)triangle + 0x2c) = vertex_node;
				goto done;
			}
		}
	}
done:
	return result;
}

#undef COLLISION_OBJECT_14A8E0

/* excluded holds whether the hit object is left out of the model query. Nothing reads its incoming
   value (the only caller passes true); retail keeps the flag in BL and leaves the argument's slot alone. */
// @retail 0x14af40
bool lightmap_trace_triangle(bool include_objects, point3f const *point, vector3f const *direction,
    long ignore_object_index, bool excluded, void *surface, point3f *probe)
{
    s_structure_lightmap_triangle *triangle = (s_structure_lightmap_triangle *)surface;
    long flags;
    long attempts;
    byte collision[0x5c];
    *(short *)(collision + 0x24) = NONE;
    bool result = false;
    *probe = *point;
    flags = include_objects ? 0x4480000d : 0x4800c0d;
    if (!structure_bsp_collision_available()) return false;
    triangle->cluster_index = NONE;
    triangle->instance_index = NONE;
    *(long *)((byte *)triangle + 8) = NONE;
    attempts = 0;
    bool retry;
    do
    {
        retry = false;
        if (!collision_trace_line(flags, probe, direction, ignore_object_index, NONE,
            (s_collision_test_result *)collision)) break;
        long object_index = *(long *)(collision + 0x40);
        bool hit = true;
        if (object_index != NONE)
        {
            byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
            excluded = object[0xaa] == 6 && *(short *)(g_tag_instances[*(long *)object & 0xffff].bytes + 0xc0) != 2;
            hit = false;
            bool found = !excluded && object_get_lightmap_models(object_index, (long *)((byte *)triangle + 0xc),
                (long *)((byte *)triangle + 0x10));
            if (!found)
            {
                if (!(excluded | found))
                {
                    flags = 0x4800005;
                    hit = collision_trace_line(flags, probe, direction, NONE, NONE,
                        (s_collision_test_result *)collision);
                }
            }
            else
                result = render_model_get_lightmap_triangle((s_structure_collision_result *)collision,
                    *(long *)((byte *)triangle + 0xc), triangle);
        }
        if (hit)
            result = structure_get_lightmap_triangle((s_structure_collision_result *)collision, triangle);
        if (!result && (collision[0x58] & 1) && ++attempts < 3)
        {
            probe->x += direction->i * 0.02f;
            probe->y += direction->j * 0.02f;
            probe->z += direction->k * 0.02f;
            retry = true;
        }
    } while (retry);
    return result;
}
