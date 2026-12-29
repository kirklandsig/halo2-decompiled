/* port/speed/host/queued_corners_test.c: checks that the queue of draws keeps
   every triangle, and their order. A host C test of port/speed/test.py's.

   A draw gives its triangles in one of two ways: written out, each with its
   three corners in full, or by numbers, three for each triangle, in an array of
   vertices. The queue has places for draws. A place keeps vertices, and for each
   triangle the numbers of its three (graphics_queue_triangles.c).

   Start at test_place. Five places take one draw after another, as the queue's
   do. A draw has 1 to 2,000 triangles, by numbers among up to 1,500 vertices or
   written out. Most of a small one's successors join it in its place. After each
   draw every triangle of the place, written out again, must be the same bytes as
   the one given, in the same order. Besides:

   - a draw given by numbers keeps each vertex that a triangle names once, and no
     other. One given written out keeps a vertex for every corner;
   - each vertex begins at a multiple of 64 bytes;
   - the bytes that are counted are those the places have, also after one gives
     its own back;
   - the vertices of the draws given by numbers are numbered on from draw to draw.
     Now and then the next number is put just before the last there is, so that
     the numbering begins again;
   - now and then the counted bytes are put near the bound. A draw whose place
     would grow past the bound must have the other places' memory given back
     first, which this file does in the queue's stead. A small draw that would
     have its place grow past it cannot join;
   - now and then the table of the vertices' numbers is gone and has memory for its
     first vertices only. A draw that needs more is refused, and the next must not
     take the numbers it gave for its own.

   Argument 1 gives the number of attempts to start a place with a draw.
   The printed draw count includes refused attempts. It excludes the extra
   draws that try to join a place. Argument 2 selects the random sequence
   (0, 1, ...). Prints "queued_corners: <draws> draws, <joined>
   joined, <triangles> triangles, <corners> corners by <vertices> vertices, <restarts>
   times counted from the start, <emptied> times given back, <refused> without
   memory, <wrong> wrong". The corners and the vertices are those of the draws
   that a place took. Refused are the draws that found no memory to begin a
   place with, not the small ones that could not join one. */

#include <stdio.h>
#include <stdlib.h>

#include "test_random.h"
static void *test_realloc(void *old, size_t bytes);
#define realloc test_realloc
#include "../../graphics/graphics_queue_triangles.c"
#undef realloc

#define TEST_PLACES 5
#define TEST_VERTICES 1500
#define TEST_TRIANGLES 2000
#define TEST_JOIN_COUNT 32    /* the most triangles of a draw that joins a place, */
#define TEST_JOINED 512       /* and of the place that it joins */

/* A place of the queue, and what it has to hold by the draws that it took: the triangles given written out, their
   number, and the number of vertices that are kept for them. */
static struct test_place
{
	struct port_queued_triangles queued;
	struct port_triangle given[TEST_TRIANGLES];
	unsigned count, used;
} test_places[TEST_PLACES];
static struct port_vertex_out test_vertices[TEST_VERTICES];
static unsigned test_corners[TEST_TRIANGLES][3];
static struct port_triangle test_written[TEST_TRIANGLES];
static unsigned long test_raised;     /* bytes counted that no place has */
static int test_refuses;              /* the table of the numbers may not grow again */
static unsigned long test_emptied, test_refused, test_wrong;
static unsigned long test_vertices_kept; /* of the draws that places took */

static void *test_realloc(void *old, size_t bytes)
{
	return test_refuses && old && old == port_new_number ? NULL : realloc(old, bytes);
}

/* Gives back the memory of every place but BUT, as graphics_queue.c does when the queue's bytes come to their bound. The
   bytes that main counted on top to bring them there go too. */
void port_raster_lists_empty(struct port_queued_triangles const *but)
{
	unsigned i;
	test_emptied++;
	for (i = 0; i < TEST_PLACES; i++)
		if (&test_places[i].queued != but)
		{
			port_queued_triangles_free(&test_places[i].queued);
			test_places[i].count = 0;
		}
	port_queued_bytes -= test_raised;
	test_raised = 0;
}

/* Returns a draw of COUNT random triangles, by numbers or written out. It lies in arrays that the next call uses again. Adds
   the draw to what the place P has to hold: its triangles to P->given and P->count, and to P->used one vertex for each that
   a triangle names, or for each corner of a draw written out. */
