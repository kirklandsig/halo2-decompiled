/* port/graphics/graphics_census.c: measure which kinds of queued software
   draws cost the most processor time.

   Start at port_census_draw. It calls port_census_key_of to describe
   the draw and port_census_row_of to find or create the row that holds
   its totals. port_census_write writes the report.

   A shape groups draws by target size, write mask, combiner count,
   texture modes, kinds, filters and layouts, fog, blend and tests.
   Each row totals triangles, pixels and the processor time spent on
   setup and drawing across all threads.

   HALO2_PORT_RASTER_CENSUS names the output file. When a draw retires
   at least two seconds after the last attempt, try to write the
   cumulative totals again, costliest first. A stopped run leaves its latest report. */

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_queue.h"

struct port_census_key
{
	DWORD width, height, mask, modes[PORT_TEXTURE_STAGES];
	int pixel, program, stages, fog, blend, alpha_test, depth, writes_depth, stencil, kill;
	/* For each stage, all 0 without an active sampler:
	   kinds     the sampler's kind plus one
	   filters   the magnifying filter, the minifying one << 4 and the mip
	             filter << 8 (0 where the stage reads level 0 alone)
	   layouts   a sum of 1 swizzled, 2 coordinates in texels, 4 a cube map,
	             8 a volume, 16 more than one level */
	int kinds[PORT_TEXTURE_STAGES], filters[PORT_TEXTURE_STAGES], layouts[PORT_TEXTURE_STAGES];
	DWORD source_factor, destination_factor, operation, alpha_function, depth_function;
};

struct port_census_row
{
	struct port_census_key key;
	int used;
	unsigned long long draws, triangles, rectangle, shaded, written, depth_out, stencil_out, alpha_out, perspective,
		lod_pixel, cpu_ns;
};

#define PORT_CENSUS_ROWS 4096
static struct port_census_row *port_census_rows;
static unsigned long long port_census_written_at;

int port_census_on(void)
{
	/* The game's thread and the drawing thread may both ask first. They
	   find the same answer, so it does not matter which one is kept. */
	static int known = -1;
	int on = __atomic_load_n(&known, __ATOMIC_RELAXED);
	if (on < 0)
	{
		char const *path = getenv("HALO2_PORT_RASTER_CENSUS");
		on = path && *path ? 1 : 0;
		__atomic_store_n(&known, on, __ATOMIC_RELAXED);
	}
	return on;
}

static void port_census_key_of(struct port_census_key *key, struct port_target const *target, DWORD mask,
	struct port_pixel_state const *pixel)
{
	DWORD stage;
	/* The hash and comparison cover every byte, including padding and
	   fields unused by this draw. */
	memset(key, 0, sizeof(*key));
	key->width = target->width;
	key->height = target->height;
	key->mask = mask;
	if (!pixel)
		return;
	key->pixel = 1;
	key->program = pixel->program;
	key->stages = pixel->program ? (int)(pixel->definition.PSCombinerCount & 0xff) : 0;
	key->fog = pixel->fog;
	key->blend = pixel->blend;
	if (pixel->blend)
	{
		key->source_factor = pixel->source_factor;
		key->destination_factor = pixel->destination_factor;
		key->operation = pixel->operation;
	}
	key->alpha_test = pixel->alpha_test;
	if (pixel->alpha_test)
		key->alpha_function = pixel->alpha_function;
	key->depth = pixel->depth;
	if (pixel->depth)
	{
		key->depth_function = pixel->depth_function;
		key->writes_depth = pixel->writes_depth;
	}
	key->stencil = pixel->stencil;
	if (!pixel->program)
		return;
	key->kill = (int)pixel->kill;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel->samplers[stage];
		key->modes[stage] = pixel->texture_modes[stage];
		if (!pixel->texture_modes[stage] || !s->on)
			continue;
		/* Reserve zero for a stage without an active sampler.
		   port_census_write_shape subtracts one when it prints the kind. */
		key->kinds[stage] = s->kind + 1;
		key->filters[stage] = (int)(s->mag_filter | (s->min_filter << 4) | ((s->mip_reads ? s->mip_filter : 0) << 8));
		key->layouts[stage] = (s->swizzled ? 1 : 0) | (s->linear ? 2 : 0) | (s->cube ? 4 : 0) | (s->volume ? 8 : 0) |
			(s->mip_levels > 1 ? 16 : 0);
	}
}

