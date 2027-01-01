/* After a key press, log up to LOOK_DRAWS hits for one frame's
   center pixel to stderr. port_look_draw checks the clipped triangles
   before either rasterizer tests depth, alpha or stencil. port_look_present
   prints the report and arms the next capture.

   Save offscreen draws until we know which texels a screen draw reads.
   Follow flat and bump reads one level without reading back the picture. */

#include "graphics_look.h"
#include "graphics_frames.h"
#include "graphics_plan.h"
#include "graphics_program_internal.h"
#include "graphics_second.h"

enum { LOOK_PRESSES = 10, LOOK_DRAWS = 24, LOOK_BYTES = 16 * 1024 * 1024 };

struct look_stage
{
	char const *source;
	unsigned target, mode, format, width, height, depth, levels;
	unsigned address[3], mag, min, mip, sign;
	float bump[4];
};

struct look_draw
{
	unsigned number, target, width, height;
	unsigned depth, compare, writes_depth, mask;
	unsigned blend, operation, source, destination, blend_color;
	unsigned alpha, function, reference, kill;
	unsigned vertex_hash, instructions;
	int program;
	D3DPIXELSHADERDEF shader;
	unsigned final[2];
	struct look_stage stages[PORT_TEXTURE_STAGES];
};

struct look_hit
{
	struct look_draw draw;
	struct port_triangle triangle;
	unsigned x, y, reader, stage;
};

struct look_target_draw
{
	struct look_target_draw *next;
	struct look_draw draw;
	DWORD physical, pitch, rectangle[4];
	int swizzled, reported;
	unsigned count;
	struct port_triangle triangles[];
};

int port_look_active;
static struct
{
	unsigned draws, hits, kept, width, height, dropped;
	struct look_hit last[LOOK_DRAWS];
	struct look_target_draw *first, *end;
	size_t bytes;
} frame;

/* The game supplies the table. Without the game no texture points into
   this empty one. Define it here because GNU ld reads @@ in an undefined
   name as a symbol version. */
unsigned char port_look_targets[LOOK_TARGET_COUNT][LOOK_TARGET_SIZE]
	__asm__("?g_render_targets@@3PAUs_render_target@@A") __attribute__((weak)) = {0};

static char const *texture_source(unsigned stage, struct port_sampler const *s)
{
	void const *header;
	if (!s->on)
		return "none";
	if (port_graphics.back_buffer && s->physical == port_graphics.back_buffer->header.surface.Data)
		return "screen";
	if (port_graphics.front_buffer && s->physical == port_graphics.front_buffer->header.surface.Data)
		return "previous-screen";
	/* Targets can share storage. Recover the original header from a queued
	   draw, then put its game address in the host's form for comparison. */
	header = PORT_LOAD(void const *, port_calls_header_of(port_graphics.textures[stage]));
	if (header == &port_look_targets[LOOK_SCREEN_COPY][LOOK_TEXTURE_HEADER] ||
		header == &port_look_targets[LOOK_SECOND_SCREEN_COPY][LOOK_TEXTURE_HEADER])
		return "screen-copy";
	if (header == &port_look_targets[LOOK_SKY_REFLECTION][LOOK_TEXTURE_HEADER])
		return "sky-mirror";
	if (header == &port_look_targets[LOOK_WATER_REFRACTION][LOOK_TEXTURE_HEADER])
		return "screen-refraction";
	return "texture";
}

/* Read the game's tests and combiners while the device still has this draw's
   values. port_pixel_begin can relax an equal depth test or replace alpha
   kill with an alpha test and a different combiner. */
