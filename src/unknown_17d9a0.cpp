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
	byte unknown00[0x3c];
	point3f center;
	real radius;
	byte unknown4c[0xc];
};

struct s_decal_bsp_17e490
{
	byte unknown00[0xa0];
	s_decal_cluster_17e490 *clusters;
	byte unknowna4[0xa0];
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

struct s_decal_bitmap_group;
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
    s_decal_bitmap_group *field_104_2;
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
    bool unknown0, long unknown1, long unknown2,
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
PRIVATE __forceinline void decal_vector_17ef10(transform4x3f const *m,
    vector3f const *v, vector3f *out)
{
    vector3f scaled;
    if (m->scale != 1.0f)
        v = vector3f_scale(v, m->scale, &scaled);
    decal_rotate_vector_17fd20(m, v, out);
}

// score 837 (was 859; earlier 966, 967, 988 at r914, 987): the random angle, sequence choice and radius fraction drawn
// through the header's existing function_259d0, random_index and function_x82e52f (the file-local copies of the seed
// step removed) 849, and the flag tested as a plain mask (`definition->flags & 8`) 837 (machine 3 review trials on GA
// r29's 13-function fast list; full check 0 lost). M3 lane GA r29 reached 770 (3571/3591 B, +0x8, retail's `sub esp,
// 0x60` frame in place of 0x90, full check 0 lost), not kept at review: it writes out by hand, as scalar locals, the
// scale and rotate in decal_vector_17ef10, the transform of the placement position and the basis scale (existing
// helpers' bodies written out are reverted), drops the multi-use `matrix` and `bitmap` locals for repeated
// `preparation->` reads, fills an empty slot inside the loop as a second copy of the fill after it, and changes operand
// and store orders (kept only with a byte match). With a named angle local as well 835 (a gain of 2, not kept). What
// still differs in the 770 form: prologue `xor edi, edi` / `&placement->position` slot `[esp+0x20]` vs `[esp+0x14]`,
// loop 1 `count` in `esi` (retail spills `count` to `[esp+0x8c]` and keeps `g_4ea94c` in `esi`),
// `tangent`/`perpendicular` slot swap (`[esp+0x18..0x20]`/`[esp+0x24..0x2c]` vs retail
// `[esp+0x24..0x2c]`/`[esp+0x14..0x1c]`), `inverse` spill in normalize, `unknown1` loaded 32-bit vs `mov cx, word ptr`,
// and `0x12ce00`'s `movaps xmm1, xmm4` vs `xorps xmm1, xmm1`.
// M3 lane GA r29 (56 fast trials across 6 batches on 13-VA exact fast list with 11/11 matched peers MATCH; plain confirmed
// 770): full bundle with `bool placed` + 3 inline helpers (`decal_apply_point`/`vector_inverse`/`recent_fill`) 667 (3565 B,
// +0x21; without tail fixes 808); flag-free without extra helpers: `chosen = -1; break` with `real scale` 770 (the round's kept form, not kept at review; with
// 2-loop `recent` pointer 756/820, with `j == 24` 885/887, without `real scale` 824 at exact 3591 B); `bool placed` without
// extra helpers 684 (3571 B, 865/865 insns; with `real scale` 759/823, with `placement_position` ptr 769/817/852/862 at
// +0x21, `short unknown1` 744/754/810 at exact 3591 B); single-fill loop 895; keeping `bitmap` local 879; keeping `matrix`
// local 864; keeping orig `decal_vector_17ef10` 996 (`sub esp, 0x8c`); `cross3f` 865; `normalize_inline` 862; renaming
// `tangent`/`perpendicular` to `axis_u`/`axis_v` 852/817 (same slots); `count` before `scale == 0` 876 (`sub esp, 0x64`);
// caching `recent` across all 3 sites 935 (`sub esp, 0x68`).
// Earlier (859, was 966; earlier 967, 988 at r914, 987): retail keeps a bool result set true at entry in a dead argument home
// (0x17ef59) and returns it at the success exit (0x17fcc6) while both failures return 0, so the texture failure clears
// `result` and the projection is built only when it holds. Earlier: a mask test read as a field bit (TEST_FIELD_BIT) gives
// retail's load-and-shift; the rest still differs. (966 was the full build with stand-in SDK headers, 967 the reduced
// image: the result is a bool set true at entry, retail storing 1 into a dead argument home at 0x17ef59 and reading it
// back at the success exit, the texture failure clears it, and the 0x17d9a0 call and the orientation stores run under
// if (result).)
// Round 160 (m3 lane 14, fast and plain): kept, the scale-and-rotate helper as the existing vector3f_scale (into a local
// only when the scale is not 1) followed by the file's existing rotate helper (0x17fd20's, same row order): 966 -> 899
// (3551 B; aligned with esp offsets masked 1075 -> 1058 unaligned, exact aligned 226 -> 248); then the recent-decal
// array read from the decal globals at each use (no cached `recent` pointer; retail re-reads the global for the chosen
// entry): 899 -> 888 (3562 B, masked unaligned 1013, exact aligned 268); then the direction's inverse scale in the
// basis block through the existing vector3f_scale: 888 -> 859 (3578 B). On that block: the copy member by member with
// `*=` 893, with `inverse *` 893, with vector3f_scale 893; the copy kept and `inverse *` 889; vector3f_scale of the
// direction into the local or the plain copy in an else arm 858 (fast, -2 against the kept 860). decal_time_17ef10 as
// if/return 889 (same code), with a result local 900. On 860 (fast): the tangent and perpendicular crosses through
// cross3f in either arm or both 866 (same code each); the facing test through dot3f 897; the eight-direction loop's
// normalization through normalize2d_fast (dot y-first or x-first) 869. Its transform block is not
// retail's shape (retail keeps the scaled x, y, z in XMM0-2, scale in XMM3, each row then + the position): the copy goes
// through memory here. Tried: the transform reading placement->position directly with the position added in place 963
// (closest transform block: exact aligned 257); that with the output into a local first 972; the helper's rows as staged
// sums 972 (with the direct read 969); a whole copy of the input scaled member by member then rotated 902 (with the
// direct read 929), copied member by member with the direct read 1051 (frame 0x84), scaled through vector3f_scale 926. Left: frame 0x90
// (retail 0x60: retail keeps `count` in unknown2's home and `result` in preparation's), the recent-decal loops (retail's
// pointer walks the entry at +0x24 and keeps the loop index in EDI, the squared gaps sum x, z, y with the radius squared
// last; the test written sum-first 899 before the global change, 889 fast after it), the oldest-slot loop (retail duplicates the entry fill
// for the break path on the loop's own pointer) and every later block.
// M3 lane 12 r195 (fast): retail inlines existing transform helpers here, which our link keeps as calls (their
// file is /Ob1): the transform block through transform4x3f_apply_point 1163 (3288 B), the basis block's vector
// transforms through 0x142640 1295, plus the direction through 0x1427f0 1433, the texture fetch through 0x12360 964.
// The file's local vector-transform helper scaling x, y, z in registers (0x142640's shape) in place of the scaled
// copy: 975 (3476 B) with the frame down from 0x90 to 0x68 (retail 0x60); with the position read from the placement
// directly 965. Lead: that helper shape takes 0x28 off the frame.
// M3 lane 16 r199 (h2m fast; control 837): kept at the same count (same code): the perpendicular block through the
// existing 0x11d000 (its file is not /Ob1, so the call is expanded here as in retail) and the two normalizations
// through the header's normalize3d in place of this file's own copy. Tried: the second loop's index as a dword
// (retail's `jb`) 837 (same code); direct `preparation->projection.matrix` members, no matrix pointer 855; the bitmap
// group read back through the preparation's field at each use (the field typed to the view) 839; the orientation
// bounds read from the stored matrix.up 841; all four 918, the two member forms together 913; 0x11d000 given the
// placement's plane normal 881 (3565 B); the position through the existing transform4x3f_apply_point and the basis
// block through 0x1427f0 and 0x142640 as calls 1728 (2721 B: not expanded, their file is /Ob1), and as a diagnostic
// with that file built without /Ob1 991 (3448 B; 987 without the 0x11d000 call), so expanding the real transform
// helpers alone does not give retail's blocks either.
// M3 lane GA r38 (26 valid untried fast trials across 2 batches on 14-VA fast list, control 837 at 3592/3591 B, 10/10
// matched peers MATCH; body unchanged): `real angle = state->angle` 836 (3591 B), storing `preparation->sequence`
// before reading `sequence + 0x38` 836 (3591 B; combined 837 at 3591 B). Same code (837): `fetch_bitmap_texture`
// structure in `!unknown0`, retail recent-fill field order, renaming `tangent`/`perpendicular`, caching `byte *globals`
// across loops 1-2 only, `vector3d_from_points3d` + `dot3f` in nearby distance check, `matrix->up = normal` before
// `matrix->left`, flipped `< -0.0001f` facing test. Other trials: `short unknown1` 838 (0x17ee20 MATCH), `count = 0`
// before `scale == 0` 840, recent loop 1 pointer walk 841 (both loops 878), `dot3f` in basis 847, combo 847,
// `orientation_bounds` from `matrix->up` 859, caching `recent` across loops 1-2 only 867, basis `scaled_dir` pointer
// 876, direct `return false` on texture failure 884, `matrix_transform_vector` header in `decal_vector_17ef10` 884,
// dropping `input`/`output` copies in `if (transform)` (from `&placement->position` or in-place `&position`) 888 (with
// `matrix_transform_vector` 910, clean combos 903/913).
// M3 lane 14 r167 (h2m fast with 0x17e490 and 0x17ed70 MATCH; the reduced image builds this function at 841 at 3593 B
// for the full build's 837): the result declared just ahead of the texture test 868 (3582 B); one recent-entry pointer
// for the two loops with the fill reading the global 871 (3604 B); the basis block's two products through dot3f, either
// argument order, 848/848 (3583 B); the sequence clamp as an if / else-if / else chain on the state's choice with no
// local 857 (3599 B). Restored. Retail reading: its oldest-slot loop loads g_510c54 into ESI every pass so its empty-slot
// exit can fill the entry in place on the loop's own pointer (with the lifetime from that register), then jumps past the
// fill that follows the loop; the basis block runs two inlined vector transforms in 0x142640's shape (scale in
// registers, the zero k in XMM7) with the scale test repeated for the second one.
// M3 lane 6 r258 (plain checks with 0x17ee20, 0x17d9a0, 0x17e490, 0x17ed70, 0x17fd20, 0x17a8a0 and 0x23aad0, all MATCH
// unless noted; control 837). Reading: retail keeps `preparation` in EBP from entry and puts `result` and the nearby
// count in the dead homes of preparation and unknown2 (frame 0x60), reads the bitmap group back from the preparation at
// each use, and fills an empty recent slot in place on the loop's own pointer. Tried: the recent-entry fill as a
// two-caller inline helper, called in the loop on an empty slot and after it, with a placed flag 1075 (3768 B), with
// `chosen = -1; break;` 1069 (3763 B); the second loop's index as a dword 837 (same code); the position through the
// existing transform4x3f_apply_point call 1163 (3284 B, a call here; 0x17ee20 then 2); the matrix pointer declared at
// the top 867 (3582 B). Body unchanged.
// M3 lane 7 r246 (h2m fast with 0x17ee20 and 0x17e490; the reduced image builds this function at 841, control 841):
// the sequence clamp through the PIN macro other files define 841; the result declared first 841; the two axes
// declared perpendicular first 841; the sine declared ahead of the cosine 841; the time read ahead of the nearby
// scale 841 (all five the same code). Still blocked by retail's expansion of the transform helpers (their file is
// /Ob1). All restored.
// M3 lane 5 r264 (reduced-image screen, control 841, with 0x17e490, 0x17ed70 and 0x12ccf0 MATCH): the matrix's
// forward and left rows through vector3f_assign 842; the texture residency test in its De Morgan form 841 (same
// code); the result assigned from the two texture getters (`get || 0x12ce00`) 842 (3598 B); the recent entry's
// lifetime as one conditional expression 897 (3625 B); the aspect read through a short view of the bitmap size 841
// (same code). Body unchanged.
// M3 lane 5 r265 (reduced-image screen, control 841, same peers MATCH). Frame reading: the packer places locals in
// dead argument homes first and redoes the packing without them when the rest of the frame is 0x70 bytes or more;
// retail's rest is 0x60 (basis, tangent, perpendicular, normal and three cells), so it keeps result, the nearby count
// and the direction length in the homes of preparation, unknown2 and state. Ours keeps the scale helper's input and
// scaled copies and the two direction vectors in memory (its pointer may point to either copy), where retail's expanded
// transforms read their input into scalars. Forms: the scale helper as a copy scaled in place 900 (3551 B); the scale
// arm scaling into the output and rotating it in place 1140 (3833 B); the matrix's up stored right after its position
// 841 (same code); the transform's input read from the placement 876 (3579 B); the normal copied after the axis
// declarations 841 (same code). Diagnostic: no matrix pointer, the bitmap read back through the preparation's field
// and the orientation bounds from matrix.up together (re-measure) 918 (3651 B) though preparation then takes EBP and
// definition EBX as in retail; with the copy-then-scale helper 858 (3625 B). Body unchanged.
// M3 lane GA r42 (21 untried fast trials across 2 batches on 14-VA exact fast list, control 837 at 3592/3591 B, 11/11
// matched peers MATCH; body unchanged): on HEAD, typed decal globals view 837 (same code), null-pointer slot selection
// in loop 2 (`slot = candidate; break;` then `if (!slot && chosen != -1)`) 832 (3609 B, -5, moves length away from
// retail; with `real angle` and `preparation->sequence` stored first 828 at 3607 B, not kept: length moves away from
// retail), early-return `decal_recent_check_17ef10` helper alone 995 (3712 B). Match-pursuit lead on the 0x60-frame
// retail shape (`decal_apply_point`/`decal_vector`/`decal_inv_vector` + early-return `decal_recent_check_17ef10` with
// `decal_recent_fill_17ef10`, no `placed` flag or duplicated fill): reproduces retail's dual-fill loop layout (including
// hoisted `g_510c54` in loop 2 and direct exit past the fallback fill), puts `tangent` at retail's `[esp+0x24..0x2c]`
// and `length` at `[esp+0x94]` with spill-free `normalize3d`, dropping masked diffs to 130 (893 at 3553 B, +0xd, al 515;
// with `short unknown1` 880 at 3566 B, al 510, mk 129); renaming/reordering axes, `placement_pos` pointer, `up` before
// `left`, typed globals, `normal` after axes, and `x *= matrix->scale` all tie 893; `real scale = matrix->scale` before
// `if` 885 (3530 B, al 508, mk 134; with `short unknown1` 872, al 504, mk 133; `radius` first in fill 891; void helpers
// 885; `position` by value 904; `now` before `scale` 905); local `scale` inside `if` 916; null-pointer slot selection on
// 0x60 base 919 (3506 B, frame 0x64). Left on lead: hoisted `1.0f` at +0xd, `&placement->position` (`+0x14`) swapped
// with `perpendicular` (`+0x18..0x20`) displacing `scale`/`count`, and `/Ob1` on the transform helpers' file.
// The selected axes transformed in place or through one reused basis-space direction reduce the frame to 0x84 but score
// 863/860. Both signed table entries read once give 821 at 3598 bytes (retail 3591), still with the 0x90 frame.
// In-place position followed by point setter 837, available-slot countdown 874, oldest record retained by pointer 876,
// staged crosses 837, two-dimensional projection and normalized dot 844. Indexed normal bounds 836 at retail length.
// GA45 (18 fast trials across 2 batches on faithful 12-VA fast list, control 837 at 3592/3591 B, all 8 matched peers
// MATCH throughout; body unchanged): `basis_dot_xzy` in loop 1 850 (exact 3591 B, al 667 -> 646; + `real angle` +
// `preparation->sequence` before `+0x38` 852 at 3591 B, al 644), in facing test 895 (3560 B); `cross3f_staged` in both
// arms or perpendicular only 837/837; alias-free `decal_vector_17ef10` (split `if/else` calling existing `vector3f_scale`
// and `decal_rotate_vector_17fd20`) 1063 (3762 B, frame still 0x90), + direct `placement->position` and `vector3f_add`
// 898 (3642 B, + `basis_dot_xzy` 915), + non-aliasing `basis` `vector3f_scale` 921 (+ `real angle` + xzy 897, + direct
// `preparation->field_104_2`/`matrix` 979 at al 605, + xzy + angle 972 at al 601); non-aliasing `basis` `vector3f_scale`
// alone 835 (-2 under bar; + `real angle` + seq store 835 at exact 3591 B); `matrix->left` via `vector3f_scale` +
// `vector3f_add_scaled` 872 (3609 B); `planar_normalize` + `dot_product2d` in 8-dir loop 844 (3583 B, frame 0x8c);
// `selected == 8` arm swap 884 (3564 B); explicit De Morgan texture guard 837.
// GA49 (18 untried fast trials across 2 batches on faithful 12-VA fast list, control 837 at 3592/3591 B, fr 0x90, al 668,
// mk 381, all 8 matched peers MATCH throughout; body unchanged): `s_random_globals *random = g_4e7408` before `normal`
// (retail loads `g_4e7408` into EDI there) 847 (exact 3591 B, al 666, mk 376; at top 858; `dword *seed` 864); 0x17e490
// staged `dist_sq` in loop 1 867 (3603 B, mk 376; + `random` 837 at exact 3591 B, 865/865 insns, mk 371); existing
// `function_2477b1` in `decal_vector_17ef10` 965 (3679 B, fr 0x9c); by-value `decal_vector_17ef10` scaling `v` in place
// 899 (3550 B, fr 0x90, mk 363; without `input` or `input`/`output` 927 at 3518 B, fr 0x90, al 640, mk 352; + `random` +
// staged `dist_sq` 931 at 3513 B, fr 0x90, mk 323; + `placement_position` ptr 932); direct ternary sequence clamp 837
// (same code); basis `dir_ptr` 876 (3572 B); `half_x`/`half_y` bounds 854 (3574 B); nested texture `if` 837 (same code);
// `fabs >= 0.0001f` + `selected < 8` 852; `short k`/`selected` 866; 2-use `placement_position` ptr 837 (same code).
// Frame stays 0x90 (vs retail 0x60) while `vector3f_scale` takes `&v` and the real transform helpers' file stays /Ob1.
// M3 lane 12 r212 (reduced-image screen with 0x17e490, 0x17ed70 and 0x12ccf0, MATCH each run; control 841): BLOCKED-BY
// 0x142570 (the transform helpers' file is /Ob1, so they stay calls; retail expands them here, scale test and rows in
// registers from +0x20). Forms on the other blocks: the nearby count's step as its own statement 841; the oldest-slot
// test with `!oldest` first 869 (3582 B); the direction length as `sqrt(a * a + b * b)` 841; the transformed position
// written position first 841; the nearby distance written radius first 841. Body unchanged.
// M3 lane 6 r270 (fast screen with 0x17ee20, 0x17e490, 0x17ed70, 0x12ccf0, 0x17cb00, 0x17d9a0, 0x142390, 0x11d000 and
// 0x22bbca, all MATCH each run; control 837 at 3592 B). Still BLOCKED-BY 0x142570 (frame 0x90 against 0x60; the masked
// rows past the transform block are its slots and the vector transforms kept in memory). Tried: the second recent loop
// as a forceinline add helper whose empty-slot path calls a two-caller fill helper and returns, the oldest slot filled
// after the loop 989 (3705 B); the free or oldest slot chosen through an entry pointer with one fill-helper call 838
// (3603 B); the nearby scale as a conditional expression 876 (3570 B); the radius default as a named conditional 837
// (same code); the cosine and sine set after the flag-0x20 block 974 (3686 B). Body unchanged.
// M3 lane 4 r292 (fast screen with 0x17ee20, 0x17e490, 0x17ed70, 0x12ccf0, 0x17cb00, 0x17d9a0, 0x142390, 0x11d000 and
// 0x22bbca, all MATCH each run; control 837). The placement transform as one call to the existing point transform
// with a file-local forceinline redeclaration 1163 (3284 B: still a call, the declaration does not expand an /Ob1
// body); the transform reading `position` itself with only the output copy kept 888 (3560 B). Diagnostics on the
// helper (an existing helper's body written out, not keepable): this file's vector helper reading x, y, z into scalars
// and scaling them, with the orientation bounds from the stored up row, 954 (3494 B); that helper with no matrix
// pointer, the bitmap group read back through the preparation's field and the up-row bounds 873 (3577 B, frame 0x64
// against retail's 0x60, the closest frame so far; preparation still not in EBP from entry). Body unchanged; still
// BLOCKED-BY 0x142570 (retail expands it, 0x142640 and 0x1427f0 here; their file is /Ob1 and another lane's this round).
// M3 lane 13 r186 (fast screen with 0x17ee20, 0x17e490, 0x17ed70, 0x12ccf0, 0x17cb00, 0x17d9a0, 0x142390, 0x11d000 and
// 0x22bbca, all MATCH each run; without 0x22bbca listed the reduced image builds 0x17d9a0 and 0x17ee20 differently and
// this function at 841; control 837). Still BLOCKED-BY 0x142570 (its file is another lane's this round). With registers
// and frame offsets masked, 384 aligned differences remain, the largest the oldest-slot loop's second fill and the
// basis block's expanded transforms. Tried: the nearby radius (maximum radius times the nearby scale) named once for
// the distance test and the fill 869 (3577 B; retail multiplies again at the fill); the first recent loop's entry test
// as an early `continue` 850; the projection radius named for its five uses 871 (3560 B); the sequence count named for
// its three uses 863 (3584 B); the chain state's reuse flag read once into a local for its three tests 851 (3616 B).
// Body unchanged.
// M3 lane 1 r198 (fast screen with 0x17ee20, 0x17e490, 0x17ed70, 0x12ccf0, 0x17cb00, 0x17d9a0, 0x142390, 0x11d000 and
// 0x22bbca, all MATCH each run; control 837 at 3592 B, aligned rows 567, 498 with stack offsets masked, 241 with
// registers masked too). The lockstep count is misalignment from the first block on (37 to 50 differing rows in every
// 50), so the aligned counts are the guide. Tried: the bitmap group's field given the bitmap view's type and read
// through the preparation at each use, as retail re-reads it from there, 839 at retail's 3591 B (aligned 511/438/229:
// a lead, the lockstep count rises 2); the matrix read through the preparation's member at each use 867 (3581 B); both
// 913 (3645 B; aligned 501/434/219); the sequence parameter typed `short` (retail loads it as a word) 838 (3593 B),
// with the bitmap form 840. Body unchanged; still BLOCKED-BY 0x142570.
// M3 lane 3 r350 (H2M_FAST with 0x17ee20, 0x17e490, 0x17ed70, 0x12ccf0, 0x17cb00, 0x17d9a0, 0x142390, 0x11d000 and
// 0x22bbca, all MATCH each run; control 837 at 3592 B). The position, its transform and the nearby-decal block in a
// scope of their own 837 (same code: the frame stays 0x90 though retail reuses the position's cells for the tangent);
// the transformed position through real_point3d_set 837 (same code); the second axis's input formed after the first
// axis's transform 860 (3568 B); the texture block as a call of the existing 0x12360, whose body retail expands here,
// 902 (3521 B: it stays a call in our link); the scaled copy declared inside the scale branch 1045 (3745 B: the rotate
// is emitted in each arm). Reading: past the bitmap choice retail reads the bitmap group and the matrix's up row back
// through the preparation (in EBP from entry) and returns false straight from the texture failure, the shape of an
// expanded helper taking the preparation; no other retail function touches the recent-decal array, so a fill or check
// helper would have this one caller. Body unchanged; still BLOCKED-BY 0x142570.
// The placement still reserves 0x90 bytes against 0x60. Seeding the victim with slot zero gives 836 at 3591 bytes.
// Comparing against the selected record gives 906. Finding a free slot before the oldest gives 1206 by index or 899
// by pointer. Saving the first vacancy while counting gives 865, resolving the victim in that pass 902. Transforming
// only for a limited placement gives 881, selecting the source or transformed center 946, with vacancy discovery 927,
// and with a single reservation pass 936. A count bounded by the overlap limit gives 2487 and costs the caller match.
// One return after admission gives 867. Guarding publication and projection with the admission result gives 850.
// The 0x90 frame still exceeds retail's 0x60. Sharing the perpendicular after the angle choice scored 880,
// handling the snapped case first 882, returning each rotated vector 906, and passing it by value 917.
// Scaling both axes under one test scored 1056, an indexed in-place transform 869, and a shared scale loop 1045.
// Carrying the winning signed coordinates out of the scan scored 955 with either direct or cached candidate reads.
// Retail reloads both table entries with the winning index after the scan.
// The entry chooses between two vector addresses. One destination before the common rotation cuts 0x90 to 0x84,
// still above 0x60. Product first with a copy or vector3f_assign on identity 840/1037, rotating in place 875/986,
// identity first 850/1042 or in place 864/991. With the setter on identity and direct placement 1066/1014.
// Setting before the scale in a local or the output 1077/991, from placement 1069/983, with vector3f_add 1069/1002.
// On the direct placement with a local, set both axes in place together or one at a time 1069/1070, with the
// setter only on identity 1066/1072. Reusing one axis input with a local or output 1070/987, identity setter 1057/960 (0x68).
// On 960, assign the direction before scaling 991, set or copy on identity 1008/960, scale directly from
// the direction 960, use the matrix through preparation 987 (0x64). NOT kept: combined changes and a shorter body.
// Scaling mutable inputs before rotation 1041, also rotating the displacement in place 1033. Using the two final
// axes as mutable inputs 898 (frame 0x68), all three rotations in place 909, with vector3f_add on the point 903,
// keeping the second direction planar until needed 1010. On 898 a projection pointer 925, reading the stored
// bitmap group 909, both 869 (frame 0x64). With bounds from the up axis 875, original placement input 887,
// both 893. On 869 vector3f_assign on the normal load 871, up store 887, both 867, store with up bounds 893.
// Moving the normal out of EBX leaves the random state there. The definition still spills at +0x10.
// M3 lane GD r89 (18 untried compiled fast trials across 2 batches with 0x17e490, 0x17d9a0, 0x17d900, 0x17ed70,
// 0x17fd20, 0x17ee20 and 0x22bbca MATCH every run and 0 caveats on 0x17ef10; control 837 at 3592/3591 B, fr=0x90;
// body unchanged): typed sprite frame, sequence and bitmap entry structs, `vector3f_add` on transformed position,
// unary-minus projection bounds, nested `nearby_limit > 0` before loop 2, staged texture pointer in the residency
// block, `point3f *unknown2` (0x17ee20 MATCH), `dword flags`, `long frame`/`oldest`, and a combined typed decal globals
// + sprite/bitmap + `vector3f_add` + residency + `point3f *unknown2` form all tie 837 (`3592 B`; `dword flags` `3593 B`);
// `short sequence_choice` in `s_decal_chain_state_17ee20` 840 (`3591 B`); `vector3f_scale` + `vector3f_add_scaled` on
// `matrix->forward` 858 (`3591 B`) and both `forward`/`left` 866 (`3599 B`); `vector3f_rotate_into_axes` in
// `decal_vector_17ef10` 929 (`3642 B, fr=0x9c`); loop 2 pointer walk alone 835 (`3591 B`, -2 under bar); cached signed
// `g_468cac`/`g_468cc0` pair with `real angle` + indexed `orientation_bounds` 820 (`3597 B`), with `vector3f_add` +
// typed bitmaps 821 (`3598 B`), and with read-back `preparation->field_104_2` 842 (`3597 B`; NOT kept: extra word
// moves lengthen the body past retail's 3591 B and shift tail alignment). Still BLOCKED-BY 0x142570.
// M3 lane GC r88 (25 untried compiled fast trials across 2 batches with all 10 matched peers 0x17e490, 0x17d9a0,
// 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17cb00, 0x142390 and 0x12ccf0 MATCH every run, 0 caveats on
// 0x17ef10; control 837 at 3592/3591 B, +0x0, fr=0x90, al=838, mk=381; body unchanged): on HEAD, existing
// `dot_product2d_stepwise` and staged basis `x`/`y` dots tie 837; `bool sprite` flag on the type-3 branch 836 (`3591 B`,
// -1 under bar; + `real angle` + `dword j` + `preparation->sequence` stored first 837); `dword j` + `real angle` +
// `preparation->sequence` stored first 837 (`3591 B`); existing `vector3d_from_points3d` + `basis_dot_xzy` in loop 1
// 850 (`3591 B, al=812, mk=362`); staged facing dot 901 (`3553 B, mk=370`); all-staged clean combo 892 (`3562 B,
// al=809, mk=362`); `result = texture != NULL` 867 (`3602 B`); `short` sequence clamp 870 (`3609 B`); pointer `basis`
// local 876 (`3572 B`); `preparation->field_104_2` read-back + `real angle` + `dword j` 839 (`3591 B, al=742, mk=366`).
// Clean helper-only frame reduction (using existing `vector3f_scale` + `decal_rotate_vector_17fd20`, no hand-written
// transform bodies): `decal_vector_17ef10` scaling directly into `out` (`v = out`, dropping `scaled`) 863 (`3577 B,
// fr=0x84, mk=374`; ternary form 859; + `preparation->field_104_2`/direct matrix/`up` bounds 899 at `fr=0x84, al=746,
// mk=349`); combining that with in-place `position` + in-place `tangent`/`perpendicular` 885 (`3562 B, fr=0x68`;
// in-place from `position` 890; original helper with both in-place 932 at `fr=0x84`; scoped `position`..`nearby_limit`
// ties 885); adding `preparation->field_104_2` read-back reaches 896 (`fr=0x64, mk=353`), and also dropping `matrix`
// with `up` orientation bounds reaches 919 (`3650 B, fr=0x64, al=755, mk=339`, recovering `preparation` in `EBP` from
// entry and `result` in its dead argument home; scoped `position` or `basis` `local` ties 919, + staged `dist_sq` +
// random pointer 919 at `mk=331`, + `short unknown1` + `angle` + `dword j` 913). Still BLOCKED-BY 0x142570.
// M3 lane 15 r228: BYTE MATCH, HELD. A rewritten body matches all 3591 bytes in the full build, in two forms, each held
// as a patch because each costs a function that matches on main; main's body (837) stays.
// Form 1, the three shared transforms 0x142570, 0x142640 and 0x1427f0 (which retail expands here: scale tests at
// 0x17ef6b, 0x17f501 and 0x17f5bf, 0x17f3c1) as this file's own `__forceinline` copies: full check loses only the layout
// flipper 0x24cf66 (score 2); every other count as on main. Nothing was tried to win the flipper back. In that patch
// decal_vector_17ef10 has no caller left.
// Form 2, the three moved unchanged to src/unknown_1428b0.cpp (no /Ob1): 0x24cf66 and 0x1c4590 match, but 0x2907d0 (347)
// and its caller 0x2902b0 (329) are lost, since 0x2907d0 then expands 0x142570 where retail calls it, and 0xf3010 goes
// 1000 -> 1233. 0x2907d0 calling 0x142640 in place of its own copy of it: still 347.
// What the matching body needs, from 837 (reduced-image screen; aligned rows that differ in brackets):
// - one fill helper for a recent-decal slot, used in the loop's empty-slot exit and after the loop; the count cleared
//   ahead of the zero-scale test; `unknown1` a short; the angle named once; the facing test as dot3f of the normal and
//   the direction; the distance test with the dot first: 643 at 3591 B (46).
// - the frame counter's low half read through its address, so the load stays after the store of the expiry: 631 (43);
//   the plain cast on the final body 12 (3). `result` declared after the position copy 627 (42). The bounds stored x0,
//   y0, x1, y1: 628 (41).
// - `matrix.up = normal` ahead of the forward rows: with one more symbol 630 (15); between forward and left (19); ahead
//   of the position (28); the position after it (32, 34).
// - the expiry sum: retail loads the lifetime first. A field read always ranks below the time there, whatever the form
//   (named time, swapped operands, `+=`, conditional expression, time written out, out parameter: the same order each
//   time; double arithmetic gives x87 code, 660 to 675); a pointer to the lifetime with the time named gives retail's order. Without the pointer,
//   without the name or without both on the final body: 630 each.
// - the texture test through a local that starts NULL, as bitmap_predict_inline does: without it one pair of loads at
//   0x17f624 stays swapped (2).
// - cross3f_staged at the three cross products. cross3f compiles to the same instructions, but the operand orders above
//   follow the running symbol count, and its three locals per use bring the count into the range that matches (two uses
//   or three match; one use 203; none 861). This is a symbol-count effect, not something retail's code shows.
// - form 1 also needs the fallback slot named `entry` as in the loop (without it 634).
// Other forms: a `matrix` pointer local 846, for the matrix rows only 837; a `bounds` pointer local 12; the orientation
// block, the sequence choice, the bounds or the texture test each as a helper: no match alone or combined (13 to 274
// rows).
// copy_vector on the identity path 840, into the destination 863, before scaling 899, on the inverse 835,
// on both fallback axes 837. Shared sweep point 943, axes 912, both 1001, with the inverse frame 974.
// The follow transforms in the same four roles 947/917/975/939. transform_vector_into_frame_205be0 alone
// 831 (3596/3591, still a 0x90 frame, gain six), with normalize2d_fast 859, in place 905, planar dot 850.
// Sweep and inverse with one fill helper 870, preparation fields 945, both 885, shared products 860.
// NOT kept: one-caller fill and store order 864, typed sprites 864, parent point 864. The shared row point
// alone 962, with axes and inverse 995, on the typed path 862, also 862 with direction_scale. Planar dot
// and unsigned walk 850, attachment point alone 943 or with both writes 857, transforms in place 871,
// axes alone in place 849. The latter gets the 0x60 frame but reloads scale at +0x53. Both axes set by
// vector3f_assign 837, signed first and converted second coordinate 856 with either setter or direct stores,
// with the shared inverse 840.
// M3 lane GD r96 (121 compiled fast trials across 12 batches on the 13-VA fast list with all 12 matched peers 0x17e490,
// 0x17d9a0, 0x17d900, 0x17ed70, 0x17fd20, 0x17ee20, 0x22bbca, 0x17cb00, 0x142390, 0x12ccf0, 0x11d000 and 0x146630 MATCH
// every run unless noted, 0 caveats on 0x17ef10; control 837 at 3592/3591 B, +0x0, fr=0x90; body unchanged):
// - Real forms on HEAD (none lowers 837): replacing decal_time_17ef10 with existing game_time_get_seconds (0x146630,
//   non-/Ob1, expands cleanly here; 0x146630 stays MATCH) 837 (`3592 B`; + `short unknown1` 838 at `3593 B`; + `cross3f`
//   837; + `dot3f` facing 895); existing `normalize2d_fast` + `dot_product2d` 844 (`fr=0x8c`); existing
//   `vector3d_from_points3d` + 0x17e490-style staged squared distance (`i`, `k`, `j`) 867; direct typed
//   `preparation->sequence` and `preparation->frame` stores 837 (aligned 838 -> 836); texture pointer local initialized
//   to NULL 837; combined real-form bundle on HEAD 859 (`3595 B`, `fr=0x8c`).
// - Clean held lead (score 14 at retail's 3591/3591 B, +0x2f3, `fr=0x60`, 5 retail calls, aligned 132, masked 8; plain
//   full-image check confirmed 14 with all 12 matched peers plus 0x1c4590, 0x24cf66, 0x214ac0 and 0x214b80 all MATCH; held
//   as a patch): uses existing `game_time_get_seconds` (`0x146630`), `vector3d_from_points3d` + staged squared distance,
//   `normalize2d_fast` + `dot_product2d`, plain `cross3f` at all three sites, direct `preparation->sequence`/`frame`
//   stores, `short unknown1`, `preparation->field_104_2` read-back, direct `preparation->projection.matrix`, texture
//   pointer local initialized to NULL, and removes dead `decal_vector_17ef10` and `decal_time_17ef10` — eliminating the
//   earlier held patch's lifetime pointer, named time local, `cross3f_staged` padding, hand-written 8-direction
//   normalization, address-taken `g_485aa0`, and dead helper (recovering flipper `0x24cf66`).
//   Match-only parts in the held patch (why HEAD stays at 837): file-local `inline` copies of `0x142570` (with a local
//   `scale` before `x`/`y`/`z`, without which score rises to 864), `0x142640` and `0x1427f0` (their file is `/Ob1` and
//   outside this queue), a one-caller two-site `__forceinline` recent-slot fill helper (plain `inline` stays out of line
//   at 909; adding a separate record helper breaks `0x11d000` expansion, 837..873 with 6 calls or 1180 with 7), and
//   statement orders (`result` after `position`, `matrix.up` before `forward`, `bounds` as `x0, y0, x1, y1`, reverting
//   each alone gives 18, 28, 16; `now` before `scale` 864).
//   Remaining 14 differing lines on the held patch: 12 lines from the two `g_485aa0` loads (0x17f214, 0x17f2a8) hoisted
//   above `entry->expires = 0.0f` because `g_485aa0` is declared separately from the address-taken `0x485a88..0x485ae0`
//   global block (explicit `long` cast, implicit cast, inline getter, or `expires` before `unknown20` all tie 14), plus 2
//   lines at 0x17f624 (`mov edx, [esp+0x94]` / `mov edi, [g_4e7408]` swap; 2..3 `cross3f_staged` with stepwise vector
//   rows fix 0x17f624 to 0 but flip 3 loop-1 tail lines at +0x233 for score 15; dropping both stepwise vector rows and
//   the texture pointer local gives 862 at +0xd; `planar_normalize`, `bitmap_predict_inline` texture shape, named time
//   in fill, and 3x `cross3f_staged` without stepwise rows tie 14; `dot_product2d_stepwise` 19, `0.0f ==` loop-1 test
//   20, `angle` inlined 35, local `scale` in vector/inverse transforms 538/539/45, random-state/seed/recent pointers
//   449/91/561, minimum-radius/max-sequence locals 147/133).
// @retail 0x17ef10
bool function_17ef10(transform4x3f const *transform, long tag_index,
    s_decal_placement const *placement, vector3f const *direction, real radius,
    bool unknown0, long unknown1, long unknown2,
    s_decal_preparation_17ef10 *preparation, s_decal_chain_state_17ee20 *state)
{
    s_decal_definition_17ef10 const *definition =
        (s_decal_definition_17ef10 const *)g_4e3b44[tag_index & 0xffff].bytes;
    bool result = true;
    point3f position = placement->position;
    if (transform)
    {
        vector3f input = {position.x, position.y, position.z};
        vector3f output;
        decal_vector_17ef10(transform, &input, &output);
        position.x = output.i + transform->position.x;
        position.y = output.j + transform->position.y;
        position.z = output.k + transform->position.z;
    }
    if (definition->nearby_limit > 0 && !unknown2)
    {
        real scale = definition->nearby_scale;
        real now = decal_time_17ef10();
        if (scale == 0.0f)
            scale = 1.0f;
        long count = 0;
        for (long i = 0; i < 24; ++i)
        {
            s_decal_recent_17ef10 const *entry = &((s_decal_recent_17ef10 *)((byte *)g_4ea94c + 0x380c))[i];
            if (entry->tag_index && (entry->expires == 0.0f || entry->expires > now)
                && entry->tag_index == tag_index && entry->radius > 0.0f)
            {
                real distance = definition->maximum_radius * scale + entry->radius;
                real dx = entry->position.x - position.x;
                real dz = entry->position.z - position.z;
                real dy = entry->position.y - position.y;
                if (distance * distance >= dx * dx + dz * dz + dy * dy)
                {
                    if (++count >= definition->nearby_limit)
                        return false;
                }
            }
        }
        long chosen = -1;
        dword oldest = 0;
        for (long j = 0; j < 24; ++j)
        {
            s_decal_recent_17ef10 const *entry = &((s_decal_recent_17ef10 *)((byte *)g_4ea94c + 0x380c))[j];
            if (!entry->tag_index || (entry->expires > 0.0f && now > entry->expires))
            {
                chosen = j;
                break;
            }
            if (entry->frame <= oldest || !oldest)
            {
                chosen = j;
                oldest = entry->frame;
            }
        }
        if (chosen != -1)
        {
            s_decal_recent_17ef10 *entry = &((s_decal_recent_17ef10 *)((byte *)g_4ea94c + 0x380c))[chosen];
            entry->tag_index = tag_index;
            entry->position = position;
            entry->radius = definition->maximum_radius * scale;
            entry->unknown14 = g_510c80;
            entry->unknown20 = g_46dd4c;
            entry->expires = 0.0f;
            entry->frame = (dword)g_485aa0;
            if (definition->lifetime != 0.0f)
                entry->expires = definition->lifetime + decal_time_17ef10();
        }
    }

    vector3f normal = placement->plane.n;
    vector3f tangent, perpendicular;
    real cosine, sine;
    if ((definition->flags & 8) &&
        -0.0001f > normal.j * direction->j + normal.k * direction->k + normal.i * direction->i)
    {
        cosine = -1.0f;
        sine = 0.0f;
        if (definition->flags & 0x20)
        {
            transform4x3f basis;
            function_142390(&placement->plane, &basis);
            vector3f local = *direction;
            if (basis.scale != 1.0f)
                vector3f_scale(&local, 1.0f / basis.scale, &local);
            real x = basis.forward.k * local.k + basis.forward.j * local.j + basis.forward.i * local.i;
            real y = basis.left.k * local.k + basis.left.j * local.j + basis.left.i * local.i;
            long selected = 4;
            real minimum = FLT_MAX;
            for (long k = 0; k < 8; ++k)
            {
                real a = (real)g_468cac[k];
                real b = (real)g_468cc0[k];
                real length = (real)sqrt(b * b + a * a);
                if (!(fabs(length) < 0.0001f))
                {
                    real inverse = 1.0f / length;
                    a *= inverse;
                    b *= inverse;
                }
                real dot = y * b + x * a;
                if (minimum > dot)
                {
                    minimum = dot;
                    selected = k;
                }
            }
            if (selected != 8)
            {
                vector3f a = {(real)g_468cac[selected], (real)g_468cc0[selected], 0.0f};
                vector3f b = {(real)g_468cc0[selected], (real)-g_468cac[selected], 0.0f};
                decal_vector_17ef10(&basis, &a, &tangent);
                decal_vector_17ef10(&basis, &b, &perpendicular);
            }
            else
            {
                tangent = basis.left;
                perpendicular = basis.up;
            }
        }
        else
        {
            tangent.i = normal.j * direction->k - normal.k * direction->j;
            tangent.j = direction->i * normal.k - normal.i * direction->k;
            tangent.k = normal.i * direction->j - direction->i * normal.j;
            perpendicular.i = normal.j * tangent.k - normal.k * tangent.j;
            perpendicular.j = normal.k * tangent.i - normal.i * tangent.k;
            perpendicular.k = normal.i * tangent.j - normal.j * tangent.i;
        }
    }
    else
    {
        if (!state->reuse)
            state->angle = function_259d0(&g_4e7408->seed, NULL, 0, 0.0f, 6.2831854820251465f);
        cosine = (real)cos(state->angle);
        sine = (real)sin(state->angle);
        function_11d000(&normal, &tangent);
        perpendicular.i = normal.j * tangent.k - normal.k * tangent.j;
        perpendicular.j = normal.k * tangent.i - normal.i * tangent.k;
        perpendicular.k = normal.i * tangent.j - normal.j * tangent.i;
    }
    normalize3d(&tangent);
    normalize3d(&perpendicular);
    transform4x3f *matrix = &preparation->projection.matrix;
    matrix->position = placement->position;
    matrix->forward.i = perpendicular.i * cosine - tangent.i * sine;
    matrix->forward.j = perpendicular.j * cosine - tangent.j * sine;
    matrix->forward.k = perpendicular.k * cosine - tangent.k * sine;
    matrix->left.i = tangent.i * cosine + perpendicular.i * sine;
    matrix->left.j = tangent.j * cosine + perpendicular.j * sine;
    matrix->left.k = tangent.k * cosine + perpendicular.k * sine;
    matrix->up = normal;

    s_decal_bitmap_view_17ef10 *bitmap =
        (s_decal_bitmap_view_17ef10 *)g_4e3b44[definition->bitmap_index & 0xffff].bytes;
    preparation->field_104_2 = (s_decal_bitmap_group *)bitmap;
    if (bitmap->sequence_count > 0)
    {
        if ((short)unknown1 != -1)
            preparation->sequence_index = (short)unknown1;
        else
        {
            if (!state->reuse)
                state->sequence_choice = random_index(&g_4e7408->seed, (short)((short)bitmap->sequence_count - 1));
            long selected = state->sequence_choice;
            if (selected < 0) selected = 0;
            else if (selected > bitmap->sequence_count - 1) selected = bitmap->sequence_count - 1;
            preparation->sequence_index = (short)selected;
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
    if (bitmap->type == 3 && function_17cb00((s_decal_sprite_definition const *)definition,
        preparation->sequence_index, 0, preparation->projection.radius,
        &preparation->texture_bounds, &preparation->projection.bounds))
    {
        byte *sequence = bitmap->sequences + preparation->sequence_index * 0x3c;
        byte *frame = *(byte **)(sequence + 0x38) + preparation->frame_index * 0x20;
        preparation->sequence = (s_decal_sprite_sequence *)sequence;
        preparation->frame = (s_decal_sprite_frame *)frame;
        preparation->bitmap_index = *(short *)frame;
    }
    else
    {
        real aspect = 1.0f;
        if (definition->flags & 0x100)
        {
            byte *data = bitmap->bitmaps + preparation->bitmap_index * 0x74;
            aspect = (real)*(short *)(data + 6) / (real)*(short *)(data + 4);
        }
        preparation->projection.bounds.x0 = 0.0f - preparation->projection.radius;
        preparation->projection.bounds.x1 = preparation->projection.radius;
        preparation->projection.bounds.y0 = 0.0f - preparation->projection.radius * aspect;
        preparation->projection.bounds.y1 = preparation->projection.radius * aspect;
        preparation->texture_bounds.x0 = preparation->texture_bounds.y0 = 0.0f;
        preparation->texture_bounds.x1 = preparation->texture_bounds.y1 = 1.0f;
    }
    if (!unknown0)
    {
        s_bitmap_predict_view *data = (s_bitmap_predict_view *)(bitmap->bitmaps + preparation->bitmap_index * 0x74);
        if (!(data->last_frame > g_4e6488 && data->texture))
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
        function_17d9a0(matrix, (real const *)&preparation->projection.bounds, &preparation->projection.quad);
        preparation->projection.orientation_bounds[0] = preparation->projection.orientation_bounds[1] = normal.i;
        preparation->projection.orientation_bounds[2] = preparation->projection.orientation_bounds[3] = normal.j;
        preparation->projection.orientation_bounds[4] = preparation->projection.orientation_bounds[5] = normal.k;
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
    start.x = point->x - direction.i * 0.01f;
    start.y = point->y - direction.j * 0.01f;
    start.z = point->z - direction.k * 0.01f;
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
            short mesh_index = *(short *)((byte *)bound + 0x34);
            byte *meshes = *(byte **)((byte *)g_4e0348 + 0x13c);
            s_decal_mesh_view const *mesh = (s_decal_mesh_view const *)(meshes + mesh_index * 0xc8 + 0x70);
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
            short mesh_index = *(short *)((byte *)bound + 0x34);
            byte *meshes = *(byte **)((byte *)g_4e0348 + 0x13c);
            s_decal_mesh_view const *mesh = (s_decal_mesh_view const *)(meshes + mesh_index * 0xc8 + 0x70);
            s_decal_placement adjacent;
            adjacent.unknown24 = -1;
            direction.i = bound->center.x - center.x;
            direction.j = bound->center.y - center.y;
            direction.k = bound->center.z - center.z;
            if (function_30bf0(&direction) >= 0.0001f)
            {
                point3f origin;
                origin.x = direction.i * 0.01f + center.x;
                origin.y = direction.j * 0.01f + center.y;
                origin.z = direction.k * 0.01f + center.z;
                real length = search_radius * 2.0f;
                direction.i *= length;
                direction.j *= length;
                direction.k *= length;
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
