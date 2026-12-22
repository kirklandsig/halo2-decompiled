// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_17D9A0.CPP: decal placement and rendering (0x17d9a0 onwards) */

#include "unknown_11c920.h"
#include "vector_products.h"
#include "vector2f_products.h"
#include "segment_sphere.h"
#include "unknown_0259d0.h"
#include "normalize3d.h"
#include <float.h>
#include "globals.h"
#include "unknown_03bcb0.h"
#include "unknown_1428b0.h"
#include <string.h>
#include <math.h>

#include "cluster_marks_storage.h"
short __stdcall function_14a5b0(short cluster_index, point3f const *point, real radius, short maximum_count, short *clusters);

struct s_decal_cluster_17e490
{
	byte unknown00[0x98];
	long count;
	short *indices;
	byte unknowna0[0x10];
};

struct s_decal_bound_17e490
{
	byte unknown00[0x34];
	short mesh_index;
	byte unknown36[6];
	point3f center;
	real radius;
	byte unknown4c[0xc];
};

struct s_decal_bsp_17e490
{
	byte unknown00[0xa0];
	s_decal_cluster_17e490 *clusters;
	byte unknowna4[0x98];
	byte *meshes;
	byte unknown140[4];
	s_decal_bound_17e490 *bounds;
};

// @retail 0x17e490
long function_17e490(long excluded, short cluster_index, point3f const *point, real radius, long maximum_count, s_decal_bound_17e490 **output)
{
	short clusters[512];
	short count = 0;
	if (cluster_index != NONE)
	{
		if (radius > 0.0f)
		{
			g_4e7414++;
			g_4e7411 = true;
			count = function_14a5b0(cluster_index, point, radius, 512, clusters);
			g_4e7411 = false;
		}
		else
		{
			count = 1;
			clusters[0] = cluster_index;
		}
	}
	if (count > 512)
		count = 512;
	long cluster_count = count;
	long result = 0;
	dword visited[32];
	memset(visited, 0, sizeof(visited));
	if (excluded != NONE)
		visited[excluded >> 5] |= 1 << (excluded & 31);
	for (long i = 0; i < cluster_count; ++i)
	{
		s_decal_cluster_17e490 *cluster = &((s_decal_bsp_17e490 *)g_4e0348)->clusters[clusters[i]];
		for (long j = 0; j < cluster->count; ++j)
		{
			long index = cluster->indices[j];
			dword bit = 1 << (index & 31);
			if (!(visited[index >> 5] & bit) && result < maximum_count)
			{
				s_decal_bound_17e490 *bound = &((s_decal_bsp_17e490 *)g_4e0348)->bounds[index];
				real total_radius = bound->radius + radius;
				real x = point->x - bound->center.x;
				real y = point->y - bound->center.y;
				real z = point->z - bound->center.z;
				real distance = x * x;
				distance += z * z;
				distance += y * y;
				if (distance <= total_radius * total_radius)
				{
					output[result++] = bound;
					visited[index >> 5] |= bit;
				}
			}
		}
	}
	return result;
}

struct s_decal_mesh_face
{
	short plane_index;
	word first_edge;
	byte unknown04[4];
};

struct s_decal_quad_17d9a0
{
	transform4x3f matrix;
	box2f bounds;
	plane3f plane;
	short axis;
	bool positive;
	byte unknown57;
	point2f corners[4];
	vector2f edges[2];
	real inverse_determinant;
};

short function_120850(vector3f const *v);

inline void point2f_set(point2f *point, real x, real y);

/* the quad corner at (bounds[x], bounds[y]) on the matrix's forward/left plane */
PRIVATE inline real *decal_corner_point_17d9a0(transform4x3f const *matrix, real const *bounds, long x, long y, real *point)
{
	point[0] = matrix->forward.i * bounds[x] + matrix->left.i * bounds[y] + matrix->position.x;
	point[1] = matrix->left.j * bounds[y] + matrix->forward.j * bounds[x] + matrix->position.y;
	point[2] = matrix->forward.k * bounds[x] + matrix->left.k * bounds[y] + matrix->position.z;
	return point;
}

/* drops the axis the plane faces: the two remaining coordinates, in the table's order */
inline void decal_project_point_17d9a0(real const *point, short axis, bool side, point2f *out)
{
	point2f_set(out, point[g_440b94[axis * 2 + side][0]], point[g_440b94[axis * 2 + side][1]]);
}

/* the plane through a point with the given normal */
PRIVATE inline void decal_plane_17d9a0(plane3f *plane, vector3f const *normal, point3f const *point)
{
	plane->n = *normal;
	plane->d = dot3f(&plane->n, (vector3f const *)point);
}

// @retail 0x17d9a0
void function_17d9a0(transform4x3f const *matrix, real const *bounds, s_decal_quad_17d9a0 *quad)
{
	real point[3];
	quad->matrix = *matrix;
	quad->bounds = *(box2f const *)bounds;
	decal_plane_17d9a0(&quad->plane, &matrix->up, &matrix->position);
	quad->axis = function_120850(&quad->plane.n);
	quad->positive = ((real const *)&quad->plane.n)[quad->axis] > 0.0f;
	decal_project_point_17d9a0(decal_corner_point_17d9a0(matrix, bounds, 0, 2, point), quad->axis, quad->positive, &quad->corners[0]);
	decal_project_point_17d9a0(decal_corner_point_17d9a0(matrix, bounds, 1, 2, point), quad->axis, quad->positive, &quad->corners[1]);
	decal_project_point_17d9a0(decal_corner_point_17d9a0(matrix, bounds, 1, 3, point), quad->axis, quad->positive, &quad->corners[2]);
	decal_project_point_17d9a0(decal_corner_point_17d9a0(matrix, bounds, 0, 3, point), quad->axis, quad->positive, &quad->corners[3]);
	vector2d_from_points2d(&quad->corners[0], &quad->corners[1], (point2f *)&quad->edges[0]);
	vector2d_from_points2d(&quad->corners[0], &quad->corners[3], (point2f *)&quad->edges[1]);
	if (quad->edges[0].i * quad->edges[0].i + quad->edges[0].j * quad->edges[0].j > 0.0001f &&
		quad->edges[1].i * quad->edges[1].i + quad->edges[1].j * quad->edges[1].j > 0.0001f)
		quad->inverse_determinant = 1.0f / cross_product2d(&quad->edges[0], &quad->edges[1]);
	else
		quad->inverse_determinant = 0.0f;
}

struct s_decal_mesh_edge
{
	word vertices[2];
	word next_edges[2];
	short faces[2];
};

struct s_decal_mesh_vertex
{
	point3f position;
	byte unknown0c[4];
};

struct s_decal_mesh_view
{
	byte unknown00[0xc];
	plane3f const *planes;
	byte unknown10[0x18];
	long face_count;
	s_decal_mesh_face const *faces;
	long edge_count;
	s_decal_mesh_edge const *edges;
	long vertex_count;
	s_decal_mesh_vertex const *vertices;
};

// @retail 0x17d900
real function_17d900(s_decal_mesh_view const *mesh, long face_index, plane3f const *plane)
{
	s_decal_mesh_face const *face = &mesh->faces[face_index];
	real minimum = FLT_MAX;
	long edge_index = face->first_edge;
	s_decal_mesh_face const *first_face = face;

	do
	{
		s_decal_mesh_edge const *edge = &mesh->edges[edge_index];
		bool reverse = edge->faces[1] == face_index;
		real distance = (real)fabs(plane_distance_to_point(plane, &mesh->vertices[edge->vertices[!reverse]].position));

		if (!(distance > minimum))
			minimum = distance;
		edge_index = edge->next_edges[reverse];
	} while (edge_index != first_face->first_edge);
	return minimum;
}

struct s_decal_vertex_17dd80
{
	point3f position;
	point2f texture;
};

struct s_decal_output_17dd80
{
	s_decal_vertex_17dd80 vertices[1024];
	short vertex_count;
	short polygon_sizes[1024];
	short polygon_count;
};

struct s_decal_limits_17dd80
{
	real maximum_angle;
	real adjacent_angle;
	real radius_scale;
	long flags;
};

PRIVATE s_decal_limits_17dd80 const g_444a38[4] =
{
	{ 40.0f, 110.0f, 1.5f, 1 },
	{ 40.0f, 110.0f, 1.5f, 1 },
	{ 40.0f, 110.0f, 1.5f, 1 },
	{ 10.0f, 10.0f, 1.5f, 0 }
};
point2f g_55ec10[2][12];

struct s_bsp3d;
struct plane2f { vector2f n; real d; };
plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
real function_11cf50(vector3f const *a, vector3f const *b);
real *function_120790(real *out, real const *plane, real const *point, short axis, byte side);
short function_23a6f0(point2f *output, short count, point2f const *points,
	plane2f const *plane, short capacity, dword *point_mask, bool *clipped, real epsilon);

PRIVATE __forceinline void decal_add_adjacent_17dd80(s_decal_mesh_view const *mesh, s_decal_mesh_edge const *edge,
	bool reverse, point3f const *start, s_decal_quad_17d9a0 const *quad, real radius, short mode, long *adjacent, short *count)
{
	if (*count < 1024)
	{
		point3f const *end = &mesh->vertices[edge->vertices[reverse]].position;
		vector3f direction;
		vector3d_from_points3d(start, end, &direction);
		if (function_11e5e0(start, &direction, &quad->matrix.position, g_444a38[mode].radius_scale * radius))
		{
			long face = edge->faces[!reverse];
			short i = 0;
			while (face != NONE && i < *count)
			{
				if (adjacent[i] == face)
					face = NONE;
				++i;
			}
			if (face != NONE)
				adjacent[(*count)++] = face;
		}
	}
}