/* Find or create the row for this shape. Return NULL if allocation
   fails or the table has no room for a new shape. */
static struct port_census_row *port_census_row_of(struct port_census_key const *key)
{
	unsigned hash, probe;
	if (!port_census_rows)
	{
		port_census_rows = (struct port_census_row *)calloc(PORT_CENSUS_ROWS, sizeof(*port_census_rows));
		if (!port_census_rows)
			return NULL;
	}
	hash = port_hash32(PORT_HASH32, key, sizeof(*key));
	for (probe = 0; probe < PORT_CENSUS_ROWS; probe++)
	{
		struct port_census_row *row = &port_census_rows[(hash + probe) % PORT_CENSUS_ROWS];
		if (!row->used)
		{
			row->key = *key;
			row->used = 1;
			return row;
		}
		if (memcmp(&row->key, key, sizeof(*key)) == 0)
			return row;
	}
	return NULL;
}

static int port_census_order(void const *a, void const *b)
{
	struct port_census_row const *x = *(struct port_census_row const *const *)a;
	struct port_census_row const *y = *(struct port_census_row const *const *)b;
	return x->cpu_ns < y->cpu_ns ? 1 : x->cpu_ns > y->cpu_ns ? -1 : 0;
}

/* Collect the used rows in descending order of processor time and return their count. */
static unsigned port_census_sort_rows(struct port_census_row const **order, unsigned long long *total)
{
	unsigned n = 0, i;
	*total = 0;
	for (i = 0; i < PORT_CENSUS_ROWS; i++)
		if (port_census_rows[i].used)
		{
			order[n++] = &port_census_rows[i];
			*total += port_census_rows[i].cpu_ns;
		}
	qsort(order, n, sizeof(order[0]), port_census_order);
	return n;
}

/* Finish a row with its shape and return 1 if any write failed. */
static int port_census_write_shape(FILE *file, struct port_census_key const *k)
{
	DWORD stage;
	int wrong = 0;
	wrong |= 0 > fprintf(file, "target %lux%lu mask %08lx", (unsigned long)k->width, (unsigned long)k->height,
		(unsigned long)k->mask);
	if (!k->pixel)
	{
		wrong |= 0 > fprintf(file, " no pixel stage\n");
		return wrong;
	}
	wrong |= 0 > fprintf(file, " program %d stages %d", k->program, k->stages);
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (k->modes[stage])
			wrong |= 0 > fprintf(file, " t%lu mode %lu kind %d filter %03x layout %02x", (unsigned long)stage,
				(unsigned long)k->modes[stage], k->kinds[stage] - 1, k->filters[stage], k->layouts[stage]);
	if (k->fog)
		wrong |= 0 > fprintf(file, " fog");
	if (k->blend)
		wrong |= 0 > fprintf(file, " blend %lx %lx %lx",
			(unsigned long)k->source_factor, (unsigned long)k->destination_factor,
			(unsigned long)k->operation);
	if (k->alpha_test)
		wrong |= 0 > fprintf(file, " alpha test %lu", (unsigned long)k->alpha_function);
	if (k->kill)
		wrong |= 0 > fprintf(file, " alpha kill %x", (unsigned)k->kill);
	if (k->depth)
		wrong |= 0 > fprintf(file, " depth %d function %lu write %d",
			k->depth, (unsigned long)k->depth_function, k->writes_depth);
	if (k->stencil)
		wrong |= 0 > fprintf(file, " stencil");
	wrong |= 0 > fprintf(file, "\n");
	return wrong;
}

