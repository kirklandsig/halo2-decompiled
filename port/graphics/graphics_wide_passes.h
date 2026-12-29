/* port/graphics/graphics_wide_passes.h: what a pass over the screen keeps from one group of eight pixels to the next.
   Start with port_wide_even below and PORT_W(even_begin) in graphics_pixel_lanes_passes.h.
   When every stage steps one texel per pixel on a grid of 1/256 (PORT_W(even_on_grid)), the stages
   share a list of texels. Otherwise each stage keeps two texture rows filtered along the row.
   Both forms of eight pixels in graphics_wide.c use these records, one vector or two halves. */

#define PORT_EVEN_TEXELS 16      /* texels a pass's stages read at a pixel, four a stage */
#define PORT_EVEN_FAR 4096.0f    /* how far out a place in texels may lie */
#define PORT_EVEN_COLUMNS 640    /* the most columns, from a multiple of eight on, of a pass that goes by rows */
static int port_pixel_even_value = -1;

/* Computes the inputs PORT_W(span) needs for eight pixels starting at COLUMN on ROW.
   The 25 vectors hold two four-part colors, four stages' four-part coordinates and fog.
   Inputs the draw does not use can stay unset.
   The first argument supplies the triangle data for the ordinary raster calculation. */
typedef void (*port_even_places)(void const *triangle_data, long column, long row, void *inputs);

static struct __attribute__((aligned(64))) port_wide_even
{
	int texels, stages;
	int scaled;                      /* some stage steps other than a texel a pixel, or lies off the grid: ROWS, below */
	int plain;                       /* every stage reads its four parts, none a gray */
	int moved;                       /* stage 2's place comes from a texel: PORT_MODE_DOT and PORT_MODE_DOT_FLAT */
	int given;                       /* some stage lies off the grid, or its step is no power of two from 1/8 to 8: from PLACES */
	port_even_places places;
	void const *triangle_data;                 /* what PLACES is given first */
	long row;                                  /* the row AT is for */
	struct
	{
		uint32_t const *at;                    /* column 0's texel on that row */
		BYTE const *bits;
		size_t pitch;
		int x, y, last;                        /* its place from the pixel's; the last row */
		int hold;                              /* held at the first and last row, else come round */
		unsigned parts;                        /* those a stage weighs */
	} texel[PORT_EVEN_TEXELS];
	struct
	{
		int slot;                              /* the pixel program register that receives the stage's color */
		int weighed;                           /* combine four texels instead of taking the first */
		int own;                               /* one bit per channel to read, excluding copies and constant ones */
		int grey;                              /* how many channels starting with red share its value (0 for no copies) */
		uint32_t dark;                         /* port_even_dark_bits */
		int from[4];                           /* its four texels (the first alone when it weighs none) */
		float weight_x, weight_y;              /* of the second column and of the second row */
	} stage[PORT_TEXTURE_STAGES];
	/* the rows weighed along themselves, of the thread that walks the band */
	struct port_even_rows *rows;
	struct
	{
		int top, bottom;                       /* which of its two rows (bottom -1: it weighs one) */
		float weight_bottom;
	} between[PORT_TEXTURE_STAGES];
} port_wide_evens[PORT_PLAN_BANDS];

/* Each stage caches the texel columns and horizontal weights for a pass,
   plus two rows of horizontally filtered values scaled by 2^24.
   Matching across lets the next triangle reuse the columns and weights.
   Matching both across and down lets it reuse the rows too
   (PORT_W(even_stage_of)). A unit is a group of eight columns. The
   first one starts at a multiple of eight. */