// score 296 (was 381): chaining bsp3d_get_plane's return pointer into function_11cf50 stops plane.n.{i,j,k} from
// hoisting across 0x120790 (1783/1799 B, +0x12, exact 432/432 insns, fr=0x5c, 0 lost); still differs on 0.00390625f
// hoisting across 0x120790, iteration carried in EDX across the back-edge, and the adjacent-face add layout.
// Earlier 381 (was 387; fast check with the file's matched functions and 0x22bbca): the angle test calls 0x17d900 before
// loading radius * 0.05f, as retail does (call at 0x17de1b, then `movss xmm1, [esp+0x84]` at 0x17de20); alone that is
// 387 -> 381. The 295 lead below needs `inline` on 0x120790's definition as well, which is outside this lane's scope.
// Earlier: the 0x5c frame and entry registers agree. The secondary count is at ESP+0x18
// instead of ESP+0x1c. Earlier, in a full build with stand-in SDK headers, retail computes the projection table index (axis *
// 2 + positive) at each projection, with the side as a by-value bool (0x143-0x161 for the first vertex, 0x180-0x199
// for the current one); the projection is an inline helper called for both. Left: frame 0x58 against retail's 0x5c,
// face_index in edi (retail esi), mesh in esi (retail ebx).
// M3 lane 13 r163 (h2m fast with 0x17e670, 0x17fd20 and the callees; plain check 400): kept, 423 -> 400 and frame 0x5c as
// retail's: the file's existing decal_project_point_17d9a0 at both projections in place of a second copy of it, the
// first vertex passed without its one-use pointer, and 0x11cf50 given the face plane first (retail's call passes the
// quad normal in EAX and the plane in ECX; 0x11cf50 is symmetric); the edge direction through the existing
// vector3d_from_points3d (same code). Steps: the 0x11cf50 order alone 433 (1821 B), with the 0x17d900 call ahead of
// `radius * 0.05f` 433; the helper alone 435 (1805 B), with both 449; the helper and no `first` pointer 408. On the kept
// body: the call-first comparison 400 (same count; retail's order there); the vertex's one-use pointer dropped too 438
// (frame back to 0x58); the normal offset through vector3f_add_scaled 400 (same code); `face_index == edge->faces[1]` 400
// (same code). Left: the quad normal's address in EBX (retail EDI), face_index EDI and mesh ESI (retail ESI and EBX);
// in the loop the vertex pointer ranks 254 and takes ECX ahead of the first projection's temporaries, so `reverse` gets
// EBX where retail has vertex ESI, edge EDI, polygon_points EBX and `reverse` in DL with its home in the dead `mode`
// slot; the output loop keeps the plane normal and the 1/256 constant in registers across 0x120790 where retail reloads
// them after each call (a callee register-set question). A forced-ranking search found no single decision below 400
// (the adjacent block's start pointer in ESI 428, the vertex in ESI 405).
// M3 lane 7 r235 (plain checks; the reduced image builds this function at 403-409 and 1783 B, so it is not used):
// kept, 400 -> 387 at retail's 1799 B: the adjacent-face helper takes the edge's start vertex from its caller (the
// clipping loop passes its `vertex`, the gather loop the same element address): retail reads the start through the
// clipping loop's vertex register after the clip call, with no new vertex-table load, and the gather loop forms it
// ahead of the count test. That gives retail's homes (face_index ESI, mesh EBX, the quad normal's address EDI) and
// frame. Lead (an evaluation-order swap, kept only with a match): the 0x17d900 call first in the comparison
// (`function_17d900(...) < radius * 0.05f`, retail's order: the call, then the radius load) 381. Left: the loop's
// iteration count stays in EDX from the latch into the loop top (retail re-reads it from its slot, and its slot sorts
// third where ours sorts sixth), the head's edge/faces loads in another order, and the output loop keeping the plane
// normal and 1/256 in XMM3-6 across 0x120790 (retail reloads them after each call). Tried on the 381 lead: the
// increment last in the body 382; the previous-point copy ahead of the increment 381; the copy written per field 425
// (1778 B); the gather loop's start named like the clipping loop's `vertex` 381 (same code). Also kept: the clip
// edge's normalisation through the existing normalize2d_fast in place of its body written out (same code, 381 on the
// lead).
// M3 lane 11 r175 (the reduced image builds this function exactly, 387 at 1799 B, once 0x22bbca is listed with it: that
// file holds the point2f_set the projection inlines; without it the projection stays a call): retail lays the
// clipping loop's adjacent-face add (the store after the search loop) out after the output loop's preheader, where
// ours keeps it after the search loop (about 9 rows of positional shift); the gather loop's copy sits in place in both.
// Same code, layout unmoved: the search loop as a `for` 387; the helper with early returns for the count and the
// sphere test 387; the face started as NONE with the add after the sphere test 387. The projection ahead of the buffer
// selection 439 (1808 B), with the 0x17d900 call first 439. Re-measured: the call first in the comparison 381. Reading:
// a forced-ranking search that puts the iteration counter's latch piece first in an early pass gives 296 with retail's
// memory operands at the loop head (`cmp word ptr` on its slot); no single decision moves the add's layout. The XMM
// constants held across 0x120790 (retail reloads them after each call) look like a caller compiled without the
// callee's register summary.
// M3 lane 16 r199 (h2m fast, control 387; the lead also plain-checked). The reloads are a register-summary question
// and the callee is 0x120790: retail's caller treats every XMM register as lost across it, as callers do for an
// inline-declared callee that is kept out of line (0x120790 sits in the math helpers; 0x17d900, which sits ahead of
// this file's first function, looks like another). HELD lead, as a patch (it adds `inline` to an existing
// definition, the owner's decision): `inline` on 0x120790's definition 301, with the 0x17d900 call written first in
// the comparison 295 at 1783 B in the plain check (0x120790, its other caller 0x1689b0 and this file's matched
// functions all still MATCH): the output loop then reloads the plane normal and 1/256 after each call as retail and
// the radius product follows the 0x17d900 call. `inline` on 0x17d900's definition alone 417 (1815 B: with the radius
// product written first it is spilled across the call, retail computes it after), with a noinline declaration 417,
// both definitions inline 391, 0x17d900 inline with the call first 381, the call first alone 381. Left on the 295
// form: the iteration count's slot and its register across the latch, the loop head's edge and faces loads, the
// adjacent-face add's layout and retail's reload of mesh and face_index at the latch.
// M3 lane GA r38 (27 valid untried fast trials across 2 batches with 0x22bbca, control 387 at 1799/1799 B, 7/7 matched
// peers MATCH; body unchanged): same code (387): `iteration` at function scope, renaming `iteration`/`other_count`
// (proves `[esp+0x18..0x24]` are spill slots rather than name-ordered homes), `word iteration`, output loop using
// `points[i]` with inner `polygon_points`, `short &count` in `decal_add_adjacent_17dd80`, local `inline` on `0x120790`
// forward declaration only, `dot_product2d` for `clip.d`, `while` condition flip, `u` before `v`. Other trials:
// early-return `for` / `bool found` search loops 385 (1800 B; 379 with call-first compare, layout unmoved), `long
// iteration` 386 (1799 B; 380 with call-first compare), `length == 0.0f` first 389, `word edge_index` 393, inline 2D
// plane helper 406, `if (face != NONE)` wrapping search 407, `word iteration % 2` 409, `vector2d_from_points2d` for
// `clip.n` 420, zero-init `count`/`other_count` 427, `long point_count` 429, `iteration == 0` before `polygon_points`
// 439, `for` clipping loop 444, plain `inline` on `decal_add_adjacent_17dd80` 792 (out of line). Caching
// `s_decal_vertex_17dd80 *out_v = &output->vertices[output->vertex_count++]` scores 323 at 1767/1799 B only via
// diff alignment (retail reloads `output->vertex_count` at each field store and increments it last).
// M3 lane 1 r181 (fast screen with 0x22bbca and the file's matched functions, all MATCH; body unchanged). This frame keeps
// slot creation order (size, then slot references, then when a slot reaches its count); retail's order (count, face,
// iteration, the mode index temp, other_count) needs the iteration slot at four or more references, and ours has three
// because the counter stays in EDX from the latch into the loop top, where retail reads its slot twice: the frame
// follows that allocation, not a declaration. Tried: the increment last in the body 388; a vertices base local 433
// (1821 B); an edges base local 416 (1805 B); the next edge first at the latch 387; copy, next edge, increment 387.
// M3 lane 12 r203 (H2M_FAST with 0x22bbca and 0x120790 MATCH, control 387; aligned 131, 70 with registers masked):
// retail reads the edge's second face through base and index (`movsx eax, word [edx+ecx*4+0xa]`) and forms the edge
// pointer after it, where ours forms the pointer first. The reverse test read through `mesh->edges[edge_index]` ahead
// of the edge pointer 387 (same code); the edge bound as a const reference 387 (same code); the gather arm as `else if
// (gather)` with no early return 387 (same code); the start vertex's index as `reverse ? 0 : 1` 409. The held lead
// re-measured: 295 (1783 B; 0x1689b0 and 0x120790 still MATCH).
// M3 lane 4 r278 (fast screen with 0x22bbca, control 387; the 295 lead rebuilt 295 at 1783 B). Allocator reading: the
// counter's whole-loop piece is coloured in a late pass at priority 128 with EDX the only free register, so it stays in
// EDX from the latch into the loop head; the loop head's edge-table base (priority 216) takes EAX as the first free
// register, where retail has that base in EDX and the counter read from its slot. Tried: `points = polygon_points;`
// first at the latch 388; the buffer pointer declared inside the loop with the output loop reading the carried
// `points` 387 (same code); the normalisation tested without its `length` local 387 (same code); `current` declared
// at the top of the loop body 387 (same code); the counter declared last among the loop's locals 390.
// M3 lane 13 r175 (fast screen with 0x22bbca, 0x120790, 0x17d900, 0x17e670 and 0x17fd20; control 387). Rank reading of
// the loop head: the edge pointer's sum sorts the scaled edge index (the 17th symbol) ahead of the edge-table load (through
// mesh, the 11th), so the index dies before the table base is loaded and the base takes EAX; retail loads the base first
// (EDX, the index still live in EAX), which the sort gives only with the index numbered no more than two after mesh.
// Same code each (387): one edge index for both walks declared after the face pointer, after the counts, first of all,
// or after the angle (a bare declaration does not renumber); the edge through a file-local forceinline accessor
// (mesh, edge index) in both walks, in the clipping loop only, or taking (edge index, mesh); the reverse flag through a
// forceinline helper (mesh, edge index, face index) ahead of the edge pointer.
// M3 lane 4 r280 (H2M_FAST with 0x22bbca and 0x120790, both MATCH; control 387). Frame packer reading: retail's cells
// run count, face, iteration, the mode-index temp, other_count; here the counter has three references (EDX carries
// it from the latch into the loop head), so it sorts behind other_count and the temp. One edge index for both walks
// initialised from the face's first edge right after the face pointer 393 (1781 B: the first edge is then read once),
// just ahead of the plane lookup 385 (1781 B), after the angle 393 (1781 B); the first-pass test as `!iteration` 387,
// the counter initialised ahead of the edge index 387 (same code each).
// M3 lane GA r42 (18 untried fast trials across 2 batches on exact fast list, control 387 at 1799/1799 B, +0x4a, al
// 180, mk 43; body unchanged): same code (387): `long edge_index = NONE` / `0` at entry or after `face` (dead-store
// eliminated before symbol numbering; with reverse indexed ahead of `edge` 387; with call-first compare 381), `limits`
// pointer, `clipped && gather`, nested `if (gather) { if (clipped) ... }`, pointer `+` arithmetic, loop-local `edges`
// / `edges`+`vertices` pointers (`381` with call-first), and output UV via `vector2d_from_points2d` +
// `cross_product2d`. Other trials: `short edge_index` 394 (1799 B, al 187, mk 48); `long i` in output loop 397 (1781
// B); `i < *count && face != NONE` 391 (1803 B); separated post-increments 390 (1800 B, al 170); `if (gather)` moved
// ahead of `face` with `edge_index = NONE` 331 (1803/1799 B, +0x12, al 208, mk 55: positional shift from dropping the
// 2-byte loop-top jump, though `mesh->edges` then precedes `edge_index * 3` in ECX while `iteration` stays in EDX;
// not kept).
// The 0x5c frame agrees. The secondary count takes the retail iteration slot at ESP+0x18. First edge by face sentinel 414;
// destination from input, or carried next buffer 415/422; initial endpoint before the walk 437;
// projecting into the carried endpoint 387. Indexing the mask from its low bit 387, emitting a point
// span 395, writing through one destination vertex 415, testing secondary capacity first 394.
// M3 lane GB r44 (30 fast trials + 2 diag with 0x22bbca/0x120790/0x17d900/0x17d9a0/0x17e490/0x17ed70 MATCH; control
// 387 at 1799/1799 B, al 131, mk 70; body unchanged): calling existing 0x120810 gives 371 at 1799 B only via 1-insn
// positional shift from byte vs bool side (al rises 131 -> 134, mk 70 -> 75; retail shows bool side, not kept).
// Structural finding: writing the 2D clip-plane setup with the matched 0x239b80 `bool valid` pattern (405 at 1815 B,
// al 116, mk 55; + call-first 399 at al 112, mk 51; negated valid 387 at mk 65) or as a `plane2d_from_points2d`
// forceinline helper (406 at 1815 B, al 93, mk 47; same with early return or i-first dot; + 0x120810 368 at al 95,
// mk 50) moves the out-of-line adjacent-face-add block (0x17e192) to retail's exact position after the output
// preheader and matches all 122 insns from current projection through normalize2d_fast, 0x23a6f0 and adjacent-face
// add verbatim (+16 B padding only from 0x120790 XMM hoisting). Combined diagnostic with lane 16 r199's held `inline`
// on 0x120790 + call-first reaches 376 at exact 1799/1799 B, 434/432 insns, al 63, mk 28 (0x16a8e0 unchanged at 551,
// all 7 matched peers MATCH; without call-first 382 at al 67, mk 32), leaving only loop-head iteration/edges and u.
// Other trials: direct mesh->edges[edge_index] in clip / both / +call-first 533/578/532 (fr 0x64); edge_index param
// to adjacent helper 475 (fr 0x60); adjacent helper returning count 436; `if (face != NONE)` for-break 385; short
// face 434; face_index param 440 (fr 0x58); `for (short iteration = 0;;)` 414; direct xy/yx projection 387/385
// (breaks 0x17d9a0); dword edge_index, vector3f_add_scaled offset, first_face copy, vertex_index local,
// vector2d_from_points2d + cross_product2d UV (u-first or v-first) all 387 (same code; reversed cross 395, direct
// UV stores 387, point2f_set UV 400); clip.n.j before i 388; long reverse 434 (fr 0x58).
// M3 lane GA r49 (33 valid fast trials across 3 batches with 0x22bbca/0x120790/0x17d900/0x17d9a0/0x17e490/0x17ed70/
// 0x14a300/0x11cf50 MATCH; control 387 at 1799/1799 B, +0x4a, al 119, mk 72; body unchanged): structural finding:
// `(iteration & 1) ? g_55ec10[1] : g_55ec10[0]` spills `iteration` out of EDX into retail's `[esp+0x18]` (`cmp word ptr
// [esp+0x18], 0`) and immediately flips the loop head to retail's exact `mov edx, [mesh+0x34]; lea ecx, [eax+eax*2];
// movsx eax, word [edx+ecx*4+0xa]; lea edi, [edx+ecx*4]; mov ecx, [mesh+0x3c]` without changing `edge_index` or `mesh`
// (414 at 1811 B from the ternary branch), proving the loop-head diff follows `iteration` staying in EDX across the
// back-edge rather than `edge_index` symbol rank. Other trials: `edge_index` declared after `iteration`/`points`/
// `point_count`/`point_mask` (with or without `previous`/`polygon_points` or `max_angle`) 392 (+ call-first 386; +
// `long iteration` 391; + `plane2d_from_points2d` 411/405 at al 85/81); `polygon_points` after `reverse` 330 (positional
// only, +0x3, al 166, mk 101; before `edge` 397; + `plane2d_from_points2d` 324 at al 125, mk 74); `plane2d_from_points2d`
// + `long iteration` 406 (al 81, mk 48; + call-first 400 at al 77, mk 44), + indexed `reverse` 406, + `long other_side`
// 406; `bool other_side` 403 (fr 0x58); `edges` inside `then` 418 (fr 0x60); signed `iteration % 2` 409; direct
// position offset without pointer 425; `iteration++ == 0` 394; same code (387): `max_angle` local, `else` arm first,
// `long other_side`, unary `-` on `v`, `inverse_determinant` first, `edges[1].j * x`, output `point` ptr, `face` ref,
// separated `polygon_count++`, latch `point_count > 0` first (al 127), `else if (gather) ... else return;`, whole-body
// `if (face_index != NONE)`, `(dword)iteration % 2`.
// M3 lane 12 r212 (fast screen with 0x22bbca, 0x120790, 0x1689b0, 0x17d900, 0x17d9a0, 0x17e490 and 0x17ed70, MATCH each
// run; control 387): the held lead (`inline` on 0x120790, the 0x17d900 call first) re-measured 295 (1783 B); with the
// clip plane as the 0x239b80-style valid flag 375 (1799 B, masked 36); with GA r49's plane-from-points __forceinline
// helper instead 376 (1799 B, aligned 63, masked 28). On that 376 form: the reverse test read through
// `mesh->edges[edge_index]` 376; the counter as `long` 373; the edge index declared after the counter 381; the
// previous-point copy ahead of the step 376; u written `edges[1].j * x` 376; unused initialised locals ahead of the edge
// index (diagnostic) 376. One edge index for both walks initialised after the face pointer 435 (1781 B; 393 on this
// body). Allocator reading on the 376 form: the counter's loop piece ranks 128 (loop head +96, latch +24, entry +14) and
// is coloured late into EDX, the only free register; retail's head holds the edge table's base in EDX (loaded while the
// index is still live), so its counter has no register there and is read from its slot. Body unchanged.
// M3 lane 6 r270 (fast screen with 0x22bbca and 0x120790, both MATCH each run; control 387). Re-measured: the held lead
// with the 0x17d900 call first 295 (1783 B); with the clip plane as a valid-flag block 375, with a forceinline
// plane-from-points helper instead 376 (1799 B, 63 aligned rows, 42 with registers masked). Allocator reading on the 376
// form: the head's edge-table base is coloured at priority 96 with EAX, EDX and ESI free and takes EAX; a forced decision
// giving it EDX (retail's) leaves 363 with the instruction distance down from 91 to 62 and the head in retail's order,
// and one giving the reverse flag ECX 276; one giving the other-side index EDX or ECX 215/216 (the counter then has no
// free register), while raising or lowering that index's priority, or the counter's, changes nothing (374-376). The
// rank sort puts the scaled edge index ahead of the base load in both walks, so the gather walk's retail order comes from
// its registers. Tried on the 376 form: the reverse test through `mesh->edges[edge_index]` ahead of the edge pointer, with
// the pointer as `mesh->edges + edge_index` or through a byte offset, `face_index == edge->faces[1]`, `edge->faces[0] !=
// face_index` 376 (same code each); the buffer selection first in the body 360 (1813 B); the vertex pointer after the
// buffer selection 315 (1813 B, the prologue's homes swapped); the buffer by `iteration % 2` 401 (1815 B); the buffer
// selection after the first-vertex block 401 (1808 B); the vertex pointer after that block 409 (1808 B); one, two or
// three float parentheses ahead of the loop 375/373/376 (the u product's order moves, the head does not). Body unchanged.
// M3 lane GB r52 (28 untried fast trials across 2 batches with 0x22bbca, 0x120790, 0x17d900, 0x17d9a0, 0x17e490,
// 0x17ed70, 0x14a300 and 0x11cf50, all 8 matched peers MATCH; control 387 at 1799/1799 B, +0x4a, al=131, mk=70; body
// unchanged): 0x239b80's `vector2f *normal = &clip.n;` idiom (inside or outside `do`, i-first or j-first `clip.d`)
// 388 (1799/1799 B, al 131 -> 118, mk 70 -> 62: aligns all 58 insns from current projection through `normalize2d_fast`
// and `0x23a6f0`; + call-first 382 at al=114, mk=58; + `bool valid = false;` 406 at 1815 B al=105 mk=51, + call-first
// 400 al=101 mk=47); `decal_plane2d_from_points2d` using `normal = &plane->n` 406 (1815 B, al=95, mk=51; + call-first
// 400 al=91 mk=47; + `(iteration & 1) ? g_55ec10[1] : g_55ec10[0]` 427 at 1827 B); `short`/`long buffer_index`, `edge`
// by ref, pre-scaled radius / `limits` ptr params to `decal_add_adjacent_17dd80`, `current`/`clip` outside `do`, and
// `buffers` array ptr all 387 (same code; `short buffer_index` + call-first 381); `iteration <= 0` 387 (al=132);
// `dword iteration` 386 (+0x12, al=136); `byte iteration` 395; passing `end`/`face` to adjacent helper 402 (1812 B);
// ternary `count`/`other_count` 418; `texture.y` before `texture.x` 387 (al=140); direct `position.{x,y,z}` without
// ptr 425 (1829 B); `short other_side` 408 (1814 B); `byte`/`short reverse` 411/441 (fr=0x58). Body unchanged.
// M3 lane 1 r196 (fast with 0x22bbca, 0x120790, 0x17d900, 0x17d9a0, 0x17e490, 0x17ed70, all MATCH; control 387). Lead (a
// statement moved, kept only with a match): `++iteration` right after the first-vertex block 387 (first difference +0x4a
// -> +0x91: the frame cells then run count, face, iteration, the mode temp, other_count as retail's), right after the
// current vertex's projection or after the clip normal 386, the first of these with the 0x17d900 call first 381. On the
// projection form: the buffer selection after the first-vertex block 370 (1792 B, positional only), `points =
// polygon_points;` first at the latch 386. Allocator reading on it: the counter's loop-head piece ranks 110 (its two head
// uses) and still takes EDX in a late pass, where retail reads its cell at the head; a forced-ranking search over 30
// decisions on the call-first form gets no lower than 374. Also: `bool clipped` at the top of the loop body or beside
// point_mask before the loop, the angle test as `angle <= ...`, 387 each (same code). Body unchanged.
// M3 lane 7 r260 (fast screen with 0x22bbca and 0x120790, both MATCH each run; control 387). Re-built the 376 form
// (`inline` on 0x120790, the 0x17d900 call first, the clip line through a file-local forceinline helper returning a
// valid flag): 376 at 1799 B, 63 aligned rows; left are the counter carried in EDX into the loop head (its late piece
// over entry, head and latch ranks 128 with only EDX free), the head's edge-table base in EAX, `reverse` reloaded from
// its home for the first projection (retail keeps it in DL) and the u product's schedule. On that form: `++iteration`
// right after the first-vertex block 375 (1800 B, frame cells as retail's, the counter still in EDX at the head); the
// buffer selection right after the edge pointer 357 (1813 B); u computed ahead of v, u written `edges[1].j * x`, or
// `y * edges[1].i` 376 each (same code); the face read through `mesh->faces[face_index]` at each use 374 (1814 B).
// On this body the face read at each use 395 (1814 B). A forced-ranking search over 30 decisions on the 376 form found
// nothing below it (an edge-index pick 396, a pick of another value into EDX 391). Body unchanged.
// M3 lane 14 r191 (h2m fast with 0x22bbca, 0x120790, 0x17d900, 0x17d9a0, 0x17e490 and 0x17ed70, MATCH each run;
// control 387, aligned 131). The Halo CE source of this routine has the same two walks and output loop; its latch runs
// points, next edge, counter, previous point: that order here 388 (with `iteration++` 388); the count test moved out of
// the adjacent-face helper to both callers 386; the 0x2b face-flag test as four one-bit tests 385 (aligned 133), with
// the count test at the callers 384. Re-built the 376 form (a file-local two-point plane helper returning a flag, the
// 0x17d900 call first, `inline` on 0x120790): 376, aligned 63. Allocator reading on it: the counter's head-and-latch
// piece is a late web costing 4 (the preheader def, the two head uses and the latch use, less 10 at its edges) and takes
// EDX, the only free register, while its whole-loop web (cost -8) stays in memory; retail reads the counter's cell at
// the head, so its late piece must cost nothing or find EDX taken. A forced-ranking search of 24 single decisions on it:
// best 215 (one pick into EDX) with a longer instruction distance (91 -> 114) and the first difference in the prologue.
// M3 lane 6 r283 (fast screen with 0x22bbca, 0x120790, 0x17d900, 0x17d9a0, 0x17e490, 0x17ed70, 0x14a300, 0x11cf50 and
// 0x1689b0, all MATCH each run; control 387). The buffer selection ahead of the vertex pointer 330 (1799 B, positional
// only: aligned rows 101 -> 138, register-masked 55 -> 69, mesh and face_index swap ESI/EBX in the prologue). Lead 372
// (1799 B, aligned 66, register-masked 35; match-only, not kept): `inline` on 0x120790, the 0x17d900 call first, the
// clip line as a valid-flag block written with 0x239b80's `vector2f *normal = &clip.n;` (n.i through clip, n.j and the
// normalize through the pointer), and the latch as `edge_index = edge->next_edges[reverse]; ++iteration; previous =
// current; points = polygon_points;`. Steps: inline + call first 295 (1783 B); + valid-flag block 375 (aligned 71); n.j
// written first 376; a file-local normalize with `inv * v->i` and `v->j * inv` 375 (same code); the normal pointer 375
// (aligned 68: projection through normalize in retail's order); u ahead of v 375 (same code); the next edge first at
// the latch 372. On the 372 form: the reverse test through `mesh->edges[edge_index]` ahead of the edge pointer,
// `face_index == edge->faces[1]`, `if (!iteration)`, the current projection after the clip declarations 372 each (same
// code); the other 23 orders of the four latch statements 372-377; unused initialised locals ahead of the face test
// (diagnostic) no change; one float paren pair around the angle bound 370 (two or three 373). Left: the counter carried
// in EDX into the loop head (retail reuses the latch's EDX for the previous point's y and the first edge, then reads
// the counter's cell), the head's edge-table base in EAX after the scaled index, `reverse` reloaded for the first
// projection (retail keeps DL), the counter, mode temp and length frame cells, and the v products' operand sides. Body
// unchanged.
// An optional clip input scored 414, or 407 when emission used the last published span. Deriving that span
// from the completed pass scored 425. Selecting between the quad and preceding bank scored 429 with a quad
// sentinel or 424 with a null sentinel. Deferring the secondary face, its output cell or its count increment
// scored 381, 386 and 381. Separating the insertion index from the published count scored 418, a cursor 400.
// Counting only completed clips scored 354 at 1815 bytes. NOT kept: retail increments at the common latch
// and the original length is exact. Breaking on a degenerate edge, an empty clip or either condition, or
// advancing only a surviving polygon, each scored 415 at 1767 bytes.
// Lane AO r9 (fast with 0x22bbca and 0x120790, control 387): the adjacent search counter as `long` 396 (1785 B),
// with the 0x17d900 call first 390; the face as `short` 434 (1836 B), with the call first 428; the output loop's
// offsets through the existing vector2d_from_points2d 387 (same code); the normal offset written through the
// vertex at each store 425; both 526; the texture stores through a point pointer 398. Body unchanged.
// Reporting an adjacent write, an optional face, or a face from one exit scored 387 each. Returning an
// addition count scored 435. Counting additions after the input prefix scored 438/464/504 for a write,
// face or count result. Early duplicate exits scored 351 for both face and write results at 1789 bytes.
// NOT kept: the walk scanned boundary edges and shortened the body. Rejecting the boundary before the scan,
// enclosing the scan in its guard, or retaining the boundary in the loop test scored 385/385/385 for either
// result (1800/1800/1779 bytes). The secondary count still takes ESP+0x18.
// Carrying an edge address through clipping or the rejected-face ring scored 410 each, and through both rings 457.
// Carrying the successor link's address through clipping scored 323 at retail length, or 326 through both rings.
// NOT kept: retail loads the successor index at the latch. The 323 form carries its address in EDI and still keeps
// the clipping pass in EDX. Carrying the previous 3D endpoint or its vertex index scored 494 or 514. Projecting
// both endpoints from each edge scored 546.
// F544 (control 381 at 1799 B). Carry the second face number instead of the comparison in clipping 405,
// both walks 423. Carry the current endpoint side 408/429. All four put the secondary count at +0x1c
// but shrink the frame to 0x58 and still test DX. Carry the projected point and select the previous one
// on entry 382. Copy with point2f_set at the latch 425 or on entry 392. Gather after both clip outcomes
// 402, test clipped first 416. In-place point_offset_along_vector 381, real_point3d_set for the displaced
// vertex 381, dot_product2d_stepwise for clip distance 381. The original still carries iteration in EDX
// and stores the secondary count at +0x18. Body unchanged.
// F556. Break at a closed ring with a do or while loop, break on empty at the latch, or copy the
// previous point with memcpy 381 each. Load the corners on the first projection 379 (pass in memory
// but frame 0x58), carry the point as soon as the normal is formed 379. Take the successor value
// with the orientation in clipping or both walks 432/442 (edge table in EDX but frame 0x60).
// Initialize the plane with zero distance 382. Set the count, mask, corners and count, or all three
// on the first projection 324/379/400/419. Select the prior output before taking the next bank 440.
// NOT kept: order. The 324 moves the four past the loop head and still tests DX. Retail sets four
// before the loop and tests the pass at +0x18, where the original still saves the secondary count.
// M3 lane GC r85 (14 untried compiled fast trials with 0x22bbca, 0x120790, 0x17d900, 0x17d9a0, 0x17e490, 0x17ed70,
// 0x14a300 and 0x11cf50 all MATCH every run, 0 caveats; control 381 at 1799/1799 B, +0x4a, 437/432 insns, al=115,
// mk=68; body unchanged): expanding decal_add_adjacent_17dd80 directly in both walks, a file-local block-element
// accessor over face/edge/vertex blocks, passing the opposite side explicitly (or via ternary) to
// decal_add_adjacent_17dd80, 1-D pointer arithmetic on g_55ec10, and testing `iteration == 0` into a flag ahead of
// polygon_points all tie 381 (same code); `do { ... break; } while (true)` 381 (al=114, mk=65); 0x239b80 valid-flag
// clip block + next-edge-first latch 397 (1815 B, al=91, mk=45, identical with inline adjacent add or block-element
// accessor); diagnostic separate parity counter 419 (1821 B, spills iteration to stack while parity takes EDX);
// dropping decal_project_point_17d9a0 in 0x17dd80 only (point2f_set 365, direct x/y 364, direct y/x 366 at 1799 B,
// 436/432 insns; NOT kept: collapses retail's by-value bool zero-extend and worsens mk 68 -> 71..73). Still differs:
// iteration in EDX across the back-edge and XMM hoisting across 0x120790. Body unchanged at 381.
// M3 lane GD r90 (22 valid untried compiled fast trials across 2 batches with 0x22bbca, 0x120790, 0x17d900, 0x17d9a0,
// 0x17e490, 0x17ed70, 0x14a300 and 0x11cf50 all MATCH every run, 0 caveats; control 381 at 1799/1799 B, +0x4a,
// fr=0x5c; body unchanged): static __stdcall or static without __stdcall (still emits retail's ret 0x2c under /Gr),
// static g_444a38/g_55ec10, non-const g_444a38, struct-wrapped g_55ec10[2], decal_project_point_17d9a0 taking
// point3f const * and returning point2f *, separate polygon_count++ with unsigned 1U << i, local count in
// decal_add_adjacent_17dd80, while (point_count > 0) with closed-ring break, angle <= on both angle tests, byte flags
// field in s_decal_mesh_face, and nested tag-block structs in s_decal_mesh_view all tie 381 (same code); length !=
// g_45dbd8 with 1.0f / 256.0f 379 (1799 B, -2 under keep bar); !((point_mask >> i) & 1) 381 (1799 B, +0x12); direct
// inline UV without u/v locals 381 (1799 B, +0x12) and inline x/y/u/v 382 (1800 B); stepped point2f const * in output
// loop 381 (1799 B); 0x239b80 valid-flag clip block (normal->i/j) + static + direct UV 395 (1815 B), and with inline
// function_17d900 + next-edge-first latch 397 (1815 B); long first_edge = face->first_edge in clipping / both walks
// 410 / 404 (1805 / 1801 B, fr=0x60); ternary count/other_count init 419 (1799 B). Body unchanged at 381.
// M3 lane GA r151 (20 valid untried compiled fast trials across 3 batches with 0x22bbca, 0x120790, 0x17d900, 0x17d9a0,
// 0x17e490, 0x17ed70, 0x14a300 and 0x11cf50 MATCH unless noted, 0 caveats; plain check confirmed with all 6 matched
// file peers including 0x17fd20 and 0x17ee20 MATCH and 0 lost; control 381 at 1799/1799 B, +0x4a, fr=0x5c, 437/432
// insns, al=240, mk=75): KEPT 381 -> 296 (-85, 1783/1799 B, +0x12, fr=0x5c, exact 432/432 insns, al=239, mk=74)
// chaining bsp3d_get_plane's return pointer straight into function_11cf50 (stops plane.n.{i,j,k} hoisting across
// 0x120790 and lines up the entire gather walk and epilogue). On kept 296: existing point_offset_along_vector ties 296,
// existing dot_product2d for clip.d 295 (-1 under bar, not kept), vector2f *normal = &clip.n 297, 0x239b80 valid-flag
// clip block 410 (1813 B, al=175, mk=59; + next-edge-first latch 407 at al=173, mk=58), while (iteration == 0 || ...)
// 445 (fr=0x58). On prior 381: non-const local pointers, named clip_ok bool, and a file-local byte-offset element
// accessor all tie 381; decal_project_point_17d9a0 taking quad pointer 365 (breaks 0x17d9a0); post-incrementing
// iteration in buffer selection with iteration == 1 386; chaining function_120790's return pointer into the offset block
// 393 (1784 B); ternary reverse indexing at all clip-walk edge accesses 426 (fr=0x58); plane3f *face_plane pointer at
// function_120790 only / all uses / + valid-flag clip 426 / 428 / 438 (fr=0x60); while/for (iteration == 0 || ...) and
// for with top break 435 / 443 / 426 (fr=0x58).
// A helper projecting the current vertex and forming the clip line, rejecting zero length first,
// scores 274 (1799 B, +0x4a), also with the first endpoint included. It still keeps iteration in
// EDX and puts the zero case before the clip call. Held as a patch. NOT kept: one-caller helper
// and order. Success first 412, the zero case first in the loop with dot_product2d 406, conditional
// distance 410. Project the directed pair 378 or each side by index 412. Typed mesh vertex,
// planar_normalize or odd bank test 296 each, planar_normalize with dot_product2d_stepwise 295.
// Separate clip output count 408, clip operation returning count 404 or status 403, optional clip
// notification 393. Adjacent span scan 413, newest first 411. Both cross products through planar_scale
// 403, scale then add the displacement 397, point_offset_along_vector on the 0x120790 result 414.
// AC763. Typed twelve-point row and capacity 296. Share axis and side per edge 329, axis alone
// 393, side alone 336. The side alone restores the secondary count at +0x1c, pass at +0x18 and
// edge base in EDX, but takes DL from the orientation. One side per face through output 434,
// both inputs per face 461. Wide secondary, adjacent or both insertion counts 376/409/397.
// point2f_set or vector2f_assign for the normal 296 each, vector2d_from_points2d followed by
// vector2f_perpendicular 417, dot_product2d_components for the distance 295, bit_vector_test on
// the output mask 399. Unsigned word output ordinal 427.
// Check total output size 302. Skip the unused distance store on an empty edge 386. The original
// still carries the pass in EDX and holds the displacement scale across the projection call.
// M3 lane GC r96 (23 untried compiled fast trials on the 296 base with all 10 peers 0x17e490, 0x17d9a0, 0x17d900,
// 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x120790, 0x14a300 and 0x11cf50 MATCH every run, 0 caveats; body
// unchanged): i-first clip distance `295` (`1783 B`, -1 under bar, NOT kept); `u` before `v`, current-first clip
// distance, `else if (gather)`, next-edge-first latch, loop-scoped `polygon_points` with output reading `points`,
// swapped `u` product operands, unary minus on `v`, constant-first offset product, separate `polygon_count++`,
// limits pointer, and dword face-flags test all tie `296` (`1783 B`); direct inline UV `315`; count test at
// adjacent callers `386` (`1782 B`); early-break duplicate search `387` (`1784 B`); `++iteration` after the first
// projection `387` (`1799 B, +0x54`, matching all frame slots while still reloading `iteration` into EDX at the
// back-edge); four one-bit face-flag tests `389`; valid-flag clip block with a normal pointer or a file-local
// two-point clip-plane helper both `410` (`1813 B`, placing the adjacent append after the output preheader); `long
// iteration` `418` (`1767 B`); shared `edge_index` before plane lookup `423` (`1767 B`); `long i` in output loop
// `433` (`1752 B`); direct `mesh->faces[face_index]` without `face` local `435` (`1788 B`). Body unchanged at 296.
// M3 lane GA r160 (14 untried compiled fast trials on the 296 base with all 10 matched peers 0x22bbca, 0x120790,
// 0x17d900, 0x17d9a0, 0x17e490, 0x17ed70, 0x17fd20, 0x17ee20, 0x14a300 and 0x11cf50 MATCH every run, 0 caveats;
// control 296 at 1783/1799 B, +0x12, fr=0x5c, al=177, mk=44; body unchanged): direct `normalize2d_fast(&clip.n) != 0.0f`
// without `length` local, reversed `else` stores, `while` output loop, `vector3f_add_scaled` normal offset, and
// `vector2d_from_points2d` + `cross_product2d` UV all tie `296` (`1783 B`, `al=177`, `mk=44..45`); 0x239b80 mixed
// `clip.n.i` / `normal->j` without `valid` flag `297` (`1783 B`, `al=171`, `mk=41`, matching the projection-through-
// normalize schedule); `polygon_points` before `vertex` `378` (`1781 B`); `word` / `short` `iteration % 2` `396` each
// (`1799 B, +0x4a, 439/432 insns`); swapped symmetric `function_11cf50` args `405`; `(iteration & 1) ? g_55ec10[1] :
// g_55ec10[0]` `427` (with mixed normal ptr + next-edge-first latch `411`, + valid-flag clip block `445`);
// `polygon_points` after `if (iteration == 0)` `430`. Body unchanged at 296.
// AC778. Sharing the far vertex number, position, both indices or the far index first through clipping
// 443/430/444/444. The number frees EDX for the edge table and puts the pass at +0x18 but grows the frame to 0x60.
// Selecting the buffer only for valid lines and emitting the current span or the separate output 328/415,
// advancing on use or saving the clip input 359/426, choosing after the normal or its length 429/432.
// Normalizing separately, building only valid planes, a conditional plane or a planar point 430/406/439/417.
// Emptying the polygon before the clip test 384/386 with success or failure first. Both restore the pass
// slot but the point count takes EDX. The far index, both indices, position pair or vertex pair for
// projection only 296/296/405/418. The original still carries the pass in EDX across the latch.
// M3 lane 1 r249 (fast screens with 0x22bbca, 0x120790 and 0x16a8e0; control 296). Retail expands 0x120790 inside
// 0x16a8e0 and calls it here, reloading the plane normal, 1/256 and the zero after each call, as callers of an inline
// function kept out of line do. `inline` on 0x120790 with the plane lookup as its own statement and `&plane.n` passed to
// 0x11cf50 (retail's head) 295 (1783 B): the head through 0x11cf50 and the loop head's jump and pad then match retail;
// the counter still rides EDX across the back-edge (its late loop piece ranks 128 and finds EDX free; the head's edge
// base ranks 216 and takes EAX). On that form: the latch as next edge, counter, previous point, buffer 295 (closer by
// aligned rows); the capacity test at both call sites of the adjacent add 385 (1782 B); a forced-ranking search of 16
// single decisions found nothing below 294 (the edge base in EDX as retail's: 295). `inline` on 0x120790 with the
// chained head 403. 0x120790's parameters as (point, plane, axis, side, out) with every call updated: 0x120790 still
// matches, 296 here, 0x16a8e0 343 -> 520. Body unchanged at 296.
// M3 lane GA r164 (40 untried compiled fast trials across 4 batches + 6 diagnostics + 36 permuter tries, with all 13
// matched peers 0x17e490, 0x17d9a0, 0x17d900, 0x17ed70, 0x17ee20, 0x17ef10, 0x17fd20, 0x22bbca, 0x120790, 0x14a300,
// 0x11cf50, 0x11e5e0 and 0x23a6f0 MATCH every run and 0 caveats; control 296 at 1783/1799 B, +0x12, fr=0x5c, 432/432
// insns, al=99, mk=48; body unchanged): combining existing dot_product2d + vector2d_from_points2d + cross_product2d +
// point_offset_along_vector 295 (-1 under bar, not kept; with dot_product2d_stepwise and next-edge-first latch 388 at
// 433 insns). Ties at 296 (1783 B): function-local static g_55ec10, named right-face union on the edge struct, a
// file-local 2D normalizer matching 0x239b80's product order, swapped count/other_count declaration, boolean
// `(iteration & 1) != 0` and `(word)iteration % 2u` buffer indices, `iteration = iteration + 1`, 0x23a2b0-style inline
// normalization, constant-first angle/distance products, forceinline decal_project_point_17d9a0, null-initialized
// polygon_points, `point_count > 0` first in `while` (al=102, mk=51), dword edge_index in both walks, `bool side` on
// 0x120790 (0x120790 still MATCH, 0x16a8e0 regresses 343 -> 655), decal_add_adjacent_17dd80 expanded inline on 296 /
// taking center pointer / taking const references, quad_plane local pointer, `1024 - output->vertex_count >=
// point_count` (al=101), non-const quad parameter, reversed 1024 capacity comparisons, `(point_mask & (1 << i)) == 0`,
// direct subtraction in decal_add_adjacent_17dd80, `angle <=` on both angle bounds, current-first clip.d products, and
// negating v before inverse_determinant. Other trials on 296: chaining decal_project_point_17d9a0's return pointer
// direct 297 (recolors clip XMMs) or into a file-local inline 2D plane helper 410 (1813 B, al=81, mk=46, moves adjacent
// append after output preheader); iteration declared last in preheader 299; edge_index last in preheader 303; u-first
// cross_product2d UV or output origin/edge pointers 389 each (433 insns); `i < *count && face != NONE` with swapped
// equality 392 (1803 B); `reverse ^ 1` 398 (435 insns); vector3f_scale + vector3f_add offset 400 (1784 B); 0x23a2b0
// inline normalization with valid flag 410 (1813 B, al=91, mk=46); negated vector2d_from_points2d clip normal 418
// (fr=0x64); word other_side 423 (fr=0x58). Diagnostics (restored): on the held `inline` 0x120790 + separate
// bsp3d_get_plane + 0x239b80 valid-flag + next-edge-first form (372 at 1799 B, al=66, mk=35), reordering 0x120790 to
// (point, plane, axis, side, out) matches the entire 0x120790 call setup verbatim (`push ecx`, al 66 -> 61, mk=34;
// 0x16a8e0 regresses without body updates), while vector2d_from_points2d + cross_product2d UV drops the two extra
// movaps (434 insns, mk=34); adding the ternary buffer spill (407, 1811 B) confirms retail's loop head and latch once
// iteration leaves EDX, and initializing a shared edge_index after face (435, 1781 B) puts the edge-table load ahead of
// the scaled index but still leaves iteration in EDX. First permuter run (`--fast --context 0x22bbca --anneal --jobs 1`,
// 921 s, 36 tries, 1 restart, exact 284-insn baseline agreement): best 284, 0 improvements. Body unchanged at 296.
// F650. Select the opposite face directly 413, carry it through the sphere test by index or direction 417/395,
// select both endpoints 478 or all directed edge fields 544. Pass the far vertex number and adjacent face 417,
// carry a long or short face through clipping 373/367, both indices with a short or long face 478/498 (frame 0x60).
// Choose the bank at entry and publish only a valid span 371, with its mask 408, count 332 or both 418.
// The count restores the 0x5c frame, edge table in EDX and pass at +0x18 together but orientation uses CL for DL.
// M3 lane 1 r255 (reduced-image screens; this function builds differently in the reduced image, control 411 there
// against 296 in the full build, so these are relative readings): the walk counter as long 425 (1767 B); the point
// count as long 422 (1791 B, first +0x2); a first-pass bool in place of the counter test 413 (1805 B); the walk as
// `for (;;)` with the end test as a break 411 (same code); the counter stepped last in the latch 421 (1767 B). Body
// unchanged at 296.
// M3 lane GB r175 (17 untried compiled fast trials across 2 batches with all 13 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17ee20, 0x17ef10, 0x17fd20, 0x22bbca, 0x120790, 0x14a300, 0x11cf50, 0x11e5e0 and 0x23a6f0
// MATCH every run and 0 caveats; control 296 at 1783/1799 B, +0x12, 432/432 insns, al=235, mk=64; body unchanged):
// ties at 296 (1783 B, identical code): word iteration, while (point_count > 0) with closed-ring break,
// do...while (true) with exit break, explicit long other_side param to decal_add_adjacent_17dd80, uninitialized
// shared edge_index declared after face, for-loop duplicate scan in decal_add_adjacent_17dd80, vertex struct pointer
// inside the unclipped offset branch, mesh vertex pointer param to decal_add_adjacent_17dd80, limits pointer param
// to decal_add_adjacent_17dd80, and flat 24-element g_55ec10; regressions: existing function_120810 at both
// projections 302 (1783 B), word edge_index in both walks 310 (1784 B), bool other_side param 389 (1785 B), short
// edge_index in both walks 396 (1799 B), length == 0.0f branch first 406 (1783 B), dword iteration 418 (1767 B), and
// long duplicate-scan index 418 (1760 B). Body unchanged at 296.
// M3 lane 15 r242 (reduced-image screen with 0x17e490, 0x17d9a0, 0x17d900, 0x17ed70, 0x17fd20, 0x22bbca, 0x120790,
// 0x11cf50 and 0x23a6f0, all MATCH each run; control 296 at 1783/1799 B): the clipping block's locals declared in other
// orders, each moved past constant initialisers only: the corner pointer first 301; the point mask first 299; the
// counter last 299; the point count first 298; the two gather counts as two declarations 296 (same code). Body unchanged.
// M3 lane 16 r285 (fast screens with the file's matched functions, 0x22bbca, 0x120790, 0x14a300, 0x11cf50, 0x11e5e0,
// 0x23a6f0, 0x17a8a0 and 0x23aad0, all MATCH each run; control 296 at 1783/1799 B): `bool clipped = false;` 401
// (1785 B); the three normal offsets as `/ 256.0f` 296 (same code); the adjacent helper's far vertex passed straight
// to vector3d_from_points3d (no `end` pointer) 296 (same code); an element pointer for the output point used three
// times 296 (same code); `byte iteration` 340. Allocator reading: the counter is never given a register (no colour,
// weighted cost <= 0) in either loop piece; EDX holds it at the head only because the latch's scratch copy survives,
// as the head's edge-table base takes EAX from the scratch rotation where retail's takes EDX. Body unchanged at 296.
// Lane AO r21 (fast with 0x22bbca, 0x120790, 0x17d9a0, 0x17e490 and 0x17ed70, all MATCH; control 296). Reading: retail's
// latch loads the counter into EDX first, steps and stores it, then reuses EDX for the current point's y copy; ours
// copies the point through EAX/ECX first and steps the counter last, so EDX still holds it at the head. Retail also
// forms the clip normal's i row first (y loaded first in the current projection), ours the j row. Tried: the current
// vertex's address formed at each use (no vertex local) 437 (1760 B); the plane declared first, the size test as `> 2`,
// the radius product radius-first in the adjacent helper, the angle or the previous point renamed, the helper's mode as
// `long` 296 each (same code); the secondary count written back first 301. Body unchanged at 296.
// M3 lane 16 r287 (fast screens with the file's matched functions, 0x22bbca, 0x120790, 0x14a300, 0x11cf50, 0x11e5e0 and
// 0x23a6f0, all MATCH each run; control 296 at 1783/1799 B). The latch's four statements in seven other orders: 296 for
// six of them (edge, counter, copy; edge, copy, counter; copy, counter, edge; copy, edge, counter; counter, edge, copy;
// the buffer ahead of the edge) and 297 with the buffer first: only the copy's registers move, and the counter's step
// is emitted last in the block whatever the order, so its value is still in EDX at the loop head. `iteration += 1` 296,
// the step through a file-local forceinline helper taking the counter by reference 296 (same code), the step in the
// loop test's comma 297. The step written at the end of each arm 332 at 1799 B: the loop head is then retail's (edge
// table in EDX, the orientation flag in DL, the counter read from its slot twice), but the point count leaves the dead
// parameter home and the frame cells move; with the edge first after it 332, the step and the copy in each arm 332,
// the step first in the zero arm 332, the copy alone in each arm 352 (1815 B), the edge alone in each arm 354 (1815 B).
// Diagnostic: the counter in a one-member record local 284 at 1799 B with retail's frame cells and loop-head order in
// every latch order (it steps as a 16-bit memory increment where retail loads, steps and stores 32 bits, so it is not
// retail's form). Reading: retail keeps the orientation flag in DL from its compare into the first-pass block, which
// leaves no register for the counter across the latch; here the counter takes EDX and the flag is reloaded from its
// home. Lead (a one-use pointer, so kept only with a match): the first-pass vertex through a pointer local declared
// in that block 389 at 1799 B with the chained head, in any latch order, and 263 at 1799 B with the plane lookup as its
// own statement and `&plane.n` passed to 0x11cf50 (retail's head): the loop head, the first-pass block and the frame
// cells are then retail's and the counter steps early in the latch through EDX; left there are the clip normal's row
// order, the latch's copy registers and the output loop's constants held across 0x120790. With `inline` on 0x120790's
// definition as well (the held lead above) 172 at 1783 B in three latch orders, 0x1689b0 still MATCH and 0x16a8e0
// unchanged at 343. The first vertex's index in a long local 296 (same code); the first pass tested ahead of the
// buffer selection 430. Body unchanged at 296.
// M3 lane 1 r264 (plain checks: the reduced image builds this function differently, 411 there; with 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x120790, 0x11cf50, 0x14a300, 0x23a6f0 and 0x1689b0 MATCH and
// 0x16a8e0 343 each run; control 296 at 1783/1799 B). The plane lookup as its own statement with `&plane.n` passed to
// 0x11cf50, alone (no other part of the 263 lead), 381 at 1799 B (first +0x4a); the walk's orientation test written
// `face_index == edge->faces[1]` 296; the gather walk's far vertex through a `vertex` local as in the clipping walk
// 296; the adjacency test as `clipped && gather` 296; the secondary store and its count step as two statements 296
// (the same code each). Body unchanged.
// M3 lane GA r174 (38 valid untried compiled fast trials across 6 batches with all 15 matched peers 0x17e490,
// 0x17d9a0, 0x17d900, 0x17ed70, 0x17ee20, 0x17ef10, 0x17fd20, 0x22bbca, 0x120790, 0x14a300, 0x11cf50, 0x11e5e0,
// 0x23a6f0, 0x11cb00 and 0x1689b0 MATCH unless noted and 0x16a8e0 unchanged at 343 unless noted, 0 caveats; control
// 296 at 1783/1799 B, +0x12; body unchanged): on the 296 base, `__cdecl` and `__stdcall` on decal_project_point_17d9a0
// and an inline vertex-position member on the mesh view (used across 0x17d900 and 0x17dd80) all tie 296 (same code);
// flipping the outer angle/distance `if/else` 298; adding an index local (with x/y locals, direct stores, or y-first
// plus dot_product2d) inside decal_project_point_17d9a0 302 each (breaks 0x17d9a0 to 172/191; with separate
// bsp3d_get_plane 365); 2-use inverse_determinant local 401; 4-use output vertex pointer 444 (1740 B); an inline
// 2D plane helper matching 0x239b80's shape on 296 scores 396 (with vector2d_from_points2d + cross_product2d UV) or
// 410 (original UV), and with separate bsp3d_get_plane and the mesh vertex-position member 397 (1815 B). Held
// match-only leads (held as a patch, NOT kept: one-use first-pass vertex pointer, and diagnostic `inline` on
// 0x120790): on separate bsp3d_get_plane + first-pass vertex pointer + next-edge-first latch (without touching
// 0x120790), 0x239b80's valid-flag clip block scores 227 (1815 B, same with cross_product2d UV) and the inline 2D
// plane helper matching 0x239b80's shape scores 216 (original UV) or 215 (vector2d_from_points2d + cross_product2d
// UV); adding `inline` on 0x120790's definition gives 180 (inline valid-flag block, original UV, 1799/1799 B, +0x91),
// 76 (inline valid-flag block + vector2d_from_points2d + cross_product2d UV; u-first or inv-left 76, direct UV
// 183/184, negate-at-store 81, dot_product2d_stepwise 83, edges[0]-first cross 84), and with the inline 2D plane
// helper matching 0x239b80's shape + vector2d_from_points2d + cross_product2d UV drops to **18** at exact 1799/1799 B,
// first difference +0x443 (first 263 insns and closing 138 insns byte-exact; all 15 peers MATCH, 0x16a8e0 343;
// swapped cross-product operand order or y-first 2D difference ties 18; u-first or direct delta/UV 169..172;
// diagnostic 0x120790 parameter reorder drops the 5-insn call setup for **13** at +0x443 while regressing 0x16a8e0
// 343 -> 520, leaving only the 13-insn delta.x/delta.y XMM0/XMM1 swap in UV). Body unchanged at 296.
// M3 lane GA r178 (20 compiled untried fast trials + 1 repro across 2 batches with all 16 matched peers 0x17e490,
// 0x17d9a0, 0x17d900, 0x17ed70, 0x17ee20, 0x17ef10, 0x17fd20, 0x22bbca, 0x120790, 0x14a300, 0x11cf50, 0x11e5e0,
// 0x23a6f0, 0x11cb00, 0x1689b0 and 0x239b80 MATCH and 0x16a8e0 unchanged at 343 every run, 0 caveats on 0x17dd80;
// control 296 at 1783/1799 B, +0x12; body unchanged): on the clean 296 base (10 trials), `side + axis * 2` inside
// `decal_project_point_17d9a0` and a 3-use output `point2f const *` local both tie 296 (`1783 B`, same code); calling
// existing `function_120810` at both projections 302 (`1783 B`; + separate `bsp3d_get_plane` + 0x239b80-style 2D plane
// helper + `vector2d_from_points2d`/`cross_product2d` UV 361 at `1815 B`; + 2D plane helper on 296 374 at `1799 B`);
// a 2-use start-vertex pointer shared between the first-pass projection and `decal_add_adjacent_17dd80` 430 (`1781 B`,
// + separate `bsp3d_get_plane` 403, + 2D plane helper + cross UV 400); a 2-use start-vertex index shared the same way
// 441 (`1832 B`; + separate `bsp3d_get_plane` + 2D plane helper + cross UV 428); keeping HEAD's original latch on the
// held `215` lead (without touching 0x120790) 224 (`1815 B`). On the held `18` lead (`inline` 0x120790 + one-use
// first-pass vertex pointer + 2D plane helper + next-edge-first latch, 9 untried UV trials + repro 18 at `1799/1799 B,
// +0x443`): `vector2f delta` and loop-outer `point2f delta` both tie 18 (`+0x443`, same `delta.x`/`delta.y` XMM1/XMM0
// swap where `delta.y` takes the destructive `edges[1].i` multiply); `(-cross_product2d(...)) * inv` and direct
// `u`-then-`v` stores both 72 (`+0x91`); original `x`/`y` UV, manual `delta` subtraction with `cross_product2d`, and
// `vector2d_from_points2d` with manual `v`/`u` (either operand order) 169..172 (`+0x91`); `point2f_set` UV 186
// (`1786 B`). Body unchanged at 296.
// M3 lane GA r183 (16 untried compiled fast trials across 2 batches with all 16 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17ee20, 0x17ef10, 0x17fd20, 0x22bbca, 0x120790, 0x14a300, 0x11cf50, 0x11e5e0, 0x23a6f0,
// 0x11cb00, 0x1689b0 and 0x239b80 MATCH unless noted, 0 caveats; control 296 at 1783/1799 B, +0x12; body unchanged):
// `s_tag_array` in the mesh view, single-exit outer `if (face_index != NONE)` / `else if (gather)`, and unsigned
// `1U << i` output mask test all tie 296 (`1783 B`, same code); direct `out->x`/`out->y` in `decal_project_point_17d9a0`
// (dropping `point2f_set`) ties 296 (`1783 B`) while breaking `0x17d9a0` to 102; `for (short iteration = 0; point_count
// > 0; ++iteration)` with closed-ring break 299 (`1783 B`); `length > 0.0f` 301 (`1783 B`); stepped 3-use `point2f
// const *` output pointer 303 (`1783 B`); 2-use output texture `point2f *` 392 (`1783 B`); separate `bsp3d_get_plane` +
// `0x239b80`-style valid-flag clip + `vector2d_from_points2d`/`cross_product2d` UV (clean, without one-use pointer or
// touching `0x120790`) 400 (`1815 B`); `for (short iteration = 0; ; ++iteration)` 411 (`1783 B`); 2-use output position
// `point3f *` hoisted above `function_120790` 414 (`1767 B`); `byte` / `long` `reverse` 425 / 442 (`1807 / 1786 B`);
// zero-initialized `count`/`other_count` 427 (`1799 B`); by-value count-returning `decal_add_adjacent_17dd80` 440
// (`1837 B`); plain `inline` (dropping `__forceinline`) on `decal_add_adjacent_17dd80` 808 (`1403 B`, outlining and
// breaking `0x17fd20` to 753). Body unchanged at 296.
// AC790. Plain byte match NOT kept. With inline 0x120790 as (plane, point, axis, side, out),
// 0x16a8e0 rises from 326 to 516, with an extra load in the perpendicular product after both projections.
// Separate plane lookup, first-pass vertex pointer, next edge first, local two-point line helper
// with a validity flag and horizontal term first, both texture crosses named before scaling 4.
// With destination, axis and positive side named after the texture writes, 0 at 1799 bytes.
// Plane, axis, side, point, out also 0 in preview with the same regression. Trials below keep out first.
// Separate plane and inline 0x120790 with both texture crosses 295, with dot_product2d too 295.
// One decision for distance and clipping 377, with component distance 377, original texture and dot 375.
// On the first-vertex pointer, next edge first, local line helper and paired texture numerators,
// dot_product2d 74, stepwise 132, direct normal fields 91, normal pointer for both stores 330,
// vertical term first 12, sequential distance stores 33. Name the destination 129, keep it for the
// offset 69 (gets push ecx but spills the position), use the projection return 170. Both distance
// terms named 169, sum in a local 172, point first in dot 74, set the normal with point2f_set 233.
// Name the destination, axis and side 8 at 1799 bytes. Three rows at +0x483 schedule the stride late
// and five at +0x4c3 put the side in EDX. NOT kept, one-use locals, latch order and one-caller helper.
// Original latch with 0x120810 and direct validity, cross textures 313, component distance 314,
// shared planar normalization 313, original texture and dot 214. Mesh vertex positions with both crosses
// 295, direct validity 377, planar_normalize 377. Validity alone 411, both 0x120810 calls 369,
// separate plane 361, inline 0x120790 too 215, original clip and dot 278. NOT kept, 0x120810
// folds each Boolean load and extension into one byte load, shifting the following rows.
// On the line helper, byte side 8, signed vertex index 8, axis before destination 125,
// coordinate arrays 12, one point for delta and projection 70.
// M3 lane GA r188 (39 untried compiled fast trials + 1 repro across 4 batches with all 17 matched peers 0x17e490,
// 0x17d9a0, 0x17d900, 0x17ed70, 0x17ee20, 0x17ef10, 0x17fd20, 0x22bbca, 0x120790, 0x120810, 0x14a300, 0x11cf50,
// 0x11e5e0, 0x23a6f0, 0x11cb00, 0x1689b0 and 0x239b80 MATCH unless noted and 0x16a8e0 unchanged at 326 unless noted,
// 0 caveats on 0x17dd80; control 296 at 1783/1799 B, +0x12; body unchanged): on the 296 base without touching
// `0x120790`, bitfield union on `face->unknown04[0]`, separate `edge0`/`edge1` quad fields, and
// `decal_project_point_17d9a0` taking `point3f const *` all tie 296 (`1783 B`); a 3-site mesh-edge helper ties 296
// while breaking `0x17fd20`; `function_120810` + parallel `v_cross`/`u_cross` locals 302 (`1783 B`; + separate
// `bsp3d_get_plane` + inline valid-flag clip 361 at `1815 B`); 2-use `axis`/`positive` locals 352 (`1821 B`); `long
// other_side = reverse ? 0 : 1` 414 (`1780 B`). Adding `inline` on `0x120790` alone (keeping `0x120790` MATCH and
// `0x16a8e0` at 326, HEAD latch, no one-use `first_vertex` pointer): separate `bsp3d_get_plane` + a file-local 2D
// clip-plane helper + `vector2d_from_points2d`/`cross_product2d` UV 376 (`1799 B`; same 376 with a 4-site mesh-vertex
// helper; 375 with `point3f const *` in `decal_project_point_17d9a0`; 388 with chained `bsp3d_get_plane`); calling
// existing `function_120810` at both projections with separate `bsp3d_get_plane` reaches 215 (`1799 B, +0x4a`, NOT
// kept: one-caller 2D clip-plane helper; 271 with `v_cross`/`u_cross`), 159 (`1799 B, +0x4a`, NOT kept: valid flag set
// inside test + steering normal pointer + one-use `v_cross`/`u_cross`), 280 (`1783 B`, NOT kept: steering normal
// pointer + one-use `v_cross`/`u_cross`; 335 without `v_cross`/`u_cross`), and 374/419 with HEAD clip block. On the
// `18` match-pursuit lead (`inline` `0x120790` + one-use `first_vertex` + 2D clip-plane helper + next-edge-first latch,
// repro 18 at `1799/1799 B, +0x443`; 27 with HEAD latch): separate `edge0`/`edge1` and `point2f_set(&delta, ...)` tie
// 18; negate `v` at store 26; 2-use `point2f const *` output pointer 65; `-(cross * inv)` or two-statement `v = 0.0f -
// v` 70; 2-use `inverse_determinant` 168; naming parallel `v_cross`/`u_cross` locals clears all 13 UV `xmm0`/`xmm1`
// diffs and drops to **12** (`1799/1799 B, +0x256`; same 12 with `j*y + i*x` `clip.d`, `u` before `v`, or `u_cross`
// before `v_cross`; 71 with direct UV stores); pairing that `12` form with `0x120790`'s retail `(point, plane, axis,
// side, out)` parameter order drops to **4** (`1799/1799 B, +0x256`: 428/432 insns byte-identical, leaving only the 4
// `clip.d` add-order insns; same 4 with `i*x + j*y` or `y*j + x*i`; 25 stepwise `j` first; 75 `dot_product2d`, NOT
// kept: regresses `0x16a8e0` `326 -> 516` and uses match-only forms). Body unchanged at 296.
// M3 lane 16 r292 (296, unchanged; fast screens with the file's matched functions, 0x11cf50, 0x11e5e0, 0x14a300,
// 0x22bbca and 0x23a6f0 MATCH each run). AC790's byte-matching body, measured under 23 of 0x120790's parameter
// orders: it matches in all 18 that have the side ahead of the output (plane, point, axis, side, output is the
// order the neighbouring 0x120810 already has), and stays at 8 in the five that do not. Retail loads the side after
// the first step of the output's address, which is that order's argument setup. 0x16a8e0 goes 326 -> 516 in every
// order but main's, also with the output second (side, output, plane, point, axis). NOT kept for that rise. Under
// main's order the 8 rows stay with the three named arguments declared in any order, the side as a byte, the output
// as a real pointer, the plane by its normal, or the polygon point named; axis named ahead of the texture writes
// 21, side 75, both 77. 0x120790's own body reworded under three matching orders, as a way to hold 0x16a8e0: the
// table index not named 609 to 624, the locals declared first 516, the zero test as an if 572, the table row
// through a pointer 587 to 635 (0x120790 then differs). Without `inline` on 0x120790 the same body is 215 (1815 B).
// Six spellings of 0x16a8e0's two calls 516 each.
// @retail 0x17dd80
void __stdcall function_17dd80(s_decal_mesh_view const *mesh, s_decal_quad_17d9a0 const *quad,
	s_decal_output_17dd80 *output, long face_index, bool gather, real radius, short mode,
	long *adjacent, short *adjacent_count, long *secondary, short *secondary_count)
{
	if (face_index == NONE)
		return;
	s_decal_mesh_face const *face = &mesh->faces[face_index];
	short count, other_count;
	if (gather)
	{
		count = *adjacent_count;
		other_count = *secondary_count;
	}
	plane3f plane;
	real angle = function_11cf50(&bsp3d_get_plane((s_bsp3d const *)mesh, face->plane_index, &plane)->n, &quad->plane.n);
	if (g_444a38[mode].maximum_angle * 0.017453292f >= angle &&
		function_17d900(mesh, face_index, &quad->plane) < radius * 0.05f)
	{
		long edge_index = face->first_edge;
		short iteration = 0;
		point2f const *points = quad->corners;
		short point_count = 4;
		dword point_mask = 0;
		point2f previous;
		point2f *polygon_points;
		do
		{
			s_decal_mesh_edge const *edge = &mesh->edges[edge_index];
			bool reverse = edge->faces[1] == face_index;
			point3f const *vertex = &mesh->vertices[edge->vertices[!reverse]].position;
			polygon_points = g_55ec10[iteration & 1];
			if (iteration == 0)
			{
				decal_project_point_17d9a0((real const *)&mesh->vertices[edge->vertices[reverse]].position,
					quad->axis, quad->positive, &previous);
			}
			point2f current;
			decal_project_point_17d9a0((real const *)vertex, quad->axis, quad->positive, &current);
			plane2f clip;
			clip.n.i = previous.y - current.y;
			clip.n.j = current.x - previous.x;
			real length = normalize2d_fast(&clip.n);
			if (length != 0.0f)
			{
				clip.d = clip.n.j * current.y + clip.n.i * current.x;
				bool clipped;
				point_count = function_23a6f0(polygon_points, point_count, points, &clip, 12, &point_mask, &clipped, 0.0f);
				if (gather && clipped)
					decal_add_adjacent_17dd80(mesh, edge, reverse, vertex, quad, radius, mode, adjacent, &count);
			}
			else
			{
				clip.d = 0.0f;
				point_count = 0;
			}
			++iteration;
			previous = current;
			edge_index = edge->next_edges[reverse];
			points = polygon_points;
		} while (edge_index != face->first_edge && point_count > 0);
		if (point_count >= 3 && point_count <= 1024 - output->vertex_count && !(face->unknown04[0] & 0x2b))
		{
			output->polygon_sizes[output->polygon_count++] = point_count;
			for (short i = 0; i < point_count; ++i)
			{
				real x = polygon_points[i].x - quad->corners[0].x;
				real y = polygon_points[i].y - quad->corners[0].y;
				real v = 0.0f - (quad->edges[0].j * x - quad->edges[0].i * y) * quad->inverse_determinant;
				real u = (x * quad->edges[1].j - quad->edges[1].i * y) * quad->inverse_determinant;
				output->vertices[output->vertex_count].texture.x = u;
				output->vertices[output->vertex_count].texture.y = v;
				function_120790((real *)&output->vertices[output->vertex_count].position,
					(real const *)&plane, (real const *)&polygon_points[i], quad->axis, quad->positive);
				if (!(point_mask & (1 << i)))
				{
					point3f *position = &output->vertices[output->vertex_count].position;
					position->x += plane.n.i * 0.00390625f;
					position->y += plane.n.j * 0.00390625f;
					position->z += plane.n.k * 0.00390625f;
				}
				++output->vertex_count;
			}
		}
	}
	else
	{
		if (!gather)
			return;
		long edge_index = face->first_edge;
		do
		{
			s_decal_mesh_edge const *edge = &mesh->edges[edge_index];
			bool reverse = edge->faces[1] == face_index;
			decal_add_adjacent_17dd80(mesh, edge, reverse, &mesh->vertices[edge->vertices[!reverse]].position, quad, radius,
				mode, adjacent, &count);
			edge_index = edge->next_edges[reverse];
		} while (edge_index != face->first_edge);
		if (g_444a38[mode].adjacent_angle * 0.017453292f >= angle && other_count < 1024)
			secondary[other_count++] = face_index;
	}
	if (gather)
	{
		*adjacent_count = count;
		*secondary_count = other_count;
	}
}

