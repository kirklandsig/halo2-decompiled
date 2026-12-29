// Test how many surfaces and corners the game uses when it makes the pieces that fly as a surface breaks.
// The game follows edges to neighboring surfaces and has room for 1,024 surfaces in all.
// Both the effect and the collision query take at most 8 corners from a surface, even if it has more.
// @with src/physics/collision_bsp_queries.cpp

#include "../../../src/effects/breakable_surface_effects.cpp"
#include "../../../include/physics/collision_shape_tests.h"
#include "../../../include/physics/collision_bsp_queries.h"
#include "../network_limits/limits.h"

enum { GLASS = 0, SURFACES = k_maximum_shattered_surfaces + 2, CORNERS = 12, ROOM = k_prism_vertex_limit };

s_structure_bsp_tag *g_loaded_level_section;
s_bsp3d *g_structure_collision_bsp;
s_tag_instance *g_tag_instances;
s_tag_header_globals *g_globals_tag;

static long surfaces_seen, corners_seen;
plane3f *__fastcall bsp3d_get_plane(s_bsp3d const *, long, plane3f *plane)
{
	surfaces_seen++;
	plane->n.i = plane->n.j = plane->d = 0.0f;
	plane->n.k = 1.0f;
	return plane;
}
void __fastcall decal_flatten_point(real const *, short, bool, point2f *) { corners_seen++; }

static s_collision_mesh_view level_bsp;
static s_collision_surface surfaces[SURFACES];
static s_collision_edge edges[SURFACES * CORNERS];

/* A row of surfaces with so many corners each. The first edge of each leads to the next one. */
static void make_row(long count, long corners)
{
	for (long i = 0; i < count; i++)
	{
		surfaces[i].first_edge_index = (word)(i * corners);
		for (long j = 0; j < corners; j++)
		{
			s_collision_edge *edge = &edges[i * corners + j];

			edge->next_edge_indices[0] = (word)(i * corners + (j + 1) % corners);
			edge->side_surfaces[0] = (short)i;
			edge->side_surfaces[1] = (short)(j == 0 && i + 1 < count ? i + 1 : NONE);
		}
	}
}

/* Runs the break effect code starting at the first surface of such a row. */
static void break_row(long count, long corners)
{
	static s_surface_shatter_event hit;

	make_row(count, corners);
	surfaces_seen = corners_seen = 0;
	breakable_surface_play_effects(NONE, 0, &hit, 0);
}

static void port_test(void)
{
	static s_structure_bsp_tag level;
	static s_collision_vertex vertices[1];
	static s_tag_instance tags[1];
	static s_tag_header_globals globals;
	static s_global_material glass;
	point3f corners[CORNERS];

	tags[GLASS].bytes = memory_before_a_wall(sizeof(s_breakable_surface_tag));
	((s_breakable_surface_tag *)tags[GLASS].bytes)->sound_tag_index = NONE;
	glass.breakable_surface_tag_index = GLASS;
	globals.materials = (byte *)&glass;
	globals.material_count = 1;
	g_globals_tag = &globals;
	level.collision_materials = (s_collision_material_entry *)memory_before_a_wall(sizeof(s_collision_material_entry));
	level_bsp.surfaces = surfaces;
	level_bsp.edges = edges;
	level_bsp.vertices = vertices;
	g_loaded_level_section = &level;
	g_structure_collision_bsp = (s_bsp3d *)&level_bsp;
	g_tag_instances = tags;

	break_row(3, ROOM);
	limit_check(surfaces_seen == 3 && corners_seen == 3 * ROOM, "3 surfaces of 8 corners break as one");
	break_row(k_maximum_shattered_surfaces, 3);
	limit_check(surfaces_seen == k_maximum_shattered_surfaces, "1,024 surfaces break as one");
	break_row(SURFACES, 3);
	limit_check(surfaces_seen == k_maximum_shattered_surfaces, "of 1,026 surfaces the first 1,024 break");
	break_row(1, CORNERS);
	limit_check(corners_seen == ROOM, "of a surface with 12 corners the first 8 count");
	limit_check(collision_bsp_get_surface_vertices((s_bsp3d const *)&level_bsp, 0, corners) == ROOM,
		"so they do for a crate that lies on it");
}