static void describe(struct look_draw *d, struct port_target const *target, DWORD mask,
	struct port_pixel_state const *p)
{
	unsigned i;
	*d = (struct look_draw){
		.number = frame.draws, .width = target->width, .height = target->height,
		.depth = p->depth, .compare = p->depth ? D3D__RenderState[D3DRS_ZFUNC] : 0,
		.writes_depth = p->writes_depth, .mask = mask,
		.blend = p->blend, .operation = p->operation, .blend_color = p->blend_color,
		.source = p->source_factor, .destination = p->destination_factor,
		.alpha = D3D__RenderState[D3DRS_ALPHATESTENABLE] != 0, .function = D3D__RenderState[D3DRS_ALPHAFUNC],
		.reference = D3D__RenderState[D3DRS_ALPHAREF] & 0xff,
		.vertex_hash = PORT_HASH32, .program = p->program,
		.final = {p->final_constants[0], p->final_constants[1]}
	};
	/* The program memory may still hold the tail of a longer program. */
	for (i = port_program_start; i < port_program_loaded; i++)
	{
		d->vertex_hash = port_hash32(d->vertex_hash, port_program_memory[i], sizeof(port_program_memory[i]));
		d->instructions++;
		if (port_program_memory[i][LOOK_VERTEX_CONTROL_WORD] & LOOK_LAST_INSTRUCTION)
			break;
	}
	if (p->program)
		d->shader = port_graphics.pixel_shader_program;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		struct look_stage *a = &d->stages[i];
		struct port_sampler const *s = &p->samplers[i];
		DWORD const *row = D3D__TextureState[i];
		if (port_pixel_stage_kills(p, i))
			d->kill |= 1u << i;
		*a = (struct look_stage){
			.source = texture_source(i, s), .mode = (d->shader.PSTextureModes >> (5 * i)) & 31,
			.format = s->format, .width = s->width, .height = s->height, .depth = s->depth, .levels = s->levels,
			.address = {row[D3DTSS_ADDRESSU], row[D3DTSS_ADDRESSV], row[D3DTSS_ADDRESSW]},
			.mag = row[D3DTSS_MAGFILTER], .min = row[D3DTSS_MINFILTER], .mip = row[D3DTSS_MIPFILTER],
			.sign = row[D3DTSS_COLORSIGN]
		};
		memcpy(&a->bump[0], &row[D3DTSS_BUMPENVMAT00], sizeof(float));
		memcpy(&a->bump[1], &row[D3DTSS_BUMPENVMAT01], sizeof(float));
		memcpy(&a->bump[2], &row[D3DTSS_BUMPENVMAT10], sizeof(float));
		memcpy(&a->bump[3], &row[D3DTSS_BUMPENVMAT11], sizeof(float));
	}
}

/* Return 1 if the triangle covers (column, row) by the rasterizer's
   half-pixel origin and top-left rule. On success, share (if supplied)
   holds the three barycentric weights. Each comes from the opposite edge. */
static int covers(struct port_triangle const *t, unsigned column, unsigned row, float share[3])
{
	enum { ALL_SIX_COORDINATES = 0x3f };
	long x[3], y[3];
	long long area;
	unsigned i;
	if (port_raster_snap_corners(t->x, t->y, x, y) != ALL_SIX_COORDINATES)
		return 0;
	area = port_edge(x[0], y[0], x[1], y[1], x[2], y[2]);
	if (!area)
		return 0;
	for (i = 0; i < 3; i++)
	{
		unsigned a = (i + (area > 0 ? 1 : 2)) % 3, b = 3 - i - a;
		long long edge = port_edge(x[a], y[a], x[b], y[b], column * PORT_RASTER_STEP, row * PORT_RASTER_STEP);
		if (edge < 0 || (!edge && !port_top_left(x[a], y[a], x[b], y[b])))
			return 0;
		if (share)
			share[i] = (float)edge * (1.0f / (float)(area < 0 ? -area : area));
	}
	return 1;
}

static int inside(DWORD const rectangle[4], unsigned x, unsigned y)
{
	return rectangle[0] <= x && x < rectangle[2] && rectangle[1] <= y && y < rectangle[3];
}

static void triangle_at(struct port_triangle *out, struct port_triangle_list const *list, unsigned i)
{
	if (list->triangles)
		*out = list->triangles[i];
	else
		port_triangle_of_places(out, list->vertices, list->corners[i]);
}

/* Keep the latest LOOK_DRAWS hits in draw order. A screen draw may
   reveal a target draw that came before hits already in the list. */
static void remember(struct look_draw const *draw, struct port_triangle const *triangle,
	unsigned x, unsigned y, unsigned reader, unsigned stage)
{
	unsigned i = frame.kept;
	frame.hits++;
	if (i == LOOK_DRAWS)
	{
		if (draw->number < frame.last[0].draw.number)
			return;
		memmove(frame.last, frame.last + 1, (--i) * sizeof(frame.last[0]));
	}
	else
		frame.kept++;
	while (i && frame.last[i - 1].draw.number > draw->number)
	{
		frame.last[i] = frame.last[i - 1];
		i--;
	}
	frame.last[i] = (struct look_hit){*draw, *triangle, x, y, reader, stage};
}