/* the state a decal is placed with (0x5c bytes) */
struct s_decal_placement
{
	long unknown00;
	long unknown04;
	point3f position;
	long unknown14;
	long unknown18;
	long unknown1c;
	long unknown20;
	short unknown24;
	byte unknown26[2];
	plane3f plane;
	long unknown38;
	long unknown3c;
	long unknown40;
	short unknown44;
	short unknown46;
	long unknown48;
	long unknown4c;
	long unknown50;
	long unknown54;
	byte unknown58;
	byte unknown59;
	short unknown5a;
};

// @retail 0x17ed70
void decal_placement_copy(s_decal_placement const *in, s_decal_placement *out)
{
	out->unknown00 = in->unknown00;
	out->unknown04 = in->unknown04;
	out->position = in->position;
	out->unknown14 = in->unknown14;
	out->unknown18 = in->unknown18;
	out->unknown1c = in->unknown1c;
	out->unknown20 = in->unknown20;
	out->unknown24 = in->unknown24;
	out->plane = in->plane;
	out->unknown38 = in->unknown38;
	out->unknown3c = in->unknown3c;
	out->unknown40 = in->unknown40;
	out->unknown44 = in->unknown44;
	out->unknown46 = in->unknown46;
	out->unknown48 = in->unknown48;
	out->unknown4c = in->unknown4c;
	out->unknown50 = in->unknown50;
	out->unknown54 = in->unknown54;
	out->unknown58 = in->unknown58;
	out->unknown59 = in->unknown59;
	out->unknown5a = in->unknown5a;
}

