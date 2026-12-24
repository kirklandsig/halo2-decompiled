// @flags /O2 /arch:SSE /Gr
/* Finds the triangle of the level's or of an object's visible geometry at the point of a collision, and the
   place of the point in it, so that the baked lighting there can be sampled (object_surface_lighting.cpp). */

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

/* The triangles that cover one part of the collision geometry: count triangle references from first on, in
   the geometry of the cluster. A collision gives the index of its range. */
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

/* the vertices of a section, which start at offset in data */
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

/* The result of a collision query, as read here. type is 1 for a hit on the level itself and 3 for one on an
   instance of its geometry. Some fields are read by their offsets: the object at 0x40, its region at 0x44,
   its node at 0x46, the key of its collision bsp at 0x48 and the flags of the surface at 0x58. */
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

/* The triangle found. u and v are the weights of its second and third corner at the point. For a triangle of
   an object, some fields are set by their offsets: the object at 8, its render model at 0xc, its animations
   at 0x10, the section at 0x14, the region at 0x1c and the node of the last corner at 0x2c. */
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

/* Whether there is a lightmap for the loaded structure bsp: its first entry must hold data, and the value at
   4 in it must be the one that the structure has at 8. */
static __forceinline bool structure_bsp_collision_available()
{
    return g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section &&
        *(long const *)((byte const *)g_level_baked_lighting->bsp + 0x1c) != NONE &&
        *(long const *)((byte const *)g_level_baked_lighting->bsp + 4) == *(long const *)((byte const *)g_loaded_level_section + 8);
}

// Finds the triangle at a collision point. On an object with lightmap models it is one of the object's render
// model. For any other object the level is searched up to 1 unit straight below the point. Scenery whose
// lightmap policy is not 2 gives nothing.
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

/* the parts of a section, each a range of its strip indices (the same types as in resource_requests.cpp) */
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

/* Copies the position of a vertex. It fails if the section has no vertex data or the index is out of
   range. */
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
		/* An empty statement, written this way to match the original's code. */
		do {} while (false);
	}

#if GAME_BUILD
	/* The original has one flag for the corners of all triangles and only ever sets it to true. Once a corner
	   has been read, a later one that cannot be read keeps its point from the triangle before. The PC version
	   spells this out. */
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

/* the object that was hit, read anew at each use to match the original's code */
#define COLLISION_OBJECT_14A8E0 (*(long *)((byte const *)collision + 0x40))

// Finds the triangle of an object's render model at a collision. The section is the one that the hit region
// shows now. The point is first moved with the hit node, from where the node is now to its place in the
// model, since the vertices are stored that way. The triangle must belong to the hit node and lie in the
// plane of the hit. The search for the part comes before part_offset is set, so it finds nothing and
// part_index is always 0. The bounds are read early and lookup is used through a pointer to match the
// original's code.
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

/* Follows a line to what it hits first and finds the triangle there. With include_objects the line can hit
   any object that has lightmap models, else only scenery and machines. Behind an object without such models
   it goes on to the level. When a surface with flag 1 gives no triangle, the line is tried again from a start
   moved by 2 percent of its length, at most twice. probe gets the start of the last try. Scenery is left out
   as in lightmap_triangle_from_collision. The value passed for excluded is never read. The parameter only
   serves as a variable, to match the original's code. */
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