static size_t target_bytes(unsigned count)
{
	return sizeof(struct look_target_draw) + count * sizeof(struct port_triangle);
}

static void forget_first(void)
{
	struct look_target_draw *first = frame.first;
	frame.first = first->next;
	if (!frame.first)
		frame.end = NULL;
	frame.bytes -= target_bytes(first->count);
	free(first);
}

/* Save an offscreen draw until present. Discard the oldest draws first
   to stay within LOOK_BYTES. Reuse the target number while any matching
   draw remains saved. Otherwise use this draw's number. */
static void save_target(struct port_target const *target, struct port_triangle_list const *list,
	DWORD const rectangle[4], DWORD mask, struct port_pixel_state const *p)
{
	struct look_target_draw *d, *earlier;
	size_t bytes;
	unsigned i;
	if (list->count > (LOOK_BYTES - sizeof(*d)) / sizeof(d->triangles[0]))
	{
		frame.dropped++;
		return;
	}
	bytes = target_bytes(list->count);
	while (frame.bytes + bytes > LOOK_BYTES)
	{
		forget_first();
		frame.dropped++;
	}
	d = calloc(1, bytes);
	if (!d)
	{
		frame.dropped++;
		return;
	}
	describe(&d->draw, target, mask, p);
	d->draw.target = frame.draws;
	d->physical = target->physical;
	d->pitch = target->pitch;
	d->swizzled = target->swizzled;
	for (earlier = frame.first; earlier; earlier = earlier->next)
		if (earlier->physical == d->physical && earlier->pitch == d->pitch && earlier->swizzled == d->swizzled &&
			earlier->draw.width == d->draw.width && earlier->draw.height == d->draw.height)
		{
			d->draw.target = earlier->draw.target;
			break;
		}
	memcpy(d->rectangle, rectangle, sizeof(d->rectangle));
	d->count = list->count;
	for (i = 0; i < d->count; i++)
		triangle_at(&d->triangles[i], list, i);
	if (frame.end)
		frame.end->next = d;
	else
		frame.first = d;
	frame.end = d;
	frame.bytes += bytes;
}

static void check_writer(struct look_target_draw *d, unsigned x, unsigned y, unsigned reader, unsigned stage)
{
	unsigned i;
	if (!inside(d->rectangle, x, y))
		return;
	for (i = d->count; i; i--)
		if (covers(&d->triangles[i - 1], x, y, NULL))
		{
			remember(&d->draw, &d->triangles[i - 1], x, y, reader, stage);
			d->reported = 1;
			return;
		}
}

/* Match this mip level to saved targets and record the target number on
   the reader's stage. Check texels with nonzero weight, even across a wrap
   or triangle edge, until the first hit for each saved draw. */
static void follow_level(struct look_draw *reader, unsigned stage, struct port_sampler const *s,
	unsigned level, int linear_filter, float u, float v)
{
	struct look_target_draw *d;
	DWORD width = level ? s->mips[level].width : s->width;
	DWORD height = level ? s->mips[level].height : s->height;
	DWORD physical = s->physical + s->mips[level].offset;
	float left = (s->linear ? u : u * width) - (linear_filter ? 0.5f : 0.0f);
	float top = (s->linear ? v : v * height) - (linear_filter ? 0.5f : 0.0f);
	long ix = port_texel_whole(port_floorf(left)), iy = port_texel_whole(port_floorf(top));
	int columns = linear_filter && left != ix ? 2 : 1;
	int rows = linear_filter && top != iy ? 2 : 1;
	int i, j;
	for (d = frame.first; d; d = d->next)
	{
		if (d->physical != physical || d->swizzled != s->swizzled || d->draw.width != width ||
			d->draw.height != height || (s->linear && d->pitch != s->pitch))
			continue;
		reader->stages[stage].target = d->draw.target;
		for (j = 0; !d->reported && j < rows; j++)
			for (i = 0; !d->reported && i < columns; i++)
			{
				DWORD x, y;
				if (port_address(s->address_u, ix + i, width, &x) && port_address(s->address_v, iy + j, height, &y))
					check_writer(d, x, y, reader->number, stage);
			}
	}
}

/* Follow this stage's mip levels and anisotropic samples into saved draws.
   Match the spacing and filters in port_sample_flat and port_sample_lod. */
