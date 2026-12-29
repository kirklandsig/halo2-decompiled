// @flags /O2 /arch:SSE /Gr
/* Scatters particles across a shattered surface and plays its optional sound.
   Start at breakable_surface_play_effects. It follows shared edges from the hit face, lays a grid on each
   matching face and sends particles away from the damage. It places the sound at the center of the
   combined bounds. */

#include "base_definitions.h"
#include "layout_checks.h"
#include "globals.h"
#include "damage.h"
#include "floor_to_long.h"
#include "effects.h"
#include "sound_sources.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "quaternion_and_segment_math.h"
#include "camera_storage.h"
#include "structure_geometry.h"
#include "matrix_transform.h"
#include "projection_axis.h"
#include "box_points.h"
#include <float.h>
#include <math.h>
#include "breakable_surface_effects.h"
#include "material_impact_response.h"
#include "breakable_surface_groups.h"
#include "record_pool.h"
#include "view_projection_and_weather.h"
#include "particle_simulation_and_rendering.h"
#include "vector3d_compression.h"
#include "sound_play_requests.h"
#include "polygon2d_geometry.h"
#include "structure_cluster_portals.h"
#include "sound_level_constants.h"
#include "port_differences.h"

#define CEILING(n,ceiling) ((n)>(ceiling)?(ceiling):(n))
// The PIN of value_limits.h gives other code here.
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : CEILING((n),(ceiling)))

enum
{
	k_maximum_shattered_surfaces = 1024,
	k_maximum_surface_vertices = 8
};

#define k_minimum_particle_spacing 0.0001f
#define k_default_particle_spacing 0.25f
#define k_maximum_particle_grid_extent 1000.0f // cells to either side of the grid's origin
#define k_particle_cell_jitter 0.75f // cells to either side of the grid point

// Turns the particles and the sound on. Level scripts can set it (entry 630 of
// g_hs_external_global_definitions_table in hs_script_execution.cpp).
bool g_breakable_surface_effects_enabled = true;

// The collision BSP divides space with planes. The walk uses its faces, edges and vertices.
// s_collision_mesh_view and its parts are a view of s_bsp_collision_tree with a signed plane index, an array for
// the edge sides and a long for the vertex's first edge. The walk needs an unsigned first edge on each surface.
struct s_collision_surface
{
	short plane_index;
	word first_edge_index;
	byte flags;
	byte breakable_index;
	short material_index;
};

struct s_collision_edge
{
	word endpoints[2];
	word next_edge_indices[2];
	short side_surfaces[2];
};

struct s_collision_vertex
{
	point3f position;
	long first_edge_index;
};

struct s_collision_mesh_view
{
	byte nodes_planes_and_leaves[offsetof(s_bsp3d, surface_count)];
	long surface_count;
	s_collision_surface *surfaces;
	long edge_count;
	s_collision_edge *edges;
	long vertex_count;
	s_collision_vertex *vertices;
};

// Fragments move both along the impact direction and away from the damage origin.
// Each speed has its own radius and falloff exponent.
struct s_damage_breaking_effect
{
	real forward_velocity;
	real forward_radius;
	real forward_exponent;
	real outward_velocity;
	real outward_radius;
	real outward_exponent;
};

// The damage effect tag, in which the breaking effect follows the part that damage.h describes.
struct s_damage_effect_view
{
	byte damage_tag_bytes[sizeof(s_damage_definition)];
	s_damage_breaking_effect breaking_effect;
};

CHECK_SIZE(s_collision_surface, 8);
CHECK_SIZE(s_collision_edge, 0xc);
CHECK_SIZE(s_collision_vertex, 0x10);
CHECK_SIZE(s_collision_mesh_view, 0x40);
CHECK_OFFSET(s_damage_effect_view, breaking_effect, 0xb0);

// Projects a point to two dimensions by dropping its coordinate on axis. side sets the order of the other two.
// The function is defined in decal_placement.cpp.
inline void decal_flatten_point(real const *point, short axis, bool side, point2f *out);

