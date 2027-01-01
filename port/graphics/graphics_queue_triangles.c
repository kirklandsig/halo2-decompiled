/* port/graphics/graphics_queue_triangles.c: keeps a queued draw's triangles
   for the threads that draw them.

   The device's thread copies them out of the memory its next draw writes
   over. Written out, a triangle has 348 bytes, and a level's frame can have
   60,000. But its triangles share their corners: such a frame has about one
   vertex for each triangle. For each indexed list, the queue keeps one copy
   of each vertex the remaining triangles use. Culling can discard half the
   vertices. For triangles already written out, the queue keeps a separate
   vertex for each corner. Each vertex occupies two cache lines. Three
   vertex indices identify a triangle in struct port_band_triangles.

   Start at port_queued_triangles_put, which gives a place in the queue a new
   draw's triangles. port_queued_triangles_add appends a small draw's
   triangles to that list ("small draws joined" in graphics_queue.c). Both
   number the vertices first and then copy them.

   A place in the queue keeps its memory from draw to draw, so without a bound
   each would grow to the longest list it ever held: hundreds of megabytes
   together, in a program with 32-bit addresses. The buffer of the draws that
   the device's thread makes itself (port_raster_alone) counts with them.
   While they all together have more than PORT_QUEUED_KEPT, one with over four
   times what its next draw needs takes a smaller buffer, but none below
   PORT_QUEUED_LEAST. Large draws can bring the total to PORT_QUEUED_MOST
   even with small draws between them. A new draw's buffer that would go past that waits
   until the queue is drawn to its end and the memory of every other place in
   the queue is given back. The queue skips the merge if adding a small draw
   would exceed that limit.

   If the queue cannot get memory for a draw, the device draws it at once
   (port_raster_alone in graphics_queue.c). It first tries to fit the whole
   draw in its own buffer. If that fails, it draws the triangles in pieces.
   port_triangles_piece has fixed storage for one piece, so no draw is
   missing from the picture. */

#define _GNU_SOURCE

#include <stdlib.h>
#include <string.h>

#include "graphics_queue.h"

/* the least memory a place gets, in bytes */
#define PORT_QUEUED_LEAST (16u << 10)
/* The bytes that the corners' numbers of COUNT triangles take, rounded up to
   a whole cache line. They lie before the vertices. For a draw that others
   may join, COUNT is the most triangles they can make together. */
#define PORT_QUEUED_CORNERS(count) (((size_t)(count) * sizeof(unsigned[3]) + 63) & ~(size_t)63)

unsigned long port_queued_bytes, port_queued_bytes_most;

/* ---- Number the vertices from 0 for a new draw or from the next free
   vertex number when adding to a draw. ---- */

/* The list at hand, as port_number_vertices leaves it. CORNERS has its
   triangles by the new numbers, and USED is how many vertices they have.
   FROM has, for each of these vertices in turn, its number among the list's
   own vertices. FROM is not filled for triangles written out. Corner I % 3
   of triangle I / 3 gets vertex number FIRST + I. */
static struct
{
	unsigned (*corners)[3];
	unsigned *from;
	unsigned room, used;   /* triangles there is room for; vertices */
} port_numbered;
/* The new number of each of the device's vertices. The numbers go on from
   draw to draw, so nothing has to be cleared between draws: a number below
   the draw's first one (BASE in port_number_vertices) is an earlier draw's,
   and the vertex has none yet in this draw. Before the numbers would run out,
   all are cleared and start at 1 again. */
static unsigned *port_new_number;
static unsigned port_new_number_room, port_new_number_next = 1;

static int port_new_number_grow(unsigned vertex)
{
	unsigned const room = vertex + vertex / 2 + 1024;
	unsigned *more = realloc(port_new_number, (size_t)room * sizeof(*more));
	if (!more)
		return 0;
	memset(more + port_new_number_room, 0, (size_t)(room - port_new_number_room) * sizeof(*more));
	port_new_number = more;
	port_new_number_room = room;
	return 1;
}

/* room for COUNT triangles in port_numbered; 0 without memory */
static int port_numbered_for(unsigned count)
{
	unsigned const room = count + count / 2 + 64;
	void *more;
	if (port_numbered.room >= count)
		return 1;
	more = realloc(port_numbered.corners, (size_t)room * sizeof(*port_numbered.corners));
	if (!more)
		return 0;
	port_numbered.corners = more;
	more = realloc(port_numbered.from, 3 * (size_t)room * sizeof(*port_numbered.from));
	if (!more)
		return 0;
	port_numbered.from = more;
	port_numbered.room = room;
	return 1;
}