/* Write one shape's totals and description and return 1 if any write failed. */
static int port_census_write_row(FILE *file, struct port_census_row const *r, unsigned long long total)
{
	int wrong = 0;
	wrong |= 0 > fprintf(file, "%.1f\t%.2f%%\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%llu\t%.0f\t",
		r->cpu_ns / 1e6, total ? 100.0 * r->cpu_ns / total : 0.0, r->draws, r->triangles, r->rectangle, r->shaded,
		r->written, r->depth_out, r->stencil_out, r->alpha_out, r->perspective, r->lod_pixel,
		r->shaded ? (double)r->cpu_ns / r->shaded : 0.0);
	wrong |= port_census_write_shape(file, &r->key);
	return wrong;
}

/* Writes the report: one line a shape, tab-separated, the costliest first.
   The lines go to a .part file beside it, which replaces the last report
   only when every write went through. */
static void port_census_write(void)
{
	int wrong = 0;   /* a write that did not go through */
	char const *path = getenv("HALO2_PORT_RASTER_CENSUS");
	static struct port_census_row const *order[PORT_CENSUS_ROWS];
	unsigned long long total;
	static char const suffix[] = ".part";
	char temporary[4096];
	size_t length;
	unsigned n, i;
	FILE *file;
	if (!path || !port_census_rows)
		return;
	length = strlen(path);
	/* Skip the report unless TEMPORARY can hold the path, the suffix
	   and its terminating zero with two bytes to spare. */
	if (length > sizeof(temporary) - sizeof(suffix) - 2)
		return;
	n = port_census_sort_rows(order, &total);
	/* the path, then ".part" with its ending zero (the Windows build's
	   headers have no strcat) */
	memcpy(temporary, path, length);
	memcpy(temporary + length, suffix, sizeof(suffix));
	file = fopen(temporary, "w");
	if (!file)
		return;
	wrong |= 0 > fprintf(file,
		"# draws' census: processor ms, share, draws, triangles, rectangle pixels, shaded, written, "
		"depth out, stencil out, alpha out, triangles through 1/w, triangles with a level of detail a pixel, "
		"processor ns a shaded pixel, shape\n");
	for (i = 0; i < n; i++)
		wrong |= port_census_write_row(file, order[i], total);
	/* Keep the previous report if a write fails. A full disk may show
	   up only at close. */
	if (fclose(file) != 0 || wrong)
	{
		remove(temporary);
		return;
	}
	/* A failed rename leaves the complete .part report available. */
	rename(temporary, path);
}

/* Adds this draw to its shape's totals and writes the report when due.
   The caller holds the queue lock and has summed WRITTEN and COUNTS
   across all bands. */
void port_census_draw(struct port_pipe_draw const *d, unsigned long written, struct port_pixel_counts const *counts)
{
	struct port_raster_queued const *q = d->q;
	struct port_census_key key;
	struct port_census_row *row;
	unsigned long long now = port_steady_ns();
	port_census_key_of(&key, &q->target, q->mask, q->pixel_on ? &q->pixel : NULL);
	row = port_census_row_of(&key);
	if (row)
	{
		row->draws++;
		row->triangles += q->triangles.band_list.count;
		if (d->x1 > q->x0 && d->y1 > q->y0)
			row->rectangle += (unsigned long long)(d->x1 - q->x0) * (d->y1 - q->y0);
		row->written += written;
		row->shaded += counts->shaded;
		row->depth_out += counts->depth_tested_out;
		row->stencil_out += counts->stencil_tested_out;
		row->alpha_out += counts->alpha_tested_out;
		row->perspective += d->weighed;
		row->lod_pixel += counts->lod_per_pixel;
		row->cpu_ns += d->spent;
	}
	if (now - port_census_written_at >= 2000000000ull)
	{
		port_census_written_at = now;
		port_census_write();
	}
}