static void follow_samples(struct look_draw *reader, struct port_pixel_state const *p, unsigned stage, float u, float v)
{
	struct port_sampler const *s = &p->samplers[stage];
	unsigned i, level, count = 1;
	float lod = p->lods[stage], step[2] = {0};
	int linear_filter;
	if (p->texture_modes[stage] == PORT_MODE_FLAT && port_sampler_spread(s) > 1)
	{
		float numbers[8];
		port_stage_lod_numbers(s, numbers);
		count = port_spread_of(p, stage, numbers, port_sampler_spread(s), &lod, step);
	}
	linear_filter = (lod > 0 ? s->min_filter : s->mag_filter) == D3DTEXF_LINEAR;
	level = lod >= 1 && lod < s->mip_levels ? (unsigned)lod : 0;
	for (i = 0; i < count; i++)
	{
		float x = u + step[0] * port_spread_at[i][count];
		float y = v + step[1] * port_spread_at[i][count];
		follow_level(reader, stage, s, level, linear_filter, x, y);
		if (s->mip_filter == D3DTEXF_LINEAR && level + 1 < s->mip_levels && lod > level)
			follow_level(reader, stage, s, level + 1, linear_filter, x, y);
	}
}

/* Find earlier draws covering the texels that flat and bump stages read
   at the screen center. For perspective, weight each corner by 1/w.
   Divide by q when nonzero. Sample water's ripple offsets with the usual
   filter and private counters. An active ripple stage needs coordinates
   and readable pairs. Target pixels need no readback. */
static void follow_reads(struct look_draw *reader, struct port_triangle const *t, float share[3],
	struct port_pixel_state const *pixel)
{
	struct port_pixel_state p = *pixel;
	struct port_pixel_counts counts = {0};
	struct port_lod_planes planes;
	float dx[PORT_TEXTURE_STAGES][4], dy[PORT_TEXTURE_STAGES][4];
	float u[PORT_TEXTURE_STAGES], v[PORT_TEXTURE_STAGES];
	int located[PORT_TEXTURE_STAGES] = {0};
	unsigned i, stage;
	int perspective = port_triangle_perspective(t);
	float across = frame.width / 2 - (t->x[0] - 0.5f);
	float down = frame.height / 2 - (t->y[0] - 0.5f);
	p.counts = &counts;
	port_triangle_texture_planes(t, dx, dy);
	port_pixel_triangle(&p, dx, dy);
	if (port_triangle_planes(t, &p, &planes, port_pixel_spreads(&p)))
		port_pixel_lods_at(&p, &planes, frame.width / 2, frame.height / 2, p.lods);
	if (perspective)
	{
		float sum;
		for (i = 0; i < 3; i++)
			share[i] *= 1.0f / t->w[i];
		sum = share[0] + share[1] + share[2];
		for (i = 0; i < 3; i++)
			share[i] *= sum > 0.0f ? 1.0f / sum : 0.0f;
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &p.samplers[stage];
		unsigned mode = p.texture_modes[stage];
		float coord[4], over;
		for (i = 0; i < 4; i++)
			coord[i] = perspective ?
				t->texture[0][stage][i] * share[0] + t->texture[1][stage][i] * share[1] + t->texture[2][stage][i] * share[2] :
				t->texture[0][stage][i] + dx[stage][i] * across + dy[stage][i] * down;
		over = coord[3] != 0.0f ? 1.0f / coord[3] : 1.0f;
		u[stage] = coord[0] * over;
		v[stage] = coord[1] * over;
		if (!s->on || (mode != PORT_MODE_FLAT && mode != PORT_MODE_BUMP))
			continue;
		if (mode == PORT_MODE_BUMP)
		{
			unsigned from = p.input_textures[stage];
			struct port_sampler const *ripple = &p.samplers[from];
			if (ripple->on)
			{
				float pair[4], matrix[4];
				if (!located[from] || !ripple->bits || ripple->kind < PORT_TEXEL_PAIR || ripple->kind >= PORT_TEXEL_DXT1)
					continue;
				if (p.texture_modes[from] == PORT_MODE_FLAT)
					port_sample_flat(&p, ripple, from, u[from], v[from], pair);
				else
					port_sample_lod(&p, ripple, 0, u[from], v[from], p.lods[from], pair);
				port_pixel_push_numbers(stage, matrix);
				u[stage] += matrix[0] * pair[2] + matrix[2] * pair[1];
				v[stage] += matrix[1] * pair[2] + matrix[3] * pair[1];
			}
		}
		located[stage] = 1;
		follow_samples(reader, &p, stage, u[stage], v[stage]);
	}
}