struct s_decal_projection_17fd20
{
	s_decal_quad_17d9a0 quad;
	real orientation_bounds[6];
	real radius;
	transform4x3f matrix;
	box2f bounds;
};

PRIVATE __forceinline void decal_face_plane_17fd20(s_decal_mesh_view const *mesh, long face_index, plane3f *plane)
{
	long index = mesh->faces[face_index].plane_index;
	plane3f const *source = &mesh->planes[index & 0x7fff];
	if (index & 0x8000)
	{
		plane->n.i = 0.0f - source->n.i;
		plane->n.j = 0.0f - source->n.j;
		plane->n.k = 0.0f - source->n.k;
		plane->d = 0.0f - source->d;
	}
	else
		*plane = *source;
}

real function_50650(real cosine);

PRIVATE __forceinline real decal_normal_angle_17fd20(vector3f const *a, vector3f const *b)
{
	if (*(dword const *)&a->i == *(dword const *)&b->i &&
		*(dword const *)&a->j == *(dword const *)&b->j &&
		*(dword const *)&a->k == *(dword const *)&b->k)
		return 0.0f;
	real cosine = dot3f(a, b);
	cosine = cosine < -1.0f ? -1.0f : cosine > 1.0f ? 1.0f : cosine;
	return function_50650(cosine);
}