static struct port_triangle_list test_list(struct test_place *p, unsigned count)
{
	static unsigned char named[TEST_VERTICES];
	unsigned const vertices = 3 + test_next(test_next(3) ? 40 : TEST_VERTICES - 3);
	struct port_triangle_list list = { NULL, test_vertices, (unsigned const (*)[3])test_corners, count, vertices };
	int const written = test_next(4) == 0;
	unsigned t, k, i;
	for (i = 0; i < vertices; i++)
		for (k = 0; k < sizeof(test_vertices[i]) / 4; k++)
			((unsigned *)&test_vertices[i])[k] = test_word();
	memset(named, 0, sizeof(named));
	for (t = 0; t < count; t++)
	{
		for (k = 0; k < 3; k++)
		{
			test_corners[t][k] = test_next(vertices);
			p->used += written || !named[test_corners[t][k]];
			named[test_corners[t][k]] = 1;
		}
		port_triangle_of_places(&p->given[p->count + t], test_vertices, test_corners[t]);
		test_written[t] = p->given[p->count + t];
	}
	p->count += count;
	if (written)
	{
		list.triangles = test_written;
		list.vertices = NULL;
		list.used = 0;
		list.corners = NULL;
	}
	return list;
}

/* whether the place holds what it was given */
static int test_right(struct test_place const *p)
{
	struct port_band_triangles const *band_list = &p->queued.band_list;
	unsigned t;
	if (band_list->count != p->count || p->queued.used != p->used || ((size_t)band_list->vertices & 63))
		return 0;
	for (t = 0; t < p->count; t++)
	{
		struct port_triangle got;
		port_band_triangle(&got, band_list, t);
		if (memcmp(&got, &p->given[t], sizeof(got)) != 0)
			return 0;
	}
	return 1;
}

/* Puts a draw into the place P and lets small ones join it, with a check of P after each. Returns how many joined. Where
   the first finds no memory, that is counted in test_refused and nothing joins. Where a small one cannot join, the place
   must be as it was before. */
static unsigned test_place(struct test_place *p)
{
	int const joins = test_next(2);
	unsigned const count = 1 + test_next(joins ? TEST_JOIN_COUNT : test_next(4) ? 100 : TEST_TRIANGLES);
	struct port_triangle_list list;
	unsigned joined = 0;
	p->count = p->used = 0;
	list = test_list(p, count);
	if (!port_queued_triangles_put(&p->queued, &list, joins ? TEST_JOINED : 0))
	{
		test_wrong += !test_refuses;
		test_refused++;
		p->count = 0;
		return 0;
	}
	test_wrong += !test_right(p);
	while (joins && p->count + TEST_JOIN_COUNT <= TEST_JOINED && test_next(12))
	{
		unsigned const had = p->count, used = p->used;
		list = test_list(p, 1 + test_next(TEST_JOIN_COUNT));
		if (!port_queued_triangles_add(&p->queued, &list))
		{
			/* only near the bound or without memory, and then the place is as it was */
			test_wrong += !test_refuses && port_queued_bytes + p->queued.room <= PORT_QUEUED_MOST;
			p->count = had;
			p->used = used;
			test_wrong += !test_right(p);
			break;
		}
		test_wrong += !test_right(p);
		joined++;
	}
	test_vertices_kept += p->used;
	return joined;
}

int main(int argc, char **argv)
{
	unsigned const draws = test_count_of(argc, argv, 5000);
	unsigned long triangles = 0, numbering_restarts = 0, joined = 0;
	unsigned i, k;
	test_other_row(argc, argv);
	for (i = 0; i < draws; i++)
	{
		struct test_place *p = &test_places[test_next(TEST_PLACES)];
		unsigned long bytes = 0;
		unsigned before;
		/* the next number for a vertex goes to just before the last there is, so that the numbers begin again. It is only
		   ever moved forward: those given before stay with earlier draws. Only draws with numbered corners take any */
		if (test_next(50) == 0 && port_new_number && port_new_number_next < ~0u - 200)
			port_new_number_next = ~0u - test_next(200);
		if (test_next(20) == 0 && !test_raised)
		{
			test_raised = PORT_QUEUED_MOST - test_next(1u << 16) - port_queued_bytes;
			port_queued_bytes += test_raised;
			if (port_queued_bytes_most < port_queued_bytes)
				port_queued_bytes_most = port_queued_bytes;
		}
		if (test_next(100) == 0)
		{
			port_queued_triangles_free(&p->queued);
			p->count = 0;
		}
		test_refuses = test_next(8) == 0;
		if (test_refuses)
		{
			free(port_new_number);
			port_new_number = NULL;
			port_new_number_room = 0;
		}
		before = port_new_number_next;
		joined += test_place(p);
		numbering_restarts += port_new_number_next < before;
		triangles += p->count;
		for (k = 0; k < TEST_PLACES; k++)
		{
			bytes += test_places[k].queued.room;
			test_wrong += test_places[k].count && !test_right(&test_places[k]);
		}
		test_wrong += bytes + test_raised != port_queued_bytes || port_queued_bytes_most < port_queued_bytes;
	}
	printf("queued_corners: %u draws, %lu joined, %lu triangles, %lu corners by %lu vertices, %lu times counted from the start, "
		"%lu times given back, %lu without memory, %lu wrong\n", draws, joined, triangles, 3 * triangles, test_vertices_kept,
		numbering_restarts, test_emptied, test_refused, test_wrong);
	return test_wrong != 0;
}