void port_look_draw(struct port_target const *target, struct port_triangle_list const *list,
	DWORD const rectangle[4], DWORD mask, struct port_pixel_state const *pixel)
{
	unsigned x, y, i;
	struct look_draw draw = {0};
	struct port_triangle triangle, last;
	float share[3];
	if (port_frame_left_out || !port_graphics.back_buffer)
		return;
	frame.draws++;
	if (target->physical != port_graphics.back_buffer->header.surface.Data)
	{
		save_target(target, list, rectangle, mask, pixel);
		return;
	}
	frame.width = target->width;
	frame.height = target->height;
	x = frame.width / 2;
	y = frame.height / 2;
	if (!inside(rectangle, x, y))
		return;
	/* Keep the last hit. Trace all hits with a program and saved draws. */
	for (i = list->count; i; i--)
	{
		triangle_at(&triangle, list, i - 1);
		if (!covers(&triangle, x, y, share))
			continue;
		if (!draw.number)
		{
			describe(&draw, target, mask, pixel);
			last = triangle;
		}
		if (!frame.first || !pixel->program)
			break;
		follow_reads(&draw, &triangle, share, pixel);
	}
	if (draw.number)
		remember(&draw, &last, x, y, 0, 0);
}

/* The texture address mode as it appears in the report. */
static char const *address_name(unsigned mode)
{
	enum { ADDRESS_MIRROR = 2 };
	switch (mode)
	{
	case D3DTADDRESS_WRAP: return "wrap";
	case ADDRESS_MIRROR: return "mirror";
	case D3DTADDRESS_BORDER: return "border";
	default: return "clamp";
	}
}

/* Write one stage line with a single fprintf so another thread cannot split it. */
static void write_stage(unsigned i, struct look_stage const *a, struct port_triangle const *t)
{
	float const *v0 = t->texture[0][i], *v1 = t->texture[1][i], *v2 = t->texture[2][i];
	fprintf(stderr, "look: stage %u mode=%u %s target=%u format=0x%02x %ux%ux%u levels=%u "
		"uvw=%s,%s,%s filter(mag,min,mip)=%u,%u,%u sign=%08x bump=%.9g,%.9g,%.9g,%.9g "
		"coords=(%.9g,%.9g,%.9g,%.9g) (%.9g,%.9g,%.9g,%.9g) (%.9g,%.9g,%.9g,%.9g)\n",
		i, a->mode, a->source, a->target, a->format, a->width, a->height, a->depth, a->levels,
		address_name(a->address[0]), address_name(a->address[1]), address_name(a->address[2]),
		a->mag, a->min, a->mip, a->sign, a->bump[0], a->bump[1], a->bump[2], a->bump[3],
		v0[0], v0[1], v0[2], v0[3], v1[0], v1[1], v1[2], v1[3], v2[0], v2[1], v2[2], v2[3]);
}

/* Return 1 if any of the four input bytes names reg in its low four bits. */
static int names_register(unsigned inputs, unsigned reg)
{
	unsigned i;
	for (i = 0; i < 4; i++, inputs >>= 8)
		if ((inputs & PORT_INPUT_REGISTER) == reg)
			return 1;
	return 0;
}