PRIVATE __forceinline void decal_rotate_vector_17fd20(transform4x3f const *m,
	vector3f const *v, vector3f *out)
{
	real x = v->i, y = v->j, z = v->k;
	real i = m->up.i * z;
	i += m->left.i * y;
	i += m->forward.i * x;
	out->i = i;
	real j = m->up.j * z;
	j += m->left.j * y;
	j += m->forward.j * x;
	out->j = j;
	real k = m->up.k * z;
	k += m->left.k * y;
	k += m->forward.k * x;
	out->k = k;
}

PRIVATE __forceinline void decal_matrix3x3_rotation_17fd20(matrix3x3 *m, vector3f const *axis, real sine, real cosine)
{
	vector3f squares;
	squares.i = axis->i * axis->i;
	squares.j = axis->j * axis->j;
	squares.k = axis->k * axis->k;
	vector3f sine_axis;
	sine_axis.i = axis->i * sine;
	sine_axis.j = axis->j * sine;
	sine_axis.k = axis->k * sine;
	m->forward.i = (1.0f - squares.i) * cosine + squares.i;
	m->left.i = (1.0f - cosine) * axis->j * axis->i - sine_axis.k;
	m->forward.j = (1.0f - cosine) * axis->j * axis->i + sine_axis.k;
	m->left.j = (1.0f - squares.j) * cosine + squares.j;
	m->up.i = (1.0f - cosine) * axis->k * axis->i + sine_axis.j;
	m->forward.k = (1.0f - cosine) * axis->k * axis->i - sine_axis.j;
	m->up.k = (1.0f - squares.k) * cosine + squares.k;
	m->up.j = (1.0f - cosine) * axis->k * axis->j - sine_axis.i;
	m->left.k = (1.0f - cosine) * axis->k * axis->j + sine_axis.i;
}

PRIVATE __forceinline void decal_transform_rotation_17fd20(transform4x3f *matrix, vector3f const *axis, real sine, real cosine)
{
	matrix->scale = 1.0f;
	decal_matrix3x3_rotation_17fd20(&matrix->rotation, axis, sine, cosine);
	matrix->position.z = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.x = 0.0f;
}

// @retail 0x17fd20
void function_17fd20(s_decal_mesh_view const *mesh, long tag_index,
	s_decal_output_17dd80 *output, s_decal_projection_17fd20 *projection, s_decal_placement const *placement)
{
	long faces[1024];
	long secondary[1024];
	byte const *definition = g_4e3b44[tag_index & 0xffff].bytes;
	output->polygon_count = 0;
	output->vertex_count = 0;
	faces[0] = placement->unknown50;
	short face_count = 1;
	short secondary_count = 0;
	for (short i = 0; i < face_count;)
	{
		long face = faces[i++];
		function_17dd80(mesh, &projection->quad, output, face, true, projection->radius,
			*(short const *)(definition + 2), faces, &face_count, secondary, &secondary_count);
	}
	if ((byte)g_444a38[*(short const *)(definition + 2)].flags)
	{
		short remaining = secondary_count;
		while (remaining > 0)
		{
			short group_count = 0;
			for (short i = 0; !group_count && i < secondary_count; ++i)
			{
				long first_face = secondary[i];
				if (first_face == NONE)
					continue;
				short j;
				long face;
				plane3f first_plane;
				decal_face_plane_17fd20(mesh, first_face, &first_plane);
				faces[group_count++] = first_face;
				secondary[i] = NONE;
				for (j = i + 1; j < secondary_count; ++j)
				{
					face = secondary[j];
					if (face != NONE)
					{
						plane3f plane;
						decal_face_plane_17fd20(mesh, face, &plane);
						if (g_444a38[*(short const *)(definition + 2)].maximum_angle * 0.017453292f >= decal_normal_angle_17fd20(&first_plane.n, &plane.n) &&
							projection->radius * 0.05f > function_17d900(mesh, face, &first_plane) &&
							projection->radius * 0.05f > function_17d900(mesh, first_face, &plane))
						{
							faces[group_count++] = face;
							secondary[j] = NONE;
						}
					}
				}
				long selected_face = NONE;
				real selected_minimum, selected_maximum;
				point3f start, end;
				plane3f selected_plane;
				for (j = 0; j < group_count; ++j)
				{
					face = faces[j];
					long edge_index = mesh->faces[face].first_edge;
					long first_edge = edge_index;
					do
					{
						s_decal_mesh_edge const *edge = &mesh->edges[edge_index];
						bool reverse = edge->faces[1] == face;
						point3f const *a = &mesh->vertices[edge->vertices[!reverse]].position;
						point3f const *b = &mesh->vertices[edge->vertices[reverse]].position;
						real da = (real)fabs(plane_distance_to_point(&projection->quad.plane, a));
						real db = (real)fabs(plane_distance_to_point(&projection->quad.plane, b));
						real minimum, maximum;
						if (da > db)
						{
							maximum = da;
							minimum = db;
						}
						else
						{
							minimum = da;
							maximum = db;
						}
						if (selected_face == NONE || (selected_minimum >= minimum && selected_maximum >= maximum))
						{
							decal_face_plane_17fd20(mesh, face, &selected_plane);
							start = *a;
							selected_minimum = minimum;
							selected_maximum = maximum;
							end = *b;
							selected_face = face;
						}
						edge_index = edge->next_edges[reverse];
					} while (edge_index != first_edge);
				}
				vector3f axis;
				vector3d_from_points3d(&start, &end, &axis);
				s_decal_quad_17d9a0 quad;
				if (normalize3d(&axis) > 0.0f)
				{
					vector3f cross;
					cross3f(&selected_plane.n, &projection->quad.plane.n, &cross);
					real sign = dot3f(&cross, &axis) < 0.0f ? 1.0f : -1.0f;
					real angle = decal_normal_angle_17fd20(&selected_plane.n, &projection->quad.plane.n) * sign;
					real sine = (real)sin(angle);
					real cosine = (real)cos(angle);
					transform4x3f rotation;
					decal_transform_rotation_17fd20(&rotation, &axis, sine, cosine);
					transform4x3f matrix;
					vector3d_from_points3d(&start, &projection->matrix.position, (vector3f *)&matrix.position);
					decal_rotate_vector_17fd20(&rotation, (vector3f *)&matrix.position, (vector3f *)&matrix.position);
					decal_rotate_vector_17fd20(&rotation, &projection->matrix.forward, &matrix.forward);
					decal_rotate_vector_17fd20(&rotation, &projection->matrix.left, &matrix.left);
					decal_rotate_vector_17fd20(&rotation, &projection->matrix.up, &matrix.up);
					matrix.position.x += start.x;
					matrix.position.y += start.y;
					matrix.position.z += start.z;
					matrix.scale = 1.0f;
					function_17d9a0(&matrix, (real const *)&projection->bounds, &quad);
					for (long k = 0; k < 3; ++k)
					{
						real value = ((real const *)&matrix.up)[k];
						projection->orientation_bounds[k * 2] = value > projection->orientation_bounds[k * 2] ? projection->orientation_bounds[k * 2] : value;
						projection->orientation_bounds[k * 2 + 1] = value > projection->orientation_bounds[k * 2 + 1] ? value : projection->orientation_bounds[k * 2 + 1];
					}
				}
				else
					quad = projection->quad;
				for (j = 0; j < group_count; ++j)
				{
					function_17dd80(mesh, &quad, output, faces[j], false, projection->radius,
						*(short const *)(definition + 2), 0, 0, 0, 0);
				}
				remaining -= group_count;
			}
		}
	}
}

struct s_decal_bitmap_view_17ef10;
struct s_decal_sprite_sequence;
struct s_decal_sprite_frame;

/* Layout recovered from the preparation, projection and commit accesses. */
struct s_decal_preparation_17ef10
{
    s_decal_projection_17fd20 projection;
    box2f texture_bounds;
    short sequence_index;
    short frame_index;
    short bitmap_index;
    short unknown102;
    s_decal_bitmap_view_17ef10 *field_104_2;
    s_decal_sprite_sequence *sequence;
    s_decal_sprite_frame *frame;
};

struct s_decal_chain_state_17ee20
{
    bool reuse;
    byte unknown01[3];
    real radius_fraction;
    real color_fraction;
    real unknown0c;
    real unknown10;
    real angle;
    long sequence_choice;
};

struct s_180d84;
struct s_cluster_query;
struct s_180d81;
struct s_180d83;
long __stdcall function_180d80(s_180d84 const *preparation,
    transform4x3f const *transform, long tag_index,
    s_cluster_query const *placement, bool unknown0,
    s_180d81 const *output, s_180d83 *state);
bool function_17ef10(transform4x3f const *transform, long tag_index,
    s_decal_placement const *placement, vector3f const *direction, real radius,
    bool unknown0, short unknown1, long unknown2,
    s_decal_preparation_17ef10 *preparation, s_decal_chain_state_17ee20 *state);

// @retail 0x17ee20
bool function_17ee20(s_decal_mesh_view const *mesh,
    transform4x3f const *transform, long tag_index,
    s_decal_placement const *placement, vector3f const *direction, real radius,
    bool unknown0, long unknown1, long unknown2)
{
    bool result = false;
    s_decal_chain_state_17ee20 state;
    memset(&state, 0, sizeof(state));
    // retail stores the flag byte again after the seven dword clears
    state.reuse = false;
    while (tag_index != -1 && (short)placement->unknown20 != -1)
    {
        s_decal_preparation_17ef10 preparation;
        memset(&preparation, 0, sizeof(preparation));
        s_decal_output_17dd80 output;
        if (!function_17ef10(transform, tag_index, placement, direction, radius,
            unknown0, unknown1, unknown2, &preparation, &state))
            break;
        output.polygon_count = 0;
        function_17fd20(mesh, tag_index, &output, &preparation.projection, placement);
        tag_index = function_180d80((s_180d84 const *)&preparation,
            transform, tag_index, (s_cluster_query const *)placement, unknown0,
            (s_180d81 const *)&output, (s_180d83 *)&state);
        if (output.polygon_count > 0)
            result = true;
    }
    return result;
}

struct s_decal_recent_17ef10
{
    long tag_index;
    point3f position;
    real radius;
    point3f unknown14;
    long unknown20;
    real expires;
    dword frame;
};
struct s_decal_globals;
extern s_decal_globals *g_4ea94c;
extern __int64 g_485aa0;
long g_46dd4c = NONE;
point3f g_510c80;
short g_468cac[8] = {1, 1, -1, -1, 0, 1, 0, -1};
short g_468cc0[8] = {1, -1, -1, 1, 1, 0, -1, 0};

struct s_decal_definition_17ef10
{
    word flags;
    byte unknown02[4];
    word nearby_limit;
    byte unknown08[8];
    real minimum_radius;
    real maximum_radius;
    real nearby_scale;
    byte unknown1c[0x38 - 0x1c];
    real lifetime;
    byte unknown3c[0x8c - 0x3c];
    long bitmap_index;
};
struct s_decal_bitmap_view_17ef10
{
    short type;
    byte unknown02[0x3c - 2];
    long sequence_count;
    byte *sequences;
    long bitmap_count;
    byte *bitmaps;
};
struct s_decal_sprite_definition;
bool function_17cb00(s_decal_sprite_definition const *definition,
    short sequence_index, short frame_index, real scale,
    box2f *texture_bounds, box2f *position_bounds);
void function_142390(plane3f const *plane, transform4x3f *out);
vector3f *function_11d000(vector3f const *v, vector3f *out);

PRIVATE __forceinline real decal_time_17ef10()
{
    return g_510c54 && g_510c54->active
        ? (real)g_510c54->game_time * g_510c54->rate : 0.0f;
}

/* The shared scale-and-rotate functions 0x142570, 0x142640 and 0x1427f0, which
   retail expands inside 0x17ef10 (their scale tests are at 0x17ef6b, 0x17f501
   and 0x17f5bf, and 0x17f3c1). */