#define PORT_EVEN_UNITS (PORT_EVEN_COLUMNS / 8 + 1)
enum { PORT_EVEN_LIT = 1, PORT_EVEN_DARK };    /* eight columns worked out: some texel counts, or all leave a pixel as it is */
struct port_even_rows
{
	struct port_even_stage
	{
		struct port_even_across
		{
			long from, to;                     /* the columns, FROM a multiple of eight */
			float x, step;                     /* column 0's place in texels, and the step */
			float corner, scale;               /* with GIVEN: the coordinate at screen column X (it changes by STEP a column), and the texels in a unit of it */
			int last, wrap, linear, given;     /* the level's last column and wrap mask; whether it filters; whether PLACES gives the columns */
		} across;
		struct port_even_down
		{
			unsigned long draw;                /* the plan's number, new for each draw */
			BYTE const *bits;
			size_t pitch;
			float y, step, corner, scale;
			int last, wrap, own, given;
			uint32_t dark;                     /* port_even_dark_bits */
		} down;
		long source_rows[2];                   /* the texture's rows that are held (-1: none) */
		unsigned char have[2][PORT_EVEN_UNITS];   /* which eight columns of each are worked out (0: not yet) */
		unsigned char how[PORT_EVEN_UNITS];    /* how eight columns' texels are read (PORT_W(even_fill)) */
		int __attribute__((aligned(32))) at[2][8 * PORT_EVEN_UNITS];
		float __attribute__((aligned(32))) weight_x[8 * PORT_EVEN_UNITS];
		float __attribute__((aligned(32))) filtered[2][4][8 * PORT_EVEN_UNITS];   /* by row, part and column */
	} stage[PORT_TEXTURE_STAGES];
};
static __thread struct port_even_rows *port_even_rows_own;

/* a triangle of a pass, as the raster stage gives it: its first corner's four stages'
   coordinates, their changes across and down, the corner's place, and the triangle's
   columns */
struct port_even_triangle
{
	float const (*corner)[4], (*across)[4], (*down)[4];
	float fx, fy;
	long left, right;
};

/* whether passes over the screen take these short ways: yes, but for HALO2_PORT_PIXEL_EVEN=0 */
static int port_even_on(void)
{
	if (port_pixel_even_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_EVEN");
		port_pixel_even_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_pixel_even_value;
}

/* the calling thread's rows, on a cache line, kept to its end; NULL without memory */
static struct port_even_rows *port_even_rows_ready(void)
{
	if (!port_even_rows_own)
	{
		char *room = (char *)calloc(1, sizeof(struct port_even_rows) + 64);
		if (room)
			port_even_rows_own = (struct port_even_rows *)(void *)(room + (64 - ((size_t)room & 63)));
	}
	return port_even_rows_own;
}

/* Returns a mask of the bits to test in each texel of STAGE.
   For a color-only draw that passes the color and fog checks, zero bits under the mask
   in every contributing texel mean the pixel stays unchanged (port_pixel_plan_dark).
   Returns 0 if this stage alone supplies no such test. */
static uint32_t port_even_dark_bits(struct port_pixel_plan const *plan, DWORD stage)
{
	return port_wide_bits_of(plan->dark ? plan->dark_parts[stage] : 0);
}

/* Finds level 0 of a texture as rows of 32-bit texels: in the texture itself, or as port_kept_at has it decoded. Returns 1 with
   the first row in *BITS and the bytes from one row to the next in *PITCH, or 0 where there is neither. */
static int port_even_words(struct port_plan_texture const *t, BYTE const **bits, size_t *pitch)
{
	struct port_plan_level const *l = &t->level[0];
	struct port_kept_level const *kept;
	if (t->flat == PORT_FLAT_ROWS)
	{
		*bits = l->s.bits;
		*pitch = l->s.pitch;
		return 1;
	}
	kept = port_kept_at(l);
	if (!kept)
		return 0;
	*bits = (BYTE const *)kept->texels;
	*pitch = (size_t)kept->row * 4;
	return 1;
}

/* Returns the index of a texel read shared by stages of this pass.
   X and Y are offsets from the pixel's position in the texture at BITS.
   Reuse an entry with the same source, offsets, row stride and vertical
   addressing rules. Otherwise add one. */
static int port_even_texel(struct port_wide_even *e, struct port_plan_texture const *t, BYTE const *bits, size_t pitch,
	int x, int y)
{
	struct port_plan_level const *l = &t->level[0];
	int const hold = l->wrap_v == ~(DWORD)0, last = l->limits_and_wrap_w[1];
	int j;
	for (j = 0; j < e->texels; j++)
		if (e->texel[j].bits == bits && e->texel[j].x == x && e->texel[j].y == y && e->texel[j].pitch == pitch &&
			e->texel[j].last == last && e->texel[j].hold == hold)
			return j;
	e->texel[j].bits = bits;
	e->texel[j].pitch = pitch;
	e->texel[j].x = x;
	e->texel[j].y = y;
	e->texel[j].last = last;
	e->texel[j].hold = hold;
	e->texel[j].parts = 0;
	e->texels++;
	return j;
}