/* Print the combiner words and only the constants their inputs name. */
static void write_combiners(struct look_draw const *draw)
{
	unsigned const final_flags = 0xffu;  /* low byte of PSFinalCombinerInputsEFG */
	D3DPIXELSHADERDEF const *p = &draw->shader;
	char words[8 * 40 + 1] = "", constants[18 * 18 + 1] = "";
	unsigned i, k, count = p->PSCombinerCount & 255;
	if (count > 8)
		count = 8;
	for (i = 0; i <= count; i++)
	{
		int final = i == count;
		unsigned rgb = final ? p->PSFinalCombinerInputsABCD : p->PSRGBInputs[i];
		unsigned alpha = final ? p->PSFinalCombinerInputsEFG & ~final_flags : p->PSAlphaInputs[i];
		if (!final)
			snprintf(words + strlen(words), sizeof(words) - strlen(words), " %u=%08x,%08x,%08x,%08x",
				i, rgb, (unsigned)p->PSRGBOutputs[i], alpha, (unsigned)p->PSAlphaOutputs[i]);
		for (k = 0; k < 2; k++)
		{
			unsigned reg = k ? PORT_REG_C1 : PORT_REG_C0;
			unsigned flag = k ? LOOK_UNIQUE_C1 : LOOK_UNIQUE_C0;
			unsigned slot = (p->PSCombinerCount & flag) ? i : 0;
			if (names_register(rgb, reg) || names_register(alpha, reg))
			{
				unsigned value = final ? draw->final[k] : k ? p->PSConstant1[slot] : p->PSConstant0[slot];
				snprintf(constants + strlen(constants), sizeof(constants) - strlen(constants), " %c.c%u=%08x",
					final ? 'F' : '0' + i, k, value);
			}
		}
	}
	fprintf(stderr, "look: combiners count=%08x modes=%08x dot=%08x input=%08x compare=%08x "
		"rgb-in,out,alpha-in,out%s final=%08x,%08x\n", (unsigned)p->PSCombinerCount, (unsigned)p->PSTextureModes,
		(unsigned)p->PSDotMapping, (unsigned)p->PSInputTexture, (unsigned)p->PSCompareMode, words,
		(unsigned)p->PSFinalCombinerInputsABCD, (unsigned)p->PSFinalCombinerInputsEFG);
	fprintf(stderr, "look: constants%s\n", *constants ? constants : " none");
}

/* Report at most eight lines per draw, each with one fprintf so another
   thread cannot split it. */
static void write_hit(struct look_hit const *hit)
{
	struct look_draw const *d = &hit->draw;
	struct port_triangle const *t = &hit->triangle;
	char target[96] = "screen", shader[16] = "none";
	unsigned i;
	if (d->target)
		snprintf(target, sizeof(target), "target=%u point=%u,%u read-by=%u stage=%u",
			d->target, hit->x, hit->y, hit->reader, hit->stage);
	if (d->program)
		snprintf(shader, sizeof(shader), "%08x", port_hash32(PORT_HASH32, &d->shader, sizeof(d->shader)));
	fprintf(stderr, "look: draw %u %s %ux%u depth=%s compare=%x write-depth=%u color-mask=%08x "
		"blend=%u op=%x src=%x dst=%x color=%08x alpha-test=%u func=%x ref=%u kill=%x "
		"vp=%08x instructions=%u ps=%s\n", d->number, target, d->width, d->height,
		d->depth == D3DZB_USEW ? "w" : d->depth ? "z" : "off", d->compare, d->writes_depth, d->mask,
		d->blend, d->operation, d->source, d->destination, d->blend_color, d->alpha, d->function, d->reference,
		d->kill, d->vertex_hash, d->instructions, shader);
	fprintf(stderr, "look: xyzw (%.9g,%.9g,%.9g,%.9g) (%.9g,%.9g,%.9g,%.9g) (%.9g,%.9g,%.9g,%.9g)\n",
		t->x[0], t->y[0], t->z[0], t->w[0], t->x[1], t->y[1], t->z[1], t->w[1], t->x[2], t->y[2], t->z[2], t->w[2]);
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		write_stage(i, &d->stages[i], t);
	if (d->program)
		write_combiners(d);
}

/* Print a captured frame, free its saved draws and arm the next request
   up to LOOK_PRESSES. Starting at present keeps a mid-frame press from
   giving a partial report. Skipped, lost or empty frames leave it pending. */
void port_look_present(unsigned presses, int drawn)
{
	static unsigned answered;
	if (port_look_active)
	{
		if (drawn && frame.width)
		{
			unsigned i;
			fprintf(stderr, "look: frame %lu %ux%u point=%u,%u draws=%u covering=%u shown=%u target-draws-dropped=%u\n",
				port_graphics.swaps + 1, frame.width, frame.height, frame.width / 2, frame.height / 2,
				frame.draws, frame.hits, frame.kept, frame.dropped);
			for (i = 0; i < frame.kept; i++)
				write_hit(&frame.last[i]);
			answered++;
		}
		while (frame.first)
			forget_first();
		memset(&frame, 0, sizeof(frame));
	}
	port_look_active = answered < presses && answered < LOOK_PRESSES;
}