PRIVATE __forceinline void decal_point_to_world_17ef10(transform4x3f const *matrix,
    point3f const *point, point3f *out)
{
    real x = point->x;
    real y = point->y;
    real z = point->z;
    if (matrix->scale != 1.0f)
    {
        x = matrix->scale * x;
        y = matrix->scale * y;
        z = matrix->scale * z;
    }
    out->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
    out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
    out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

PRIVATE __forceinline void decal_vector_to_world_17ef10(transform4x3f const *matrix,
    vector3f const *vector, vector3f *out)
{
    real x = vector->i;
    real y = vector->j;
    real z = vector->k;
    if (matrix->scale != 1.0f)
    {
        x = matrix->scale * x;
        y = matrix->scale * y;
        z = matrix->scale * z;
    }
    out->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
    out->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
    out->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

PRIVATE __forceinline void decal_vector_to_local_17ef10(transform4x3f const *matrix,
    vector3f const *vector, vector3f *out)
{
    real x = vector->i;
    real y = vector->j;
    real z = vector->k;
    if (matrix->scale != 1.0f)
    {
        real inverse = 1.0f / matrix->scale;
        x = inverse * x;
        y = inverse * y;
        z = inverse * z;
    }
    out->i = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
    out->j = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
    out->k = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
}

/* Fills a slot of the recent-decal list; retail has it twice inside 0x17ef10,
   for the first empty slot (its lifetime test is at 0x17f2b4) and for the
   oldest one (0x17f222). The frame is the low half of the 64-bit counter at
   0x485aa0, which retail reads after the store of the expiry. */
PRIVATE __forceinline void decal_recent_fill_17ef10(s_decal_recent_17ef10 *entry,
    s_decal_definition_17ef10 const *definition, long tag_index,
    point3f const *position, real scale)
{
    entry->tag_index = tag_index;
    entry->position = *position;
    entry->radius = definition->maximum_radius * scale;
    entry->unknown14 = g_510c80;
    entry->unknown20 = g_46dd4c;
    entry->expires = 0.0f;
    entry->frame = *(dword const *)&g_485aa0;
    real const *lifetime = &definition->lifetime;
    if (*lifetime != 0.0f)
    {
        real time = decal_time_17ef10();
        entry->expires = *lifetime + time;
    }
}

// @retail 0x17ef10
bool function_17ef10(transform4x3f const *transform, long tag_index,
    s_decal_placement const *placement, vector3f const *direction, real radius,
    bool unknown0, short unknown1, long unknown2,
    s_decal_preparation_17ef10 *preparation, s_decal_chain_state_17ee20 *state)
{
    s_decal_definition_17ef10 const *definition =
        (s_decal_definition_17ef10 const *)g_4e3b44[tag_index & 0xffff].bytes;
    point3f position = placement->position;
    bool result = true;
    if (transform)
        decal_point_to_world_17ef10(transform, &placement->position, &position);
    if (definition->nearby_limit > 0 && !unknown2)
    {
        real scale = definition->nearby_scale;
        real now = decal_time_17ef10();
        long count = 0;
        if (scale == 0.0f)
            scale = 1.0f;
        for (long i = 0; i < 24; ++i)
        {
            s_decal_recent_17ef10 const *entry = &((s_decal_recent_17ef10 *)((byte *)g_4ea94c + 0x380c))[i];
            if (entry->tag_index && (entry->expires == 0.0f || entry->expires > now)
                && entry->tag_index == tag_index && entry->radius > 0.0f)
            {
                real distance = definition->maximum_radius * scale + entry->radius;
                vector3f offset;
                vector3d_from_points3d(&position, &entry->position, &offset);
                if (dot3f(&offset, &offset) <= distance * distance)
                {
                    if (++count >= definition->nearby_limit)
                        return false;
                }
            }
        }
        long chosen = NONE;
        dword oldest = 0;
        for (dword j = 0; j < 24; ++j)
        {
            s_decal_recent_17ef10 *entry = &((s_decal_recent_17ef10 *)((byte *)g_4ea94c + 0x380c))[j];
            if (!entry->tag_index || (entry->expires > 0.0f && now > entry->expires))
            {
                decal_recent_fill_17ef10(entry, definition, tag_index, &position, scale);
                chosen = NONE;
                break;
            }
            if (entry->frame <= oldest || !oldest)
            {
                chosen = j;
                oldest = entry->frame;
            }
        }
        if (chosen != NONE)
        {
            s_decal_recent_17ef10 *entry = &((s_decal_recent_17ef10 *)((byte *)g_4ea94c + 0x380c))[chosen];
            decal_recent_fill_17ef10(entry, definition, tag_index, &position, scale);
        }
    }

    vector3f normal = placement->plane.n;
    vector3f tangent, perpendicular;
    real cosine, sine;
    if ((definition->flags & 8) &&
        -0.0001f > dot3f(&normal, direction))
    {
        cosine = -1.0f;
        sine = 0.0f;
        if (definition->flags & 0x20)
        {
            transform4x3f basis;
            function_142390(&placement->plane, &basis);
            vector3f local;
            decal_vector_to_local_17ef10(&basis, direction, &local);
            long selected = 4;
            real minimum = FLT_MAX;
            for (long k = 0; k < 8; ++k)
            {
                vector2f axis;
                axis.i = (real)g_468cac[k];
                axis.j = (real)g_468cc0[k];
                normalize2d_fast(&axis);
                real dot = local.j * axis.j + local.i * axis.i;
                if (minimum > dot)
                {
                    minimum = dot;
                    selected = k;
                }
            }
            if (selected != 8)
            {
                tangent.i = (real)g_468cac[selected];
                tangent.j = (real)g_468cc0[selected];
                tangent.k = 0.0f;
                perpendicular.i = (real)g_468cc0[selected];
                perpendicular.j = (real)-g_468cac[selected];
                perpendicular.k = 0.0f;
                decal_vector_to_world_17ef10(&basis, &tangent, &tangent);
                decal_vector_to_world_17ef10(&basis, &perpendicular, &perpendicular);
            }
            else
            {
                tangent = basis.left;
                perpendicular = basis.up;
            }
        }
        else
        {
            cross3f_staged(&normal, direction, &tangent);
            cross3f_staged(&normal, &tangent, &perpendicular);
        }
    }
    else
    {
        if (!state->reuse)
            state->angle = function_259d0(&g_4e7408->seed, NULL, 0, 0.0f, 6.2831854820251465f);
        real angle = state->angle;
        cosine = (real)cos(angle);
        sine = (real)sin(angle);
        function_11d000(&normal, &tangent);
        cross3f_staged(&normal, &tangent, &perpendicular);
    }
    normalize3d(&tangent);
    normalize3d(&perpendicular);
    preparation->projection.matrix.position = placement->position;
    preparation->projection.matrix.up = normal;
    preparation->projection.matrix.forward.i = perpendicular.i * cosine - tangent.i * sine;
    preparation->projection.matrix.forward.j = perpendicular.j * cosine - tangent.j * sine;
    preparation->projection.matrix.forward.k = perpendicular.k * cosine - tangent.k * sine;
    preparation->projection.matrix.left.i = tangent.i * cosine + perpendicular.i * sine;
    preparation->projection.matrix.left.j = tangent.j * cosine + perpendicular.j * sine;
    preparation->projection.matrix.left.k = tangent.k * cosine + perpendicular.k * sine;

    preparation->field_104_2 = (s_decal_bitmap_view_17ef10 *)g_4e3b44[definition->bitmap_index & 0xffff].bytes;
    if (preparation->field_104_2->sequence_count > 0)
    {
        if (unknown1 != NONE)
            preparation->sequence_index = unknown1;
        else
        {
            if (!state->reuse)
                state->sequence_choice = random_index(&g_4e7408->seed, (short)((short)preparation->field_104_2->sequence_count - 1));
            preparation->sequence_index = (short)(state->sequence_choice < 0 ? 0
                : state->sequence_choice > preparation->field_104_2->sequence_count - 1
                    ? preparation->field_104_2->sequence_count - 1 : state->sequence_choice);
        }
    }
    else
        preparation->sequence_index = 0;
    preparation->frame_index = 0;
    if (radius == 0.0f)
        radius = 1.0f;
    if (!state->reuse)
        state->radius_fraction = function_x82e52f(&g_4e7408->seed, NULL, 0);
    preparation->projection.radius = ((definition->maximum_radius - definition->minimum_radius)
        * state->radius_fraction + definition->minimum_radius) * radius;
    if (preparation->field_104_2->type == 3 && function_17cb00((s_decal_sprite_definition const *)definition,
        preparation->sequence_index, 0, preparation->projection.radius,
        &preparation->texture_bounds, &preparation->projection.bounds))
    {
        preparation->sequence = (s_decal_sprite_sequence *)(preparation->field_104_2->sequences + preparation->sequence_index * 0x3c);
        preparation->frame = (s_decal_sprite_frame *)(*(byte **)((byte *)preparation->sequence + 0x38) + preparation->frame_index * 0x20);
        preparation->bitmap_index = *(short *)preparation->frame;
    }
    else
    {
        real aspect = 1.0f;
        if (definition->flags & 0x100)
        {
            byte *data = preparation->field_104_2->bitmaps + preparation->bitmap_index * 0x74;
            aspect = (real)*(short *)(data + 6) / (real)*(short *)(data + 4);
        }
        preparation->projection.bounds.x0 = 0.0f - preparation->projection.radius;
        preparation->projection.bounds.y0 = 0.0f - preparation->projection.radius * aspect;
        preparation->projection.bounds.x1 = preparation->projection.radius;
        preparation->projection.bounds.y1 = preparation->projection.radius * aspect;
        preparation->texture_bounds.x0 = preparation->texture_bounds.y0 = 0.0f;
        preparation->texture_bounds.x1 = preparation->texture_bounds.y1 = 1.0f;
    }
    if (!unknown0)
    {
        s_bitmap_predict_view *data = (s_bitmap_predict_view *)(preparation->field_104_2->bitmaps + preparation->bitmap_index * 0x74);
        D3DTexture *texture = NULL;
        if (data->last_frame > g_4e6488)
            texture = data->texture;
        if (!texture)
        {
            _mm_prefetch((char const *)&data->flags, _MM_HINT_T0);
            _mm_prefetch((char const *)&data->data_offset, _MM_HINT_T0);
            _mm_prefetch((char const *)&data->data_offset1, _MM_HINT_T0);
            _mm_prefetch((char const *)&data->data_offset2, _MM_HINT_T0);
            _mm_prefetch((char const *)data->texture, _MM_HINT_T0);
            if (!texture_cache_bitmap_get_texture((s_bitmap_data *)data, 2, 0.0f)
                && !function_12ce00((s_bitmap_data *)data, 2, 0.0f))
                result = false;
        }
    }
    if (result)
    {
        function_17d9a0(&preparation->projection.matrix, (real const *)&preparation->projection.bounds, &preparation->projection.quad);
        preparation->projection.orientation_bounds[0] = preparation->projection.orientation_bounds[1] = preparation->projection.matrix.up.i;
        preparation->projection.orientation_bounds[2] = preparation->projection.orientation_bounds[3] = preparation->projection.matrix.up.j;
        preparation->projection.orientation_bounds[4] = preparation->projection.orientation_bounds[5] = preparation->projection.matrix.up.k;
    }
    return result;
}

struct s_effect_source;
struct s_collision_result_1697c0;
struct s_slot_entry_list;
extern s_slot_entry_list *g_4e0340;
bool g_46dd48 = true;
real function_30bf0(vector3f *vector);
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);
plane3f *function_1428b0(transform4x3f const *matrix, plane3f const *plane, plane3f *out);
int __stdcall function_1429d0(transform4x3f const *matrix, long count,
    point3f const *source, point3f *destination);

// score 363 (was 430): kept in M3 lane 13 r163 (h2m fast with both matched callers 0x17a8a0 and 0x23aad0, plain check
// 363, callers MATCH): the deterministic restore and the neighbour search as one exit (search under `!deterministic &&
// radius test && (world hit || excluded bound)`, then `if (deterministic)` restore), 430 -> 368 at retail's 1787 B;
// `cluster` as a `long` (retail stores it as a sign-extended dword) 363 (428 on the old body). Left: frame 0x1178
// against 0x1170; retail keeps the vector in EBP, the source in ESI, the point in EDI and the sixth argument in BL with
// `excluded` in memory, where this build keeps `excluded` in EDI, the point in ESI and the source in EBX; the search
// radius is x87 with a float 0.25 in retail (a double constant here; `0.25f` in the double expression folds to the same
// double constant, 363). Leads, not kept: the sixth parameter as a `bool` (retail tests it as BL, pushes the register
// whole to 0x17ee20's bool argument and re-reads the argument byte at the end; the callers' declarations follow, both
// callers still match) 429 on the old body, 421 with the long cluster, 385 on the kept body; the restore test after the
// radius test (retail's test order) 390; the collision query only for a missing or type-4 source and that test repeated
// to pick the collision record, as retail does with no found flag, 414; the old body's returns with the three
// constant-initialised locals declared above the seed block 443; `deterministic` declared first 417; the placement
// pointer declared first 387.
// M3 lane 7 r235 (plain checks: the reduced image builds this function at 415 even with the whole file listed or the
// full ballast link): kept, the search radius as plain float math (`radius * definition->maximum_radius * 0.25f`,
// retail's x87 sequence and float constant, the double casts gone) 363. A frame trace explains the 8 extra bytes: the
// `deterministic` local takes a 4-byte slot and the case-3 mesh pointer is spilled, where retail keeps the sixth
// argument (a bool) in EBX and later the mesh there. Tried: the axes loop bounded by NUMBEROF(axes) 363 (retail's
// unsigned `jb`); the neighbour placement renamed to sort after the collision record 363 (its slot does not move);
// the sixth parameter as bool on this body 385 (frame 0x1174; the argument is read from memory and `excluded` keeps
// EDI), with the constant-initialised locals above the seed block 412, with the float radius 385; the radius with a
// double `0.25` and no casts 398 (1773 B).
// Gemini lane GA r31 (not kept): 338 at 1787 B (frame 0x1170; retail's registers for the vector, the source, the
// point and the sixth argument up to line 61) by dropping the `deterministic` local for the parameter test, declaring
// world_hit, excluded and cluster above the seed block, the seed as bits[2] ^ bits[1] ^ bits[0], the mesh as `meshes +
// mesh_index * 0xc8` with + 0x70 at the two calls, the tail guard in retail's test order (alone 355), `bound` on the
// left of the neighbour test, an unsigned axes counter and the existing vector3d_from_points3d and vector3f_scale for
// the direction and the rays. Most of that gain is declaration, statement and operand order, kept only with a byte
// match, so it is held as a lead; the rest alone (the parameter test, the two helpers and the unsigned counter in this
// body's order) is 393 in the full check. vector3f_add_scaled was left out: it adds a helper instance in this file and
// moves the whole-image canaries 0x1c4590 and 0x24cf66. Also from that round: retail's sixth parameter is a bool (with
// the callers changed, retail's mov ebx); retail tests `!source || source->unknown00 == 4` again after 0x1697c0 (4
// instructions, 1787 B) and keeps `collision` and `axes` at the same stack offset with `adjacent` at 0xc8. Tried: the
// bool parameter with a found flag, a scoped collision record, an outer adjacent record and plain axes, about 390; the
// short-circuit `(source && source->unknown00 != 4) || function_1697c0(...)` and its spellings 349 (retail's size and
// re-test, but -1 and the radius take EBP, the vector moves to EBX and the sixth argument to CL).
// M3 lane 15 r156 (plain checks with 0x17a8a0, 0x23aad0, 0x17ee20, 0x17e490 and 0x17ed70, all MATCH each run; the
// reduced image still builds this file's cluster differently). Lead, not kept (held as a patch; match-only forms): 245 at
// 1787 B with frame 0x1170, retail's frame offsets and retail's registers through the head and the tail guard (aligned
// rows 54). It is the sixth parameter as `bool deterministic` (no local; both callers' declarations follow) with: the
// head from the collision record through the type arms in its own block (the axes table then shares the record's slot,
// as retail); the collision query only for a missing or type-4 source and that test repeated inside the found block to
// pick the record (`if (!placement || placement->unknown00 == 4) placement = &collision;`, retail's re-test); the mesh as
// the 0xc8-byte record pointer with + 0x70 added at both 0x17ee20 calls (retail's `add ebx, 0x70`: the case-3 mesh then
// holds EBX and the frame drops to 0x1170); the tail guard in retail's test order (radius, parameter, hit or excluded:
// this moves the parameter into EBX, the vector into EBP from entry, the source into ESI and the point into EDI);
// world_hit declared above the seed block; `bound ==` on the left of the neighbour test; the axes loop bounded by
// `sizeof(axes) / sizeof(axes[0])` (retail's `jb`). Steps: the bool parameter alone 385 (1776 B), with the block 404,
// with the re-test 352, with the mesh record 414 (frame 0x1170, the -1 constant takes EBP), with the tail order 251, with
// world_hit above the seed block 245, with the bound and the axes bound 245. Left on that lead: retail's two -1 entry
// stores ahead of the seed test (any -1 local declared above the seed block brings the constant back into EBP: all three
// 353, in main's order 353, excluded or cluster alone 352/352); the copy's `lea eax, [esp + 0x6c]` (ours reuses the
// compare's ECX, 2 bytes short, which also changes the neighbour loop's padding); the neighbour loop's direction loads in
// xmm1/xmm2/xmm3 for i/j/k where retail has xmm3/xmm1/xmm2 (the order follows the origin rows' loads, reversed: with the
// rows written y, z, x the loads take retail's registers but the j and k products still differ); the axes loop's pointer
// base (+0x70 against retail's +0x74: the rays through vector3f_scale or a named axis pointer give retail's base but turn
// the ray product round). Other forms: the head as a file-local forceinline helper with out-pointers 357 (1771 B, the
// out-pointers are scalar-replaced); `&collision != placement` 252 (the compare turns round); the scaling through
// vector3f_scale 247 (same loop code); the origin through vector3f_add_scaled the same code (fast screen); the natural
// forms alone (bool parameter, axes bound, world_hit above the seed block) 385; the bool parameter with world_hit,
// excluded and cluster above the seed block and the tail order, without the block 379 (callers 0x17a8a0 and 0x23aad0 lost).
// M3 lane GB r38 (18 plain trials with 0x17a8a0, 0x23aad0, 0x17ee20, 0x17e490 and 0x17ed70 MATCH unless noted; control 363):
// on HEAD, typed s_decal_mesh_def_17e670 (+0x70 mesh_data) 384 (1769 B, frame 0x1174), + separate neighbour vector3f delta
// 384 (same code), + vector3f_scale / inline search_radius * 2.0f / dword j 385 (1768 B), + c_type_47f957 unknown24 385
// (0x17ed70 stays MATCH). On r156's 245 lead (re-measured 245 at 1787 B, +0x4e with typed s_decal_mesh_def_17e670):
// short-circuit `||` form 389 (with sep delta + inline length 359, with length before axes + vector3f_scale 367 recovering
// lea esi,[esp+0x74] without reversing ray products, with c_type_47f957 + -1 above seed 385, with direction/start in head
// block 362); on the 245 base, s_decal_placement world at top of axes loop + length before axes + vector3f_scale 246 (with
// vector3f_add_scaled) / 247 (with c_type_47f957), fixing world.unknown24=-1 placement; vector3f_add_scaled + vector3f_scale
// in neighbour loop 245 (same neighbour XMM code); decal_placement_copy(out, in) 319-356 (breaks 0x17ed70 at 42, confirming
// (in, out) is retail's parameter order). Body unchanged.
// M3 lane 1 r181 (fast screen with the file's matched functions, 0x22bbca, 0x17a8a0 and 0x23aad0, all MATCH; it reads 363
// here as in the full build; body unchanged): the seed XORed high word first 363, with the constant first 363, from the
// point's components read as dwords 363 (all the same code); the neighbour loop's mesh lookup inside the hit block 416
// (1761 B); the neighbour record's -1 initialiser just before its collision query 363.
// M3 lane 6 r258 (plain checks with 0x17ef10's file mates, 0x17a8a0 and 0x23aad0, all MATCH; control 363): the
// `deterministic` local dropped for `(byte)unknown0` tested and passed at each use (the parameter kept a long) 383; the
// axes counter as a dword 363 (retail's `jb` now, the score unchanged); both 383; the world arm storing `center` to
// g_510c80 as the mesh arm does 363 (same code); `center` assigned once ahead of the two type arms 431 (1761 B).
// M3 lane 1 r185 (h2m fast with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0; plain check 355 with the callers
// and 0x17fd20 MATCH). 363 -> 355, not kept at review (operand order is kept only when it finishes a byte match; a lead):
// the neighbour search's guard tested in the order retail executes it (the radius product, then the flag, then hit or
// excluded bound; retail reads the definition's radius before it tests the flag).
// Tried: excluded, cluster and world_hit initialised above the seed block (retail stores the two -1s and the false there)
// 361, with world_hit first or cluster first 361/361, with the guard order 353; the sixth parameter declared `bool
// deterministic` with no local (both callers' declarations too) plus that move 412 (1776 B). On 355: that parameter alone
// 409 (both callers lose their match); `bound ==` on the left of the neighbour test 355; the axes counter a dword bounded by
// the table's element count 355; the axes ray through the existing vector3f_scale 349 (lead, under 8), with the neighbour
// direction scaled through it too 349, with the axes origin through vector3f_add_scaled 349; the neighbour direction
// alone through vector3f_scale 355.
// M3 lane 1 r188 (fast screen with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0; control 363, the matched ones
// MATCH throughout; body unchanged): a missed query clearing the placement pointer in place of the found flag
// (`placement = query ? &collision : NULL;`, then `if (placement)`) 416 (1773 B); the mesh arm reading the excluded
// bound first and indexing the bounds by it 409 (1760 B); both mesh indices as longs 363; the collision record's -1
// set just ahead of its query 363; the world arm's two position copies as one chained assignment 363 (the last three
// the same code).
// The frame still uses 0x1178 against 0x1170. With the full-score preview, typed instance fields and retaining
// the supplied-record test each gave 363. Searching only after a found hit gave 398, saving the seed only when
// replacing it 402, three component-wise origin loops 1133, the point setter at all three origins 363, a separate
// scaled neighbour ray 368, an axis pointer walk 388, skipping a degenerate neighbour 363, initial-hit scratch
// scoped apart from the neighbour direction 399, a raw mode byte 383, and choosing the record before the query 411.
// GA45 (24 fast trials across 2 batches on faithful 12-VA fast list, control 363 at 1787/1787 B, all 8 matched peers
// MATCH throughout; body unchanged): on HEAD, head `{ ... }` block 397 (1776 B), mesh without +0x70 384 (1769 B), both
// 384, existing `vector3d_from_points3d` + `vector3f_add_scaled` + `vector3f_scale` 357 (1787 B, -6 under bar). On the
// 245 lead (control 245, al 55, mk 33): `vector3f_add_scaled` for neighbour and axes origins 245 (al 50, mk 28), plus
// `world` declared at top of axes loop 245 (al 48, mk 26; fixes `world.unknown24=-1` placement; only 4 hunks remain);
// with `vector3f_scale` for axes ray 245 (al 63, mk 39); neighbour `vector3d_from_points3d` + `vector3f_scale` 247 (al 75);
// neighbour `length` before `origin` 244 (al 68), `length * dir` 245 (al 50); `length` before `axes` 245 (al 89; + `world`
// top 245, al 87), inline `search_radius * 2.0f` in axes 246 (al 65), manual axes origin + `vector3f_scale` 246 (al 61);
// `excluded`/`cluster`/`world_hit` before `if (!g_46dd48) return;` 256 (al 54, mk 32; keeps `vector` in EBP without `-1`
// CSE into `0x1697c0` pushes, confirming why `-1` beats `vector` when initialized after the guard), after guard before
// `definition` 388 (1796 B), after `saved_seed` 353 (with ternary `placement` 352), `short cluster` before seed 409,
// `direction = *vector` before seed 385; ternary `placement` from `source` 357; `if (placement == &collision) ; else`
// 245 (al 50); only `collision` in head block 245 (al 55).
// M3 lane 14 r180 (fast screen with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0; control 363, the matched ones
// MATCH unless noted). Reading from the allocator: the placement pointer (priority 165) takes EBX because 0x17ee20
// takes it in EBX, and the sixth argument as a `bool` parameter gets no register candidate (its four uses are
// memory operands, cost 0), where retail loads it whole into EBX at entry, tests BL and pushes EBX at the first
// 0x17ee20 call, then re-reads the stack byte; a forced-ranking search on the bool shape lists eight register
// moves, best single decision the placement EBX -> ESI. Forms: the bool parameter (callers' declarations too) with
// the neighbour direction through vector3d_from_points3d, both origins through vector3f_add_scaled and both scalings
// through vector3f_scale 387 (1774 B); the bool parameter with the two mesh pointers as the 0xc8-byte records and
// + 0x70 at the 0x17ee20 calls 396 (1787 B); the bool parameter with the tail guard in retail's order (radius,
// parameter, hit or excluded) 409 (0x17a8a0 6 and 0x23aad0 32: both lost); the bool parameter with the query under
// `placement && placement->unknown00 != 4 || query` and the missing-or-type-4 test repeated inside to pick the
// collision record 368 (1771 B). Lead, match-only forms (the repeated test and the guard's operand order): those
// two with the bool parameter and the mesh records 282 (1766 B, first difference +0x21, callers MATCH). Restored.
// Taking the excluded bound and center from the mesh copy scored 365, the saved center as point
// input 364, both transforms from the selected hit 378, and both search inputs plus center input 386.
// Saving the world hit before copying scored 390. Carrying the hit kind, classifying the world hit
// before dispatch, or carrying its record scored 403/380/406. Reusing the initial direction for the
// mesh ray scored 361, or 406 after copying the ray in. A separately copied ray also scored 406.
// NOT kept: the two-point gain shares direction buffers that retail keeps apart. The frame stays 0x1178.
// Ending the nearby-list scope before the six probes scored 363, a pointer range 376, a shared
// probe length 402, and returning after a completed world hit 363. Reusing the primary origin for
// the nearby or axial rays scored 402/401, or 400 for one common outward origin. All three shrink
// the frame to 0x116c, four bytes below retail. A common world/instance projection call scored 452.
// Resolving the excluded index from the surviving instance record scored 423, or 406 when the accepted hit
// carries it into the search. Both use a 0x1174 frame. Paired axial probes grouped by axis or by sign scored
// 431/440, a diagonal-initialized table 447, one signed direction 527, and a pair per axis 470. Consuming
// each table entry in place as its scaled ray scored 401 and grew the frame to 0x11b4.
// AO r10 (fast with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0, all MATCH each run; control 363). Retail's
// slots: the collision record and the axes table share +0x6c, the neighbour record is at +0xc8 and the probe record at
// +0x124; here the neighbour record shares the axes table's slot and the collision record sits above both. Forms: both
// probe origins through the existing point_offset_along_vector 388 (1791 B); the neighbour origin alone through it 363
// (same code); the sixth parameter as `bool` with the local kept as its copy 386 (1775 B, frame 0x1174: the copy is
// propagated and the parameter still gets no register); the body under `if (g_46dd48)` with no early return 363 (same
// code); the probe record declared once ahead of the axes loop 363; the neighbour record declared once ahead of its loop
// 395 (1792 B); the neighbour direction through vector3d_from_points3d alone 398 (1773 B); the mesh arm's local
// direction declared with `direction` 363.
// W2 r1318 (same fast list, control 363; body unchanged): the flag as a `byte` local copy of the low byte 383, and no
// local with `(byte)unknown0 != 0` at each use 383. Retail pushes the whole dword it loaded into EBX at the first
// 0x17ee20 call (0x17e7fb) and re-reads the byte at 0x17ed47; that needs a `bool` parameter, whose declarations
// are in other files (unknown_175bd0.cpp, unknown_23aa70.cpp), so it is out of this lane's scope.
// F544 (control 363, frame 0x1178). On the bool, scoped hit, mesh base and radius-first lead, discard type 4
// then promote a query hit 382, select inside success 374, resolve to record or null 422. With the repeated
// source test, chain both default indices before seeding 385, carry the supplied record across the seed,
// default before saving it or XOR the point in a loop 353 each. Initial vector3f_assign 316, or ecx, -1
// but both callers lost (6/32). On 245 with the world record first, both origins via real_point3d_set,
// point_offset_along_vector or aggregates 245 each, both rays via vector3f_assign 245, vector3f_scale 246
// (axes base +0x74 but five padding bytes). Input memcpy or initial point setter with early defaults
// 353/353, late defaults and world record first 245/245. NOT kept: order, repeated test and parameter type.
// Still +0x4e on 245, late index stores, copy reuses ECX, neighbour products and axes base differ.
// F556 on the scoped bool form with both -1 indices before seeding and the world record first.
// Begin the collision record before seeding 354 or before normalization 350, scope the initial
// point with the record 350, assign the cluster only on a hit 316 (1774 B), unsigned indices 350.
// Set the material only for a new query 344, select a const hit on success 354, copy the seed
// words with memcpy 420, save the seed only in deterministic mode 313, separate query directions
// 350. NOT kept: type, order and repeated test. The 313 frame is 0x1170 but EBP still carries -1
// through the query instead of the input vector. The original frame remains 0x1178.
// M3 lane GD r89 (19 untried compiled fast trials across 3 batches on faithful 12-VA/9-VA fast lists, all matched
// peers MATCH unless noted; control 363 at 1787/1787 B, +0x1, fr=0x1178, al=176, mk=139; body unchanged): retail's
// caller parameter order `(tag_index, point, vector, radius, unknown0, unknown1, unknown2, source)` (updating both
// callers) ties 363 (`1787 B`, callers MATCH), with `bool deterministic` 385 (`1776 B, fr=0x1174`, callers MATCH),
// with `short unknown1` + `point3f *unknown2` 387 (`1772 B`, callers MATCH), with typed `0xc8`-byte mesh record 396
// (`bool`) / 384 (`long`); on HEAD, typed `s_decal_bound_17e490` (`matrix` + `mesh_index`) and inline seed accessors
// tie 363, scoped head block alone 397 (`1776 B`), scoped ternary query 399 (`1775 B`), `word unknown24 = 0xffff` with
// `vector3f_add_scaled` + `vector3f_scale` + `dword j` 357 (`1787 B, al=152, mk=115`, -6 under bar), `vector3f_add_scaled`
// on `start`/neighbour/axes + `vector3f_scale` 357 (`al=153, mk=116`), and member copy method taking `in` 377 (breaks
// 0x17ed70 at 42). On r156's held 245 lead (`fr=0x1170`, callers MATCH): retail parameter order ties 245 (`al=69,
// mk=58`), + `short unknown1` + `point3f *unknown2` 150 (`1788 B, al=72, mk=62`: positional shift from `movsx`, not
// retail), + all three defaults pre-seed 388 (`1796 B`, `-1` still takes EBP, and 412 with `word unknown24 = 0xffff`);
// axes `vector3f_scale` recovers retail's `lea esi, [esp+0x74]` at 245 (`1787 B, al=61, mk=39`; same 245 with `word
// unknown24 = 0xffff` or member copy taking `out` keeping 0x17ed70 MATCH; member copy taking `in` 160 at `al=59, mk=36`
// while breaking 0x17ed70 at 42). Body unchanged at 363.
// M3 lane GC r88 (25 untried compiled fast trials across 3 batches with all 9 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH every run, 0 caveats on 0x17e670;
// control 363 at 1787/1787 B, +0x1, fr=0x1178, al=319, mk=100; body unchanged): on HEAD (7), `switch (placement->unknown00)`
// 382 (`1776 B`, + existing `c_type_47f957` 382), inline `vector3f_scale` passed directly in `function_1697c0` 357
// (`1787 B`, -6 under bar; + existing `point_offset_along_vector` + `dword j` 357 at `mk=86`; + inline `real_point3d_set`
// 376), `do...while (false)` head 777 (`2095 B`), and diagnostic `decal_placement_copy(out, in)` returning `out` 363
// (`0x17ed70` MATCH). On r156's held 245 lead (`fr=0x1170`, `mk=27`, callers MATCH): `switch (placement->unknown00)` 201
// (`mk=91`), inline `vector3f_scale` in `function_1697c0` 245 (recovers `lea esi, [esp+0x74]` with `mulss xmm1, xmm0`
// on `i`/`j`), `do...while (false)` head with pre-seed `-1` 768 (`2074 B`; + `c_type_47f957` 768; post-seed 735; stops
// `-1` from stealing `EBP`, yielding `or ecx, -1`), `goto` pre-seed 412 (`1796 B`), axes `point_offset_along_vector` /
// manual origin / `length * i, length * j, k * length` all 245, neighbour `length * i, j * length, k * length` / inline
// `vector3f_scale` / `0.01f * dir` / `vector3f_assign` all tie 245 (`191` on the copy-return base), and a 3-iteration
// component loop 625 (`2087 B`). Held diagnostic lead (NOT kept: edits `0x17ed70`'s body and uses the match-only 245
// base): changing `0x17ed70` to `(out, in)` returning `out` (or a member copy method returning `this`) keeps `0x17ed70`
// MATCH (`in` in `ECX`, `out` in `EAX`) and fixes the `mov ecx, esi; lea eax, [esp+0x6c]` copy call setup, dropping the
// 245 lead to 191 (`1787/1787 B, +0x4e, al=129, mk=24`, 203 consecutive instructions byte-exact), and with axes
// `vector3f_scale` (or a file-local right-hand-scale helper) to 158 (`1787/1787 B, +0x21`, all 9 peers MATCH). Body
// unchanged at 363.
// F620: collision_reference_get_data for the first instance, world hits, both primary paths,
// neighbours or all four paths 441/404/428/415/423. Extra calls, both callers lost except on 415.
// Native 0x5c results with s_location for the first hit, probes or both 363 each. Byte parameter 383,
// bool with native results 385, initial copy_vector 369, initial point_offset_along_vector 363.
// On the scoped bool form with indices before/after seeding, copy_vector 291/318 (both callers lost),
// native results 350/245. Early defaults still take EBP on 350, late stores still differ at +0x4e on 245.
// NOT kept: order and repeated source test, held as patches. Original frame 0x1178 against 0x1170.
// AC762: Typed section table and signed index held separately to both mesh calls 409 (frame 0x117c).
// Point output with the full selection dword 363, plus bool mode 385, plus section and bound matrix
// instead 400, all three 402. One maximum radius in the search arm with separate seed restore 397
// (0x116c), at the original guard 391 (extra float spill), named diameter 363. Const axes, aggregate
// ray or all three point aggregates 363 each. In-place scale_particle_vector_2b 363, both rays via
// vector3f_assign with vector3d_from_points3d 398. Both center copies via memcpy 363, continue on
// missed or wrong probe hits 363, first miss to shared seed cleanup 373 (EBP holds -1).
// Typed output, bool and section with scoped collision 403 (section saved at +0x38), with direct
// miss to cleanup 387 (1787 B, +0x11). The latter gets frame 0x1170 and hits at +0x6c/0xc8/0x124
// without retesting the source, but EBP holds -1, EBX the vector and CL the mode. Restored.
// M3 lane GC r96 (15 untried compiled fast trials across 2 batches with all 9 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH when both caller declarations
// follow, 0 caveats on 0x17e670; body unchanged): on HEAD (9), vector3f_add_scaled + vector3f_scale + dword axes
// counter with scale_particle_vector_2b or with world declared at top of the axes loop both 357 (1787 B, -6 under
// bar, NOT kept); world_hit/excluded/cluster initialized ahead of if (!g_46dd48) (early return or enclosing if)
// 362/362 (1787 B); world_hit above seed with axes vector3f_scale and dword counter 363; scoped collision block
// alone 397 (1776 B); reusing direction as the axes ray 401 (1776 B); bool parameter with 0xc8 mesh record, vector
// helpers, dword counter and top-of-loop world 402 (1773 B); bool parameter with pre-guard defaults 414 (1776 B).
// On the held 245 lead (6): pre-guard world_hit/excluded/cluster (early return, enclosing if, or with point3f *
// output parameter) 255 (1787 B, +0xa, keeping vector in EBP without -1 CSE, but emitting the three stores ahead
// of the enable branch); scale_particle_vector_2b, point_offset_along_vector with length*i and right-hand j/k, and
// adjacent declared before the neighbour loop (with or without point3f * output) all tie 245 (1787 B, +0x21);
// reusing direction as the axes ray 296 (1767 B). Body unchanged at 363.
// F637. Separate seed restore and search arms 428. Indexed section at the primary or both
// instance submissions 431/437, with a Boolean input at the primary 410 (0x1170, mode in CL).
// Copy on source identity 369, select world probes by the excluded index 390, effect source
// position and cluster 363. Updating the source on a trace 364, retaining admission for the
// copy 395, copying an instance on admission 394. Both callers lost at 369 and 395.
// On the scoped Boolean form with early indices, updating the source 361 gets the entry
// registers and immediate pushes but omits the second source test. Recheck at success 385,
// with admission tested first 350, inside trace success 350, on the selected placement 355.
// NOT kept: type, order and repeated tests, held as patches. Both 350s put -1 in EBP,
// the vector in EBX and the mode in CL. The original frame is still 0x1178 against 0x1170.
// F646. Use the writable hit after copying 415, separate neighbour direction 373,
// normalize only for a trace 407, TAG_GET 363, assign cluster only on a hit 408.
// In-place inset 410, three scaled offsets 394, also scale both rays 392, consume
// bounds in order by count 397, aggregate input components 377. Frame still 0x1178.
// On the scoped Boolean form with early indices, aggregate input 316 gets both ECX
// stores but loses both callers. In-place inset 440, writable hit after copying 413.
// With late indices, writable hit 416, three scaled offsets 256 at +0x4e.
// The latter gets the entry registers but the two default stores still follow the seed.
// NOT kept: repeated source test, order and type. Held as patches.
// M3 lane 1 r254 (fast screen with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0, the matched ones MATCH each
// run; control 363 at 1787 B): the keyword `inline` on one callee's definition at a time (it stays out of line, so this
// function loses that callee's register summary): on 0x142700 403; on 0x1427f0 363; on 0x1428b0 403; on 0x1429d0 363;
// on 0x17e490 363; on decal_placement_copy 363; on 0x17ee20 363. Body unchanged.
// M3 lane 16 r282 (fast screens with this file's functions, 0x22bbca, 0x17a8a0 and 0x23aad0, the matched ones MATCH
// each run; control 363). On the held lead rebuilt from its recipe above (245 at +0x4e): the copy helper's parameters
// as (out, in) returning `out` (retail's call sets ECX = source before EAX = destination) 189, 0x17ed70 still MATCH;
// with that, the axes ray through vector3f_scale 160 at +0x21. Left there: the two -1 entry stores, the neighbour
// loop's XMM registers and products, and the axes ray products. Axes on the 189 form: length computed in the loop
// 190, that with vector3f_scale 161; the probe record declared at the loop's top 191, with length in the loop 192;
// the ray rows ahead of the origin rows 191; a named axis pointer 190 (retail's +0x74 base, the i and j products
// length-first), that with length in the loop 191. Neighbour on the 160 form: the existing scale_particle_vector_2b
// with a named length or the product inline 160/160 (same code); the origin rows y, z, x 166 (the loads take
// retail's xmm3/xmm1/xmm2, the products stay length-first); the ray rows j, k, i 159; both 161; the ray rows k, j,
// i 166; the products with `search_radius * 2.0f` written in each row 215 (1802 B), with rows y, z, x 218; the
// neighbour direction a loop-local vector (the first one scoped to the head) 160 (same code), with length declared
// beside it 160 (all three products in place), with length where it is 189, declared ahead of the neighbour record
// 189. Reading: the compiler orders a product's operands by a rank, higher first; the direction's fields rank below
// length, so each product copies length and multiplies, where retail's j and k products are in place (their fields
// rank above length) and its i product is not. Head on the 160 form: world_hit, excluded and cluster above the seed
// test (retail's store position) in two orders and as one declaration 403/403/403, with the indices typed dword 403
// (1791 B: the -1, shared with the collision query's -1 arguments, takes EBP from the vector). On main's body: the
// copy helper (out, in) returning `out` with the axes ray through vector3f_scale 357 (under 8), that with the bool
// parameter and the mesh record pointer 404 (1772 B). Body unchanged.
// M3 lane GB r175 (13 untried compiled fast trials across 2 batches with all 9 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH every run, 0 caveats on 0x17e670;
// control 363 at 1787/1787 B, +0x1, fr=0x1178; body unchanged): on HEAD (9): nested radius-first tail guard 355
// (1787 B, al=310, mk=83; NOT kept: same tail-guard test order as lane 1 r185's held 355); named axis pointer with
// dword counter 357 (1787 B, -6 under bar); union cluster/leaf location in s_decal_placement and const pointers on
// placement/bound both tie 363 (1787 B); random local pointer + high-word-first seed + point_offset_along_vector +
// vector3f_scale + dword counter 367 (1776 B); random local pointer alone 368 (1787 B); typed 0xc8 mesh entry struct
// 384 (1769 B, fr=0x1174); neighbour length before origin 393 (1792 B); if (!deterministic) ... else restore_seed
// 400 (1776 B, fr=0x116c). On r156's held 245 lead (4, fr=0x1170): neighbour point_offset_along_vector + inline
// vector3f_scale 245 (1787 B, +0x4e); both point_offset_along_vector + axes vector3f_scale 247 (1787 B, +0x21);
// random local pointer or file-local inline tag/seed getters with pre-seed defaults both 353 (1787 B, +0x11: -1
// still takes EBP). Body unchanged at 363.
// M3 lane 16 r285 (fast screens with the file's matched functions, 0x22bbca, 0x120790, 0x14a300, 0x11cf50, 0x11e5e0,
// 0x23a6f0, 0x17a8a0 and 0x23aad0, all MATCH each run; control 363). On main's body, each on top of the copy
// helper as (out, in) returning `out` with the axes ray through vector3f_scale (357 again, -6): the axes loop bounded
// by `sizeof(axes) / sizeof(axes[0])` 357; the neighbour direction through vector3d_from_points3d 357; both mesh
// pointers as the 0xc8-byte record with + 0x70 at the two 0x17ee20 calls (no bool parameter) 384 (1769 B); the
// sixth parameter as `bool deterministic` (both callers' declarations too, callers MATCH) 388 (1771 B). Body
// unchanged.
// Lane AO r21 (fast with the file's matched functions, 0x22bbca, 0x17a8a0 and 0x23aad0, all MATCH; control 363). Kept,
// same code (363): the bound's mesh index and the BSP's mesh table as named fields of their records in place of the
// raw 0x34 and 0x13c reads, the start point and the neighbour origin through the existing point_offset_along_vector,
// and the neighbour ray scaled in place through vector3f_scale. Tried: the seed's words xored in retail's load order,
// the world-hit global copied from the centre 363 each (same code); the axes ray through vector3f_scale 357 (under 8),
// with the axes origin through point_offset_along_vector too 357, that origin alone 388 (1791 B); the neighbour
// difference through vector3d_from_points3d 401 (1771 B); the axes as a function-local static table 583 (1597 B).
// M3 lane 1 r265 (fast screens with 0x17a8a0, 0x23aad0, 0x17ed70, 0x17ee20, 0x17e490 and 0x22bbca, the matched ones
// MATCH each run; control 363; the screen of this function alone reads 396 for the first form, so list the peers).
// Retail stores the two -1s and the hit flag ahead of the parameter test from one `or ecx, -1`; the chained `excluded =
// cluster = -1;` with world_hit, all declared above the seed block, gives that (the -1 is no longer shared with the
// collision query's -1 arguments) but the tag index then takes EDI: 361 (a declaration move under 4); that with the
// sixth parameter as `bool` (callers' declarations too, callers MATCH) 417 (1771 B); with the copy helper as (out, in)
// returning `out` and the axes ray through vector3f_scale 395 (1773 B; those two alone 357 again); with the tail guard
// testing the radius product first 353; with world_hit left below the seed block 361. Body unchanged.
// M3 lane GB r179 (12 untried compiled fast trials across 2 batches with all 9 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH every run, 0 caveats on 0x17e670;
// control 363 at 1787/1787 B, +0x1; body unchanged): on HEAD (5): explicit subtracted start point, post-seed chained
// `excluded = cluster = -1`, and post-seed `cluster = excluded` all tie 363 (`1787 B`, identical code); `0xc8` mesh
// record base with `+ 0x70` at both 0x17ee20 calls plus axes `point_offset_along_vector`, `vector3f_scale`, `dword`
// counter and top-of-loop `world` 385 (`1769 B`, frame `0x1174`); enclosing `if (g_46dd48)` with pre-seed chained `-1`
// and axes helpers 394 (`1774 B`). On r156's held 245 lead with pre-seed `world_hit`/`excluded`/`cluster` (7, frame
// `0x1170` unless noted): pre-seed `cluster = excluded`, pre-seed chained `excluded = cluster = -1`, and passing
// `excluded` for both `-1` query arguments all score 385 (`1787 B, +0x11`: `-1` still beats `bool deterministic` for
// EBP across the five uses including `unknown24`, shifting `vector` to EBX); nested `if (radius * 2 > 0.2f) { if
// (!deterministic && ...) }` 350 (`1787 B, +0x11`); split `if (deterministic)` restore arms inside and after the
// radius guard (with `short` or `word` `unknown24`) 440/440 (`1765 B`, frame `0x1108`); enclosing `if (g_46dd48)` with
// nested restore 442 (`1749 B`). Body unchanged at 363.
// M3 lane GA r181 (13 untried compiled fast trials with all 9 matched peers 0x17e490, 0x17d9a0, 0x17d900, 0x17ed70,
// 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH every run, 0 caveats on 0x17e670; control 363 at 1787/1787
// B, +0x1; body unchanged): on HEAD (7 trials), existing `c_type_47f957` + explicit subtracted start + axes
// `point_offset_along_vector` + `vector3f_scale` + `dword` counter scores 357 (`1787 B`, -6 under bar); inline
// `search_radius * 2.0f` in axes `vector3f_scale` + `point_offset_along_vector` + `dword` counter scores 357 (`1787 B`,
// -6 under bar); `bool deterministic` parameter (updating both callers' declarations) + `c_type_47f957` + axes helpers
// + `dword` counter scores 386 (`1772 B`, frame `0x1174`); chaining `function_1427f0` directly into `function_17ee20`
// scores 388 (`1787 B`, frame `0x1184`); axes `point_offset_along_vector` + manual right-hand `axes[j] * length` +
// `dword` counter scores 388 (`1791 B`); plain struct assignment `collision = *placement` scores 401 (`1788 B`, inline
// block copy instead of calling `0x17ed70`); shared search-block `origin` + reusing `direction` in axes via
// `vector3f_scale` scores 417 (`1760 B`, frame `0x1160`). On r156's held 245 lead (6 trials, frame `0x1170` unless
// noted): splitting neighbour `length = search_radius * 2.0f` between `origin.x` and `origin.y` ties 245 (`1787 B,
// +0x4e`, same three length-first multiplies); axes `point_offset_along_vector` + manual right-hand `axes[j] * length`
// scores 247 (`1787 B, +0x21`, anchors pointer at `axes[0].i` instead of `axes[0].k`); chaining `function_1427f0` with
// a shared search-block `origin` scores 249 (`1772 B, +0x21`); reusing `direction` in axes via `vector3f_scale` scores
// 249 (`1771 B`, frame `0x1164`); pre-seed `world_hit`/`excluded`/`cluster` with either `c_type_47f957` + subtracted
// start or passing `(excluded, cluster)` to the first `function_1697c0` both score 344 (`1787 B, +0x11`, `-1` still
// promoted to EBP). Body unchanged at 363.
// M3 lane GB r187 (20 untried compiled fast trials across 2 batches with all 9 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH unless noted, 0 caveats on 0x17e670;
// control 363 at 1787/1787 B, +0x1, fr=0x1178; body unchanged): on clean HEAD (8 trials): axes
// `point_offset_along_vector` + `vector3f_scale` + `dword j` + top-of-loop `world` + `bound ==` left scores `357`
// (`1787 B, al=166, mk=86`, -6 under keep bar, NOT kept); replacing `bool found` with a `goto` past the primary
// dispatch (`363`, `1787 B`) and `vector3f_add_scaled` start + mesh lookup after `decal_placement_copy` (`363`,
// `1787 B`) both tie HEAD; reusing `collision` for `adjacent` (`393`, `1791 B, fr=0x1164`) or for both `adjacent`
// and `world` (`387`, `1787 B, fr=0x1108`), memberwise `vector3f_assign` on `axes[0..5]` (`398`, `1773 B`), pre-seed
// `world_hit`/`excluded`/`cluster` + high-word-first seed XOR + `goto` (`403`, `1765 B`), and short-circuit `||`
// with repeated source test on HEAD (`414`, `1787 B`) all regress. Match-pursuit trials on the `decal_placement_copy(out,
// in)` returning `out` + `bool deterministic` + scoped collision + `0xc8` mesh + radius-first tail-guard base (12
// trials, NOT kept: edits `0x17ed70` and uses match-only forms): short-circuit `||` base scores `416` (`1796 B,
// +0x11, fr=0x1170, al=142, mk=66`; same `416` with pre-seed `memcpy` direction copy, mixed neighbour scaling, or
// axes `point_offset_along_vector` + `vector3f_assign`; `394` with pre-seed `vector3f_assign` or component direction
// copy, breaking `0x17a8a0` and `0x23aad0`); on the `if (found)` + repeated-test `160` base (`1787 B, +0x21,
// fr=0x1170, al=59, mk=39`, all 9 peers MATCH): pre-seed `excluded`/`cluster` with `memcpy` direction copy keeps
// `vector` in `ebp` and ties `160` (`al=59, mk=39`, still sinking `or eax, -1` below the seed block), mixed
// neighbour scaling ties `160`, `goto` replacing `bool found` scores `416` (`1796 B`), pre-seed `vector3f_assign`
// scores `395` (`1804 B`, breaking both callers), and top-of-loop `world` + axes `point_offset_along_vector` +
// `vector3f_assign(&ray, axes[j].* * length)` scores `191` (`1787/1787 B, +0x4e, fr=0x1170`, dropping aligned diffs
// to `al=44, mk=24`, leaving only the 3-instruction pre-seed `-1`, the neighbour XMM `xmm3/xmm1/xmm2` products, and
// the axes `esi` base offset). Body unchanged at 363.
// AC790. Discard a type-4 source before the query join 410, with a scoped primary hit 415.
// Select a read-only hit after admission 364, default to the query record 409, use record identity
// for query and copy 432. Read-only selection with a bool mode 408, typed section entries 385,
// both 408, plus scoped hit 411, or scoped ownership 407. The last two get the 0x1170 frame
// and hit slots at +0x6c, +0xc8 and +0x124 but EBP holds -1 through the query instead of the input vector.
// Dispatch on a resolved kind 399, with source recheck 414, kind from the trace 414, scoped kind
// with bool and sections 389. The original frame is 0x1178 and its last return is nine bytes early.
// M3 lane GB r190 (15 valid untried compiled fast trials across 2 batches with all 9 matched peers 0x17e490,
// 0x17d9a0, 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17a8a0 and 0x23aad0 MATCH every run, 0 caveats on
// 0x17e670; control 363 at 1787/1787 B, +0x1, fr=0x1178; body unchanged): on clean HEAD (11 trials): caching
// `s_decal_bsp_17e490 *` in case 3, compound `*=` in neighbour ray scaling, reversed `0.2f <` radius guard,
// `c_type_47f957` on `s_decal_placement::unknown24` alone (keeping `0x17ed70` MATCH and dropping the three manual
// `-1` stores), and `s_effect_source const *` parameter (both callers updated) all tie `363` (`1787 B`); `short`
// seventh parameter alone (both callers updated) scores `365` (`1787 B`); axes `length` inside the loop with
// `point_offset_along_vector` + `vector3f_scale` + `dword j`, `c_type_47f957` + top-of-loop `world` + axes
// `point_offset_along_vector` + `vector3f_scale` + `dword j`, and a file-local right-hand vector-scale helper (in
// axes alone or at both loops) with top-of-loop `world` + `point_offset_along_vector` + `dword j` all score `357`
// (`1787 B`, -6 under keep bar, NOT kept); caching `s_decal_bsp_17e490 *` in both case 3 and the neighbour loop
// scores `417` (`1761 B`). On the diagnostic `160` base (4 trials, NOT kept: edits `0x17ed70` and uses match-only
// forms): a file-local right-hand vector-scale helper in the axes loop with top-of-loop `world` +
// `point_offset_along_vector` (paired with right-hand scaling or mixed-order scaling in the neighbour loop, with or
// without `c_type_47f957` + explicit subtracted start) scores `158` (`1787/1787 B, +0x21, fr=0x1170`), recovering
// retail's `lea esi, [esp+0x74]` axes base and `movss xmm1, [esi-8/-4]; mulss xmm1, xmm0` on `i`/`j` (leaving only
// `mulss xmm0, [esi]` on `k`, the pre-seed `-1` stores, and the neighbour XMM products); pre-seed chained `excluded =
// cluster = -1` with `c_type_47f957` still promotes `-1` to `ebp` at `412` (`1796 B, +0x11`). Body unchanged at 363.
// F660. Separate query and decal views for the primary hit, both probes or all three records
// 363 each. The native query record with a writable instance view 398. Default to the local
// hit and accept a supplied one with the success flag 409, query by address 411. Both test
// BL but still normalize the byte and use the 0x1178 frame.
// On the scoped Boolean form the three query views give 245 at 1787 bytes with late indices,
// still +0x4e, or 350 with both defaults before the seed. The latter shares -1 in EBP with
// both query arguments. After positive admission, recheck the supplied hit 355, prefer the
// local hit 416, choose by conditional expression 354. Accept a borrowed hit and success
// together 349 or query by address 417. NOT kept: parameter type, scope, order and repeated
// source test. At 349 the second test is missing. At 245 the copy still reuses ECX.
// On the original entry, positive admission and a conditional choice 426, one decision for
// the query and selection 364, also for the copy 395 (0x17a8a0 and 0x23aad0 lose at 6/32).
// M3 lane 16 r295 (fast screens, every matched peer MATCH each run; control 363 at 1787 B, +0x1): one named diameter
// shared by the neighbour ray and the six probe rays 407 (1765 B); the neighbour's mesh looked up at its projection
// call 419 (1761 B); the neighbour's bound compared by its index in the bounds instead of by address 418 (1808 B); the
// deterministic flag read before the seed is saved 413 (1760 B); the probe loop ended by a placed flag in its
// condition 390 (1787 B); the neighbour's direction transformed into its own local, as the primary hit's is, 392 (1792
// B). Repeats: the excluded index set first and used to index the bounds 409, the published point and the center
// assigned in one chain 363. Body unchanged.
// @retail 0x17e670
void function_17e670(point3f const *point, s_effect_source *source, long tag_index,
    vector3f const *vector, real radius, long unknown0, long unknown1, long unknown2)
{
    if (!g_46dd48)
        return;
    s_decal_definition_17ef10 const *definition =
        (s_decal_definition_17ef10 const *)g_4e3b44[tag_index & 0xffff].bytes;
    dword saved_seed = g_4e7408->seed;
    bool deterministic = (byte)unknown0 != 0;
    if (deterministic)
    {
        dword const *bits = (dword const *)point;
        g_4e7408->seed = bits[0] ^ bits[1] ^ bits[2] ^ 0xdeadc0de;
    }
    long excluded = -1;
    long cluster = -1;
    bool world_hit = false;
    point3f center;
    vector3f direction = *vector;
    function_30bf0(&direction);
    point3f start;
    point_offset_along_vector(point, &direction, -0.01f, &start);
    s_decal_placement collision;
    collision.unknown24 = -1;
    s_decal_placement *placement = (s_decal_placement *)source;
    bool found = true;
    if (!placement || placement->unknown00 == 4)
    {
        found = function_1697c0(0x20800007, &start, vector, -1, -1,
            (s_collision_result_1697c0 *)&collision);
        placement = &collision;
    }
    if (found)
    {
        cluster = (short)placement->unknown20;
        if (placement->unknown00 == 1)
        {
            world_hit = true;
            center = placement->position;
            g_510c80 = placement->position;
            g_46dd4c = 0;
            function_17ee20((s_decal_mesh_view const *)g_4e0340, 0, tag_index,
                placement, vector, radius, deterministic, unknown1, unknown2);
        }
        else if (placement->unknown00 == 3)
        {
            s_decal_bound_17e490 *bound = &((s_decal_bsp_17e490 *)g_4e0348)->bounds[placement->unknown3c];
            s_decal_mesh_view const *mesh = (s_decal_mesh_view const *)(((s_decal_bsp_17e490 *)g_4e0348)->meshes + bound->mesh_index * 0xc8 + 0x70);
            transform4x3f const *matrix = (transform4x3f const *)bound;
            if (placement != &collision)
                decal_placement_copy(placement, &collision);
            excluded = placement->unknown3c;
            center = placement->position;
            function_142700(matrix, &collision.position, &collision.position);
            function_1428b0(matrix, &collision.plane, &collision.plane);
            vector3f local_direction;
            function_1427f0(matrix, vector, &local_direction);
            g_510c80 = center;
            g_46dd4c = 1;
            if (function_17ee20(mesh, matrix, tag_index, &collision, &local_direction,
                radius, deterministic, unknown1, unknown2) && unknown2)
                function_1429d0(matrix, 4, (point3f const *)unknown2, (point3f *)unknown2);
        }
    }
    if (!deterministic && definition->maximum_radius * 2.0f > 0.2f && (world_hit || excluded != -1))
    {
        real search_radius = radius * definition->maximum_radius * 0.25f;
        s_decal_bound_17e490 *nearby[1024];
        long count = function_17e490(excluded, cluster, &center, search_radius, 1024, nearby);
        for (long i = 0; i < count; ++i)
        {
            s_decal_bound_17e490 *bound = nearby[i];
            s_decal_mesh_view const *mesh = (s_decal_mesh_view const *)(((s_decal_bsp_17e490 *)g_4e0348)->meshes + bound->mesh_index * 0xc8 + 0x70);
            s_decal_placement adjacent;
            adjacent.unknown24 = -1;
            direction.i = bound->center.x - center.x;
            direction.j = bound->center.y - center.y;
            direction.k = bound->center.z - center.z;
            if (function_30bf0(&direction) >= 0.0001f)
            {
                point3f origin;
                point_offset_along_vector(&center, &direction, 0.01f, &origin);
                vector3f_scale(&direction, search_radius * 2.0f, &direction);
                if (function_1697c0(0x800005, &origin, &direction, -1, -1,
                    (s_collision_result_1697c0 *)&adjacent) && adjacent.unknown00 == 3
                    && &((s_decal_bsp_17e490 *)g_4e0348)->bounds[adjacent.unknown3c] == bound)
                {
                    transform4x3f const *matrix = (transform4x3f const *)bound;
                    function_142700(matrix, &adjacent.position, &adjacent.position);
                    function_1428b0(matrix, &adjacent.plane, &adjacent.plane);
                    function_1427f0(matrix, &direction, &direction);
                    g_46dd4c = 2;
                    function_17ee20(mesh, matrix, tag_index, &adjacent, &direction,
                        radius, false, unknown1, 0);
                }
            }
        }
        if (!world_hit)
        {
            vector3f axes[6] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
            real length = search_radius * 2.0f;
            for (long j = 0; j < 6; ++j)
            {
                point3f origin;
                origin.x = axes[j].i * 0.01f + center.x;
                origin.y = axes[j].j * 0.01f + center.y;
                origin.z = axes[j].k * 0.01f + center.z;
                vector3f ray;
                ray.i = axes[j].i * length;
                ray.j = axes[j].j * length;
                ray.k = axes[j].k * length;
                s_decal_placement world;
                world.unknown24 = -1;
                if (function_1697c0(0x20800007, &origin, &ray, -1, -1,
                    (s_collision_result_1697c0 *)&world) && world.unknown00 == 1)
                {
                    g_46dd4c = 3;
                    if (function_17ee20((s_decal_mesh_view const *)g_4e0340, 0, tag_index,
                        &world, &ray, radius, false, unknown1, 0))
                        break;
                }
            }
        }
    }
    if (deterministic)
        g_4e7408->seed = saved_seed;
}