/* numbers the vertices of LIST from FIRST on, in the order its triangles name
   them; 0 without memory */
static int port_number_vertices(struct port_triangle_list const *list, unsigned first)
{
	unsigned const count = 3 * list->count;
	unsigned const *named = list->triangles ? NULL : list->corners[0];
	unsigned *corners, *numbers, i, base, next, room;
	if (!port_numbered_for(list->count))
		return 0;
	corners = port_numbered.corners[0];
	if (!named)
	{
		for (i = 0; i < count; i++)
			corners[i] = first + i;
		port_numbered.used = count;
		return 1;
	}
	if (port_new_number_next > ~0u - count)
	{
		memset(port_new_number, 0, (size_t)port_new_number_room * sizeof(*port_new_number));
		port_new_number_next = 1;
	}
	numbers = port_new_number;
	room = port_new_number_room;
	base = next = port_new_number_next;
	for (i = 0; i < count; i++)
	{
		unsigned const vertex = named[i];
		unsigned number;
		if (__builtin_expect(vertex >= room, 0))
		{
			if (!port_new_number_grow(vertex))
			{
				/* (the next draw must not take the numbers given so far for its own) */
				port_new_number_next = next;
				return 0;
			}
			numbers = port_new_number;
			room = port_new_number_room;
		}
		number = numbers[vertex];
		if (number < base)
		{
			port_numbered.from[next - base] = vertex;
			numbers[vertex] = number = next++;
		}
		corners[i] = first + (number - base);
	}
	port_new_number_next = next;
	port_numbered.used = next - base;
	return 1;
}

/* ---- the copies ---- */

/* Copies a vertex. On x86 it uses streaming stores since the thread that reads it next is mostly another one.
   That takes a third less time than the processor's own string move. */
static inline __attribute__((always_inline)) void port_vertex_stream(struct port_band_vertex *to, __m128 place,
	float const *color, float const *specular, float const (*texture)[4], float const *fog)
{
	unsigned stage;
	_mm_stream_ps(&to->x, place);
	_mm_stream_ps(to->color, _mm_loadu_ps(color));
	_mm_stream_ps(to->specular, _mm_loadu_ps(specular));
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		_mm_stream_ps(to->texture[stage], _mm_loadu_ps(texture[stage]));
	_mm_stream_ps(&to->fog, _mm_load_ss(fog));
}

static inline __attribute__((always_inline)) void port_vertex_of_device(struct port_band_vertex *to,
	struct port_vertex_out const *v)
{
	port_vertex_stream(to, _mm_loadu_ps(&v->x), v->color, v->specular, v->texture, &v->fog);
}

/* corner K of a triangle written out */
static inline __attribute__((always_inline)) void port_vertex_of_triangle(struct port_band_vertex *to,
	struct port_triangle const *t, unsigned k)
{
	port_vertex_stream(to, _mm_setr_ps(t->x[k], t->y[k], t->z[k], t->w[k]), t->color[k], t->specular[k], t->texture[k],
		&t->fog[k]);
}

/* Appends the newly numbered vertices and triangles (port_numbered) to Q's arrays and updates both counts.
   The caller has made room for them. Out of line, so that a sampled run shows the copy under this name. */
static __attribute__((noinline)) void port_queued_triangles_copy(struct port_queued_triangles *q,
	struct port_triangle_list const *list)
{
	struct port_band_vertex *to = (struct port_band_vertex *)q->band_list.vertices + q->used;
	unsigned i;
	memcpy((unsigned (*)[3])q->band_list.corners + q->band_list.count, port_numbered.corners,
		(size_t)list->count * sizeof(*port_numbered.corners));
	for (i = 0; i < port_numbered.used; i++)
		if (list->triangles)
			port_vertex_of_triangle(&to[i], &list->triangles[i / 3], i % 3);
		else
			port_vertex_of_device(&to[i], &list->vertices[port_numbered.from[i]]);
	/* (seen before the place is published: port_raster_place_filled) */
	_mm_sfence();
	q->used += port_numbered.used;
	q->band_list.count += list->count;
}