// Emits particles across a shattered surface and plays its optional sound at the center of the combined bounds.
// surface_index selects the hit face. breakable_index is the bit number that identifies the breakable surface.
// The search follows shared edges to faces with that bit number and the hit face's material.
// An instance_index of NONE selects the structure itself.
// @retail 0x184440
void __stdcall breakable_surface_play_effects(long instance_index, long breakable_index, s_surface_shatter_event const *event, long surface_index)
{
	long surfaces[k_maximum_shattered_surfaces];
	point3f points[k_maximum_surface_vertices];
	point2f projected_points[k_maximum_surface_vertices];
	box3f bounds;

	if (!g_breakable_surface_effects_enabled)
		return;

	/* Select the structure or instanced geometry collision BSP and resolve the breakable surface tag. */
	s_structure_bsp_tag const *structure = g_loaded_level_section;
	transform4x3f const *matrix;
	s_collision_mesh_view const *bsp;

	if (instance_index == NONE)
	{
		bsp = (s_collision_mesh_view const *)g_structure_collision_bsp;
		matrix = NULL;
	}
	else
	{
		bsp = (s_collision_mesh_view const *)&structure->instance_definitions[structure->instances[instance_index].definition_index].bsp;
		matrix = &structure->instances[instance_index].transform;
	}

	s_collision_surface const *first_surface = &bsp->surfaces[surface_index];
	long material_index = first_surface->material_index;
	s_global_material const *material = (s_global_material const *)
		global_material_get(structure->collision_materials[first_surface->material_index].bsp_material_index);

	if (material->breakable_surface_tag_index == NONE)
		return;

	s_breakable_surface_tag *definition = TAG_GET(s_breakable_surface_tag, material->breakable_surface_tag_index);
	short surface_cursor = 0;
	bounds.x0 = FLT_MAX;
	bounds.x1 = -FLT_MAX;
	bounds.y0 = FLT_MAX;
	bounds.y1 = -FLT_MAX;
	bounds.z0 = FLT_MAX;
	bounds.z1 = -FLT_MAX;
	surfaces[0] = surface_index;
	short surface_count = 1;

	/* Flood-fill connected surfaces with the same breakable index and material. */
	while (surface_cursor < surface_count)
	{
		long surface = surfaces[surface_cursor++];
		s_collision_surface const *collision_surface = &bsp->surfaces[surface];
		box2f extents = { FLT_MAX, -FLT_MAX, FLT_MAX, -FLT_MAX };
		plane3f plane;

		bsp3d_get_plane((s_bsp3d const *)bsp, collision_surface->plane_index, &plane);
		if (matrix)
			matrix_transform_plane(matrix, &plane, &plane);

		/* Walk the surface's edge ring to collect its vertices and queue matching neighbors. */
		short axis = vector3f_projection_axis(&plane.n);
		bool positive = plane.n.n[axis] > 0.0f;
		long edge_index = collision_surface->first_edge_index;
		long point_count = 0;

		do
		{
			s_collision_edge const *edge = &bsp->edges[edge_index];
			bool side = edge->side_surfaces[1] == surface;
			long adjacent = edge->side_surfaces[!side];

			PORT_BREAK_IF(point_count >= k_maximum_surface_vertices); // the console writes a ninth corner past the end
			points[point_count] = bsp->vertices[edge->endpoints[side]].position;
			if (matrix)
				matrix_transform_point(matrix, &points[point_count], &points[point_count]);
			decal_flatten_point(points[point_count].n, axis, positive, &projected_points[point_count]);
			++point_count;
			for (long k = 0; k < surface_count; ++k)
			{
				if (surfaces[k] == adjacent)
				{
					adjacent = NONE; /* already on the list */
					break;
				}
			}
			PORT_SET_IF(surface_count >= k_maximum_shattered_surfaces, adjacent, NONE); // the same with one more surface
			if (adjacent != NONE && bsp->surfaces[adjacent].breakable_index == breakable_index &&
				bsp->surfaces[adjacent].material_index == material_index)
				surfaces[surface_count++] = adjacent;
			edge_index = edge->next_edge_indices[side];
		}
		while (edge_index != collision_surface->first_edge_index);

		// The grid of the hit face starts at the damage origin, projected onto the face. Those of its
		// neighbors start at a vertex.
		point3f origin;
		if (surface == surface_index)
			point_offset_along_vector(&event->origin, &plane.n, 0.0f - plane_distance_to_point(&plane, &event->origin), &origin);
		else
			origin = points[0];

		vector3f u_axis;
		vector3d_from_points3d(&points[0], &points[1], &u_axis);
		normalize3d(&u_axis);
		vector3f v_axis;
		cross3f(&plane.n, &u_axis, &v_axis);

		plane3f u_plane;
		plane3f_from_normal_and_point(&u_plane, &u_axis, &origin);
		plane3f v_plane;
		plane3f_from_normal_and_point(&v_plane, &v_axis, &origin);

		// Measure this grid in the plane and the whole break in world space.
		for (long j = 0; j < point_count; ++j)
		{
			point3f const *point = &points[j];
			point2f offsets;
			offsets.x = plane_distance_to_point(&u_plane, point);
			offsets.y = plane_distance_to_point(&v_plane, point);

			box2f_include_point(&extents, &offsets);
			box3f_include_point(&bounds, point);
		}

		/* Emit particles at jittered grid samples inside the surface for each particle effect. */
		for (long j = 0; j < definition->particle_effect_count; ++j)
		{
			s_effect_particle_system_definition *effect = &definition->particle_effects[j];

			if (effect->tag_index == NONE || !particle_object_for_tag(effect->tag_index) || effect->emitter_count <= 0)
				continue;
			long system_index = particle_system_create(effect, NONE, material->breakable_surface_tag_index, (short)j, NONE);

			if (system_index == NONE)
				continue;

			s_particle_system_datum *system = DATUM(g_particle_system_pool, s_particle_system_datum, system_index);
			real spacing = definition->particle_spacing;

			if (fabs(spacing) < k_minimum_particle_spacing)
				spacing = k_default_particle_spacing;
			system->set_location(&event->location);

			// Round inward to keep grid points inside the bounds. The default spacing makes the else unreachable.
			short_rectangle2d cells;
			if (spacing != 0.0f)
			{
				real scale = 1.0f / spacing;

				/* The parentheses around the scaled bounds are there to match the original's code. */
				cells.left = (short)real_ceiled_to_long(PIN((scale * extents.x0), -k_maximum_particle_grid_extent, k_maximum_particle_grid_extent));
				cells.top = (short)real_ceiled_to_long(PIN((scale * extents.y0), -k_maximum_particle_grid_extent, k_maximum_particle_grid_extent));
				cells.right = (short)floor_to_long_inline(PIN((scale * extents.x1), -k_maximum_particle_grid_extent, k_maximum_particle_grid_extent));
				cells.bottom = (short)floor_to_long_inline(PIN((scale * extents.y1), -k_maximum_particle_grid_extent, k_maximum_particle_grid_extent));
			}
			else
			{
				if (surface != surface_index)
					continue;
				cells.bottom = 0;
				cells.right = 0;
				cells.top = 0;
				cells.left = 0;
			}

			// Jitter each sample before testing it against the face polygon.
			for (short y = cells.top; y <= cells.bottom; ++y)
			{
				for (short x = cells.left; x <= cells.right; ++x)
				{
					point3f point = origin;
					point2f jitter;

					jitter.x = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, -k_particle_cell_jitter, k_particle_cell_jitter);
					jitter.y = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, -k_particle_cell_jitter, k_particle_cell_jitter);
					point_offset_along_vector(&point, &u_plane.n, ((real)x + jitter.x) * spacing, &point);
					point_offset_along_vector(&point, &v_plane.n, ((real)y + jitter.y) * spacing, &point);
					point2f projected;
					decal_flatten_point(point.n, axis, positive, &projected);

					if (!polygon2d_is_point_inside(projected_points, (short)point_count, &projected, 0.0f))
						continue;

					/* Compute outward and forward breaking velocities from the damage effect tag. */
					vector3f velocity = *g_real_math_zero_vector3d;
					s_damage_breaking_effect const *breaking = &TAG_GET(s_damage_effect_view, event->definition_index)->breaking_effect;
					vector3f offset;
					vector3d_from_points3d(&event->origin, &point, &offset);
					real distance = normalize3d(&offset);

					if (breaking->outward_radius > 0.0f)
					{
						real outward = PIN(1.0f - distance / breaking->outward_radius, 0.0f, 1.0f);

						if (breaking->outward_exponent != 0.0f)
							outward = (real)pow(outward, breaking->outward_exponent);
						vector3f_add_scaled(&velocity, &offset, outward * breaking->outward_velocity, &velocity);
					}

					if (breaking->forward_radius > 0.0f)
					{
						real forward = PIN(1.0f - distance / breaking->forward_radius, 0.0f, 1.0f);

						if (breaking->forward_exponent != 0.0f)
							forward = (real)pow(forward, breaking->forward_exponent);
						vector3f_add_scaled(&velocity, &event->direction, forward * breaking->forward_velocity, &velocity);
					}

					particle_system_emit_particle(system, &point, &velocity);
				}
			}
		}
	}

	/* Play the shatter sound at the center of the combined bounding box. */
	if (definition->sound_tag_index != NONE)
	{
		s_sound_position sound;

		box3f_center(&bounds, &sound.position);
		sound.compressed_forward = vector3d_compress(g_real_math_forward3d);
		sound.velocity = *g_real_math_zero_vector3d;
		sound.location = event->location;
		sound_play_at_position(&sound, g_math_real_one, definition->sound_tag_index);
	}
}