void port_triangles_piece(struct port_band_triangles *piece, struct port_triangle_list const *list, unsigned from)
{
	enum { PORT_PIECE_TRIANGLES = 32 };
	static struct port_band_vertex __attribute__((aligned(64))) vertices[3 * PORT_PIECE_TRIANGLES];
	static unsigned corners[PORT_PIECE_TRIANGLES][3];
	unsigned t, k;
	for (t = 0; t < PORT_PIECE_TRIANGLES && from + t < list->count; t++)
		for (k = 0; k < 3; k++)
		{
			corners[t][k] = 3 * t + k;
			if (list->triangles)
				port_vertex_of_triangle(&vertices[3 * t + k], &list->triangles[from + t], k);
			else
				port_vertex_of_device(&vertices[3 * t + k], &list->vertices[list->corners[from + t][k]]);
		}
	_mm_sfence();
	piece->vertices = vertices;
	piece->corners = (unsigned const (*)[3])corners;
	piece->count = t;
}

/* ---- the memory ---- */

static void port_queued_room_is(struct port_queued_triangles *q, size_t room)
{
	port_queued_bytes += room - q->room;
	q->room = room;
	if (port_queued_bytes_most < port_queued_bytes)
		port_queued_bytes_most = port_queued_bytes;
}

void port_queued_triangles_free(struct port_queued_triangles *q)
{
	free(q->memory);
	q->memory = NULL;
	port_queued_room_is(q, 0);
}

/* Set the vertex pointer just past the CORNERS bytes reserved for corner indices.
   This space includes room for draws that may join and is rounded up to a cache line. */
static void port_queued_set_vertex_start(struct port_queued_triangles *q, size_t corners)
{
	q->band_list.vertices = (struct port_band_vertex const *)(void const *)((BYTE const *)q->band_list.corners + corners);
}

/* Gives the place a buffer of ROOM bytes from a cache line's start, with the first KEEP bytes of its old one. Returns 0 without
   memory for it, and the old one stays. */
static int port_queued_memory(struct port_queued_triangles *q, size_t room, size_t keep)
{
	BYTE *memory = malloc(room + 63), *aligned;
	if (!memory)
		return 0;
	aligned = (BYTE *)(((size_t)memory + 63) & ~(size_t)63);
	if (keep)
		memcpy(aligned, q->band_list.corners, keep);
	free(q->memory);
	q->memory = memory;
	q->band_list.corners = (unsigned const (*)[3])(void const *)aligned;
	port_queued_room_is(q, room);
	return 1;
}

/* Makes sure that the place has room for a draw of BYTES. Returns 0 without memory for it. Nothing of the old draw is
   kept, as its triangles are drawn. Where the buffers together would pass PORT_QUEUED_MOST, it first waits for the whole
   queue and gives back the other places' memory (port_raster_lists_empty). */
static int port_queued_room_for(struct port_queued_triangles *q, size_t bytes)
{
	size_t room = PORT_QUEUED_LEAST;
	if (q->room >= bytes && !(q->room / 4 > bytes && q->room > PORT_QUEUED_LEAST && port_queued_bytes > PORT_QUEUED_KEPT))
		return 1;
	while (room < bytes)
		room *= 2;
	if (room > q->room && port_queued_bytes - q->room + room > PORT_QUEUED_MOST)
		port_raster_lists_empty(q);
	port_queued_triangles_free(q);
	return port_queued_memory(q, room, 0);
}

int port_queued_triangles_put(struct port_queued_triangles *q, struct port_triangle_list const *list, unsigned most)
{
	size_t const corners = PORT_QUEUED_CORNERS(most > list->count ? most : list->count);
	if (!port_number_vertices(list, 0) ||
		!port_queued_room_for(q, corners + (size_t)port_numbered.used * sizeof(*q->band_list.vertices)))
		return 0;
	port_queued_set_vertex_start(q, corners);
	q->band_list.count = q->used = 0;
	port_queued_triangles_copy(q, list);
	return 1;
}

int port_queued_triangles_add(struct port_queued_triangles *q, struct port_triangle_list const *list)
{
	size_t const corners = (size_t)((BYTE const *)q->band_list.vertices - (BYTE const *)q->band_list.corners);
	size_t const has = corners + (size_t)q->used * sizeof(*q->band_list.vertices);
	if (!port_number_vertices(list, q->used))
		return 0;
	if (has + (size_t)port_numbered.used * sizeof(*q->band_list.vertices) > q->room)
	{
		/* Doubling the buffer leaves room for the new vertices. The corner
		   indices already have space. The incoming draw adds at most 32
		   triangles with three vertices each. At 128 bytes per vertex,
		   they fit in the minimum buffer size of 16 KiB. */
		if (port_queued_bytes + q->room > PORT_QUEUED_MOST || !port_queued_memory(q, 2 * q->room, has))
			return 0;
		port_queued_set_vertex_start(q, corners);
	}
	port_queued_triangles_copy(q, list);
	return 1;
}
