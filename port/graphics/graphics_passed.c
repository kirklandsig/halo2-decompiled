/* port/graphics/graphics_passed.c: the device's report of requests from
   the game that the drawing code ignores or handles with a fallback.
   HALO2_PORT_PASSED_OVER selects standard error (`1`) or a file by name.
   Unset, empty or `0` turns the report off.

   graphics_state.c stores the game's settings. The rules below classify
   each render or texture stage setting by how the drawing code uses it.

     done    the device handles this value, including a constant copied
             into the pixel program
     same    the device ignores the state but does what the value asks
             (for example, it fills triangles)
     value   the device reads the state but uses a fallback for this value
     over    the device ignores the state and the value asks for something
             else, or the state has no rule

   For the last two kinds, count both the settings and the draws they
   could affect. Skip a blend factor when blending is off, for example,
   and skip a stage's settings when the program reads no texel there.

   A draw that reads a state the game has not set yet is counted apart. The
   tables start at 0 (but for the colour channels, all written), and the
   console's device starts with values of its own; whether 0 is the same there
   is for the reader of the list to say, state by state.

   The report groups clears by the low byte of their flags and counts
   clears with unknown bits separately. It also counts draws without a
   pixel program, draws with a compare word and calls with unexpected
   arguments. It ends with the frame notes' counts of unsupported formats,
   texture modes, push words and vertex operations.

   The rules are this file's own account of the other files, so
   port/graphics/test.py holds them against the source: a state a rule calls
   read must be named where the drawing code reads the tables, and one it calls
   not read must not be.

   The list is written when the program ends. A run that is stopped (a function
   the port does not have, a fault, a signal) runs no exit-time function, so a
   list that goes to a file is also written anew every so many draws
   (HALO2_PORT_PASSED_OVER_EVERY: unset a million, 0 at the end alone). */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_target.h"
#include "graphics_passed.h"

/* -1 until the setting is read, then 0 or 1 */
int port_passed_on = -1;

/* how a state is read */
enum
{
	HOW_UNKNOWN,     /* no rule: a state the game's source does not name */
	HOW_ANY,         /* read, every value counts as done (a color, a reference, a mask, a float) */
	HOW_SWITCH,      /* read as off (0) or on */
	HOW_COMPARE,     /* read: 0x200 to 0x207 */
	HOW_FACTOR,      /* read: a blend factor port_factor knows */
	HOW_OPERATION,   /* read: a blend operation port_pixel_begin knows */
	HOW_STENCIL,     /* read: a stencil operation port_pixel_stencil_word knows */
	HOW_CULL,        /* read: none, or one of the two turns */
	HOW_FRONT,       /* read: one of the two turns */
	HOW_DEPTH,       /* read: off, on z, on w */
	HOW_CLIP,        /* read: 0, bit 0, 0x10 */
	HOW_ADDRESS,     /* read: wrap, mirror, clamp, border */
	HOW_FILTER,      /* read: point, linear, the filter along a slant */
	HOW_MIP,         /* read: none, point, linear */
	HOW_KILL,        /* read: 0, or 4 for a texel of alpha 0 */
	HOW_PROGRAM,     /* a word of the pixel program set as a state: goes into the program */
	HOW_FIXED,       /* not read; the rule's value is what the device does anyway */
	HOW_OWN,         /* not read; a stage's own number is what the device does anyway */
	HOW_UNUSED,      /* not read; no value changes what the device draws, nor what the console does */
	HOW_NEVER        /* not read, and no value is known to be the device's way */
};

/* a set's four kinds (the text above) */
enum
{
	PASSED_DONE,
	PASSED_SAME,
	PASSED_VALUE,
	PASSED_OVER
};

struct port_passed_rule
{
	unsigned char state, how;
	DWORD fixed;
	char const *name;
};

/* the render states. The names are the game's (port/platform); a state
   with no row is one its source does not name. */
static struct port_passed_rule const port_passed_render_rules[] = {
	/* the pixel program's two constants a stage (shader_submit_changed_pixel_constants sets them
	   so after a program) and the final combiner's */
	{ 10, HOW_PROGRAM, 0, "the pixel program's first constant, stage 0" },
	{ 11, HOW_PROGRAM, 0, "the pixel program's first constant, stage 1" },
	{ 12, HOW_PROGRAM, 0, "the pixel program's first constant, stage 2" },
	{ 13, HOW_PROGRAM, 0, "the pixel program's first constant, stage 3" },
	{ 14, HOW_PROGRAM, 0, "the pixel program's first constant, stage 4" },
	{ 15, HOW_PROGRAM, 0, "the pixel program's first constant, stage 5" },
	{ 16, HOW_PROGRAM, 0, "the pixel program's first constant, stage 6" },
	{ 17, HOW_PROGRAM, 0, "the pixel program's first constant, stage 7" },
	{ 18, HOW_PROGRAM, 0, "the pixel program's second constant, stage 0" },
	{ 19, HOW_PROGRAM, 0, "the pixel program's second constant, stage 1" },
	{ 20, HOW_PROGRAM, 0, "the pixel program's second constant, stage 2" },
	{ 21, HOW_PROGRAM, 0, "the pixel program's second constant, stage 3" },
	{ 22, HOW_PROGRAM, 0, "the pixel program's second constant, stage 4" },
	{ 23, HOW_PROGRAM, 0, "the pixel program's second constant, stage 5" },
	{ 24, HOW_PROGRAM, 0, "the pixel program's second constant, stage 6" },
	{ 25, HOW_PROGRAM, 0, "the pixel program's second constant, stage 7" },
	{ D3DRS_PSFINALCOMBINERCONSTANT0, HOW_PROGRAM, 0, "D3DRS_PSFINALCOMBINERCONSTANT0" },
	{ D3DRS_PSFINALCOMBINERCONSTANT1, HOW_PROGRAM, 0, "D3DRS_PSFINALCOMBINERCONSTANT1" },
	{ D3DRS_ZFUNC, HOW_COMPARE, 0, "D3DRS_ZFUNC" },
	{ D3DRS_ALPHAFUNC, HOW_COMPARE, 0, "D3DRS_ALPHAFUNC" },
	{ D3DRS_ALPHABLENDENABLE, HOW_SWITCH, 0, "D3DRS_ALPHABLENDENABLE" },
	{ D3DRS_ALPHATESTENABLE, HOW_SWITCH, 0, "D3DRS_ALPHATESTENABLE" },
	{ D3DRS_ALPHAREF, HOW_ANY, 0, "D3DRS_ALPHAREF" },
	{ D3DRS_SRCBLEND, HOW_FACTOR, 0, "D3DRS_SRCBLEND" },
	{ D3DRS_DESTBLEND, HOW_FACTOR, 0, "D3DRS_DESTBLEND" },
	{ D3DRS_ZWRITEENABLE, HOW_SWITCH, 0, "D3DRS_ZWRITEENABLE" },
	{ D3DRS_COLORWRITEENABLE, HOW_ANY, 0, "D3DRS_COLORWRITEENABLE" },
	{ D3DRS_STENCILZFAIL, HOW_STENCIL, 0, "D3DRS_STENCILZFAIL" },
	{ D3DRS_STENCILPASS, HOW_STENCIL, 0, "D3DRS_STENCILPASS" },
	{ D3DRS_STENCILFUNC, HOW_COMPARE, 0, "D3DRS_STENCILFUNC" },
	{ D3DRS_STENCILREF, HOW_ANY, 0, "D3DRS_STENCILREF" },
	{ D3DRS_STENCILMASK, HOW_ANY, 0, "D3DRS_STENCILMASK" },
	{ D3DRS_STENCILWRITEMASK, HOW_ANY, 0, "D3DRS_STENCILWRITEMASK" },
	{ D3DRS_BLENDOP, HOW_OPERATION, 0, "D3DRS_BLENDOP" },
	{ D3DRS_BLENDCOLOR, HOW_ANY, 0, "D3DRS_BLENDCOLOR" },
	{ D3DRS_POLYGONOFFSETZSLOPESCALE, HOW_ANY, 0, "D3DRS_POLYGONOFFSETZSLOPESCALE" },
	{ D3DRS_POLYGONOFFSETZOFFSET, HOW_ANY, 0, "D3DRS_POLYGONOFFSETZOFFSET" },
	{ D3DRS_SOLIDOFFSETENABLE, HOW_SWITCH, 0, "D3DRS_SOLIDOFFSETENABLE" },
	{ D3DRS_DEPTHCLIPCONTROL, HOW_CLIP, 0, "D3DRS_DEPTHCLIPCONTROL" },
	{ D3DRS_STIPPLEENABLE, HOW_SWITCH, 0, "D3DRS_STIPPLEENABLE" },
	{ D3DRS_FOGENABLE, HOW_SWITCH, 0, "D3DRS_FOGENABLE" },
	/* the device runs vertex programs alone: no lighting of its own, and
	   the program's second colour always reaches the pixel program */
	{ D3DRS_LIGHTING, HOW_FIXED, 0, "D3DRS_LIGHTING" },
	{ D3DRS_SPECULARENABLE, HOW_FIXED, 1, "D3DRS_SPECULARENABLE" },
	{ D3DRS_POINTSPRITEENABLE, HOW_SWITCH, 0, "D3DRS_POINTSPRITEENABLE" },
	/* port_point_triangles always takes point size from the vertex
	   program. Public console tests find the same with point scaling on.
	   They vary factor A. We treat B and C alike because all three enter
	   the same sum. With scaling off the console uses a fixed size, so
	   count point draws with scaling off. The game enables scaling for
	   its weather particles drawn as points (view_projection_and_weather.cpp). */
	{ D3DRS_POINTSCALEENABLE, HOW_FIXED, 1, "D3DRS_POINTSCALEENABLE" },
	{ D3DRS_POINTSCALE_A, HOW_UNUSED, 0, "D3DRS_POINTSCALE_A" },
	{ D3DRS_POINTSCALE_B, HOW_UNUSED, 0, "D3DRS_POINTSCALE_B" },
	{ D3DRS_POINTSCALE_C, HOW_UNUSED, 0, "D3DRS_POINTSCALE_C" },
	{ D3DRS_FOGCOLOR, HOW_ANY, 0, "D3DRS_FOGCOLOR" },
	{ D3DRS_FILLMODE, HOW_FIXED, D3DFILL_SOLID, "D3DRS_FILLMODE" },
	{ D3DRS_TWOSIDEDLIGHTING, HOW_SWITCH, 0, "D3DRS_TWOSIDEDLIGHTING" },
	{ D3DRS_ZENABLE, HOW_DEPTH, 0, "D3DRS_ZENABLE" },
	{ D3DRS_STENCILENABLE, HOW_SWITCH, 0, "D3DRS_STENCILENABLE" },
	{ D3DRS_STENCILFAIL, HOW_STENCIL, 0, "D3DRS_STENCILFAIL" },
	{ D3DRS_FRONTFACE, HOW_FRONT, 0, "D3DRS_FRONTFACE" },
	{ D3DRS_CULLMODE, HOW_CULL, 0, "D3DRS_CULLMODE" },
	{ D3DRS_ZBIAS, HOW_ANY, 0, "D3DRS_ZBIAS" },
	{ D3DRS_LOGICOP, HOW_FIXED, 0, "D3DRS_LOGICOP" },
	/* shadow_map_states_begin sets 2 for the pass that draws a light's depth map
	   (four samples a pixel) and shadow_map_states_end 0 after it. The game's
	   vertex programs write window places in the target's own texels, so
	   the mode cannot change the map's size; where in a texel each depth is
	   taken under it is not settled here, and the device draws the pass as
	   with 0 */
	{ D3DRS_MULTISAMPLEMODE, HOW_FIXED, 0, "D3DRS_MULTISAMPLEMODE" },
	{ D3DRS_SHADOWFUNC, HOW_COMPARE, 0, "D3DRS_SHADOWFUNC" },
	{ D3DRS_LINEWIDTH, HOW_ANY, 0, "D3DRS_LINEWIDTH" },
	/* 0x110, the alpha as a pixel's share of samples: render_state_set_stipple_mode's
	   third way, which nothing in the game asks for, and one material of
	   every level (the bits an effect throws off), beside an alpha test
	   that leaves out what has none. It is for a target of several samples
	   a pixel, and the game has none: its pixels are drawn whole */
	{ D3DRS_SAMPLEALPHA, HOW_FIXED, 0, "D3DRS_SAMPLEALPHA" },
	{ D3DRS_DXT1NOISEENABLE, HOW_FIXED, 0, "D3DRS_DXT1NOISEENABLE" }
};

/* the stage states */
static struct port_passed_rule const port_passed_stage_rules[] = {
	{ D3DTSS_ADDRESSU, HOW_ADDRESS, 0, "D3DTSS_ADDRESSU" },
	{ D3DTSS_ADDRESSV, HOW_ADDRESS, 0, "D3DTSS_ADDRESSV" },
	{ D3DTSS_ADDRESSW, HOW_ADDRESS, 0, "D3DTSS_ADDRESSW" },
	{ D3DTSS_MAGFILTER, HOW_FILTER, 0, "D3DTSS_MAGFILTER" },
	{ D3DTSS_MINFILTER, HOW_FILTER, 0, "D3DTSS_MINFILTER" },
	{ D3DTSS_MIPFILTER, HOW_MIP, 0, "D3DTSS_MIPFILTER" },
	{ D3DTSS_MIPMAPLODBIAS, HOW_ANY, 0, "D3DTSS_MIPMAPLODBIAS" },
	{ D3DTSS_MAXMIPLEVEL, HOW_ANY, 0, "D3DTSS_MAXMIPLEVEL" },
	{ D3DTSS_MAXANISOTROPY, HOW_ANY, 0, "D3DTSS_MAXANISOTROPY" },
	{ D3DTSS_COLORKEYOP, HOW_FIXED, 0, "D3DTSS_COLORKEYOP" },
	{ D3DTSS_COLORSIGN, HOW_ANY, 0, "D3DTSS_COLORSIGN" },
	{ D3DTSS_ALPHAKILL, HOW_KILL, 0, "D3DTSS_ALPHAKILL" },
	{ D3DTSS_BUMPENVMAT00, HOW_ANY, 0, "D3DTSS_BUMPENVMAT00" },
	{ D3DTSS_BUMPENVMAT01, HOW_ANY, 0, "D3DTSS_BUMPENVMAT01" },
	{ D3DTSS_BUMPENVMAT11, HOW_ANY, 0, "D3DTSS_BUMPENVMAT11" },
	{ D3DTSS_BUMPENVMAT10, HOW_ANY, 0, "D3DTSS_BUMPENVMAT10" },
	{ D3DTSS_TEXCOORDINDEX, HOW_OWN, 0, "D3DTSS_TEXCOORDINDEX" },
	{ D3DTSS_BORDERCOLOR, HOW_ANY, 0, "D3DTSS_BORDERCOLOR" },
	/* the key colour matters with a key operation alone, which has its
	   own row */
	{ D3DTSS_COLORKEYCOLOR, HOW_FIXED, 0, "D3DTSS_COLORKEYCOLOR" }
};

#define PASSED_VALUES 6
#define PASSED_STAGE_STATES 32

struct port_passed_row
{
	struct port_passed_rule const *rule;
	unsigned long sets;                  /* how often it was set */
	unsigned long sets_by[4];            /* by the set's kind */
	unsigned long draws;                 /* draws made while it held a value of the last two kinds */
	/* the first values met of the last two kinds, the sets of each and
	   the draws under each */
	DWORD values[PASSED_VALUES];
	unsigned long value_sets[PASSED_VALUES], value_draws[PASSED_VALUES];
	unsigned long more_sets, more_draws; /* past those */
	unsigned long unset_draws;           /* draws that read it before its first set (the table's 0) */
	DWORD now;                           /* the value it holds */
	int now_kind;
};

static struct
{
	int ready;
	char path[1024];
	/* a list in a file is written anew every so many draws (0: at the end
	   alone), and next after so many more */
	unsigned long every, until_write;
	struct port_passed_row render[PORT_RENDER_STATE_COUNT];
	struct port_passed_row stage[PORT_TEXTURE_STAGES][PASSED_STAGE_STATES];
	/* how many rows hold a value of the last two kinds now: a draw looks
	   at the rows only when some do or some read states are still unset */
	unsigned render_wrong, stage_wrong;
	unsigned long draws, clears;
	unsigned long draws_no_program, draws_no_program_textured;
	unsigned long draws_compare_word;
	/* draws with fog on whose pixel program reads the fog register, and of
	   them those whose vertex program wrote no fog output (the count of
	   such vertices as it stood at the draw before) */
	unsigned long draws_fog, draws_fog_unwritten, fog_unwritten_seen;
	unsigned long clear_flags[256], clears_other_bits;
	/* draws counted once per stage with a color sign, by the format of the
	   texture the stage reads (carried out for every one but a depth) */
	unsigned long sign_draws[256];
	/* draws with a nonzero slope and depth offset enabled on w.
	   Only the constant offset contributes to the pixel's w. */
	unsigned long draws_slope_on_w;
	unsigned long scissors, scales, constant_modes;
	/* how many read states have not been set yet: a draw looks for them
	   only while there are some */
	unsigned render_unset, stage_unset[PORT_TEXTURE_STAGES];
} port_passed;

/* whether a rule's state is read by the drawing code */
static int port_passed_reads(struct port_passed_rule const *rule)
{
	return rule && rule->how != HOW_PROGRAM && rule->how != HOW_FIXED && rule->how != HOW_OWN &&
		rule->how != HOW_UNUSED && rule->how != HOW_NEVER;
}

/* which of the four a value is under a rule */
static int port_passed_kind(struct port_passed_rule const *rule, DWORD stage, DWORD value)
{
	if (!rule)
		return PASSED_OVER;
	switch (rule->how)
	{
	case HOW_ANY: case HOW_SWITCH: case HOW_PROGRAM:
		return PASSED_DONE;
	case HOW_COMPARE:
		return value >= 0x200 && value <= 0x207 ? PASSED_DONE : PASSED_VALUE;
	case HOW_FACTOR:
		return value <= 1 || (value >= 0x300 && value <= 0x308) || (value >= 0x8001 && value <= 0x8004) ?
			PASSED_DONE : PASSED_VALUE;
	case HOW_OPERATION:
		return value == 0x8006 || value == 0x8007 || value == 0x8008 || value == 0x800a || value == 0x800b ?
			PASSED_DONE : PASSED_VALUE;
	case HOW_STENCIL:
		return value == 0 || (value >= 0x1e00 && value <= 0x1e03) || value == 0x150a || value == 0x8507 ||
			value == 0x8508 ? PASSED_DONE : PASSED_VALUE;
	case HOW_CULL:
		return value == 0 || value == D3DCULL_CW || value == D3DCULL_CCW ? PASSED_DONE : PASSED_VALUE;
	case HOW_FRONT:
		return value == D3DCULL_CW || value == D3DCULL_CCW ? PASSED_DONE : PASSED_VALUE;
	case HOW_DEPTH:
		return value <= 2 ? PASSED_DONE : PASSED_VALUE;
	case HOW_CLIP:
		return value == 0 || value == 1 || value == 0x10 ? PASSED_DONE : PASSED_VALUE;
	case HOW_ADDRESS:
		return value >= 1 && value <= 4 ? PASSED_DONE : PASSED_VALUE;
	case HOW_FILTER:
		return value >= 1 && value <= 3 ? PASSED_DONE : PASSED_VALUE;
	case HOW_MIP:
		return value <= 2 ? PASSED_DONE : PASSED_VALUE;
	case HOW_KILL:
		return value == 0 || value == 4 ? PASSED_DONE : PASSED_VALUE;
	case HOW_FIXED:
		return value == rule->fixed ? PASSED_SAME : PASSED_OVER;
	case HOW_OWN:
		return value == stage ? PASSED_SAME : PASSED_OVER;
	case HOW_UNUSED:
		return PASSED_SAME;
	default:
		return PASSED_OVER;
	}
}

static void port_passed_write(int last);

static void port_passed_at_exit(void)
{
	port_passed_write(1);
}

static void port_passed_not_written(void)
{
	port_graphics_note("graphics: the list of what the device passes over (HALO2_PORT_PASSED_OVER) could not be written");
}

/* Initializes the report on the first call and returns 1 if reporting is
   on, 0 otherwise. Each state listed in the tables gets its rule.
   Other states keep a null rule. */
int port_passed_read(void)
{
	char const *word = getenv("HALO2_PORT_PASSED_OVER");
	unsigned i, stage;
	if (port_passed_on >= 0)
		return port_passed_on;
	if (!word || !*word || (word[0] == '0' && !word[1]) || strlen(word) >= sizeof port_passed.path)
	{
		if (word && strlen(word) >= sizeof port_passed.path)
			port_passed_not_written();
		port_passed_on = 0;
		return 0;
	}
	memset(&port_passed, 0, sizeof port_passed);
	if (!(word[0] == '1' && !word[1]))
		strcpy(port_passed.path, word);
	port_passed.every = 1000000;
	word = getenv("HALO2_PORT_PASSED_OVER_EVERY");
	if (word && *word)
		port_passed.every = strtoul(word, NULL, 10);
	port_passed.until_write = port_passed.every;
	for (i = 0; i < sizeof port_passed_render_rules / sizeof port_passed_render_rules[0]; i++)
	{
		port_passed.render[port_passed_render_rules[i].state].rule = &port_passed_render_rules[i];
		port_passed.render_unset += (unsigned)port_passed_reads(&port_passed_render_rules[i]);
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		for (i = 0; i < sizeof port_passed_stage_rules / sizeof port_passed_stage_rules[0]; i++)
		{
			port_passed.stage[stage][port_passed_stage_rules[i].state].rule = &port_passed_stage_rules[i];
			port_passed.stage_unset[stage] += (unsigned)port_passed_reads(&port_passed_stage_rules[i]);
		}
	/* the one state the device sets itself when it is made (every colour
	   channel written: graphics_device.c) is not one the game left unset */
	port_passed.render[D3DRS_COLORWRITEENABLE].sets = 1;
	port_passed.render[D3DRS_COLORWRITEENABLE].sets_by[PASSED_DONE] = 1;
	port_passed.render_unset--;
	port_passed.ready = 1;
	port_passed_on = 1;
	atexit(port_passed_at_exit);
	return 1;
}

/* Finds the value's slot in the row or gives it the first empty slot.
   Returns -1 if all slots hold other values. */
static int port_passed_value(struct port_passed_row *row, DWORD value)
{
	int i;
	for (i = 0; i < PASSED_VALUES; i++)
	{
		if (!row->value_sets[i] && !row->value_draws[i])
		{
			row->values[i] = value;
			return i;
		}
		if (row->values[i] == value)
			return i;
	}
	return -1;
}

/* Count this setting and update the row's current value. WRONG counts
   rows currently of kind VALUE or OVER. UNSET counts states the drawing
   code reads that have never been set. */
static void port_passed_set(struct port_passed_row *row, unsigned *wrong, unsigned *unset, DWORD stage, DWORD value)
{
	int kind = port_passed_kind(row->rule, stage, value), was = row->sets ? row->now_kind : PASSED_DONE;
	if (!row->sets && port_passed_reads(row->rule))
		--*unset;
	row->sets++;
	row->sets_by[kind]++;
	if (kind >= PASSED_VALUE)
	{
		int at = port_passed_value(row, value);
		if (at >= 0)
			row->value_sets[at]++;
		else
			row->more_sets++;
	}
	*wrong += (kind >= PASSED_VALUE) - (was >= PASSED_VALUE);
	row->now = value;
	row->now_kind = kind;
}

void port_passed_render_state(DWORD state, DWORD value)
{
	if (port_passed.ready && state < PORT_RENDER_STATE_COUNT)
		port_passed_set(&port_passed.render[state], &port_passed.render_wrong, &port_passed.render_unset, 0, value);
}

void port_passed_stage_state(DWORD stage, DWORD state, DWORD value)
{
	if (port_passed.ready && stage < PORT_TEXTURE_STAGES && state < PASSED_STAGE_STATES)
		port_passed_set(&port_passed.stage[stage][state], &port_passed.stage_wrong, &port_passed.stage_unset[stage], stage,
			value);
}

static void port_passed_drawn(struct port_passed_row *row)
{
	int at = port_passed_value(row, row->now);
	row->draws++;
	if (at >= 0)
		row->value_draws[at]++;
	else
		row->more_draws++;
}

/* Returns the number of the render state that enables this state, or 0
   if it has no such switch. While the switch is off, the value reaches
   no pixel and the draw does not count for this state. */
static DWORD port_passed_switch(DWORD state)
{
	switch (state)
	{
	case D3DRS_SRCBLEND: case D3DRS_DESTBLEND: case D3DRS_BLENDOP: case D3DRS_BLENDCOLOR:
		return D3DRS_ALPHABLENDENABLE;
	case D3DRS_ALPHAFUNC: case D3DRS_ALPHAREF:
		return D3DRS_ALPHATESTENABLE;
	case D3DRS_ZFUNC: case D3DRS_ZWRITEENABLE:
		return D3DRS_ZENABLE;
	case D3DRS_STENCILFUNC: case D3DRS_STENCILFAIL: case D3DRS_STENCILZFAIL: case D3DRS_STENCILPASS:
	case D3DRS_STENCILREF: case D3DRS_STENCILMASK: case D3DRS_STENCILWRITEMASK:
		return D3DRS_STENCILENABLE;
	case D3DRS_POLYGONOFFSETZSLOPESCALE: case D3DRS_POLYGONOFFSETZOFFSET:
		return D3DRS_SOLIDOFFSETENABLE;
	case D3DRS_FRONTFACE:
		return D3DRS_TWOSIDEDLIGHTING;
	case D3DRS_FOGCOLOR:
		return D3DRS_FOGENABLE;
	default:
		return 0;
	}
}

static int port_passed_reads_fog(D3DPIXELSHADERDEF const *program);

/* Decides whether a render state applies to this draw once the caller
   has checked its switch. Line width counts for lines, point settings
   for points, blend color for constant blend factors and fog color for
   programs that read the fog register. The shadow function counts for
   a depth texture on any stage with a nonzero texture mode. */
static int port_passed_draw_reads(DWORD state, D3DPRIMITIVETYPE primitive)
{
	unsigned stage;
	if (state == D3DRS_LINEWIDTH)
		return primitive == D3DPT_LINELIST || primitive == D3DPT_LINESTRIP || (DWORD)primitive == 3;
	if (state == D3DRS_POINTSPRITEENABLE || state == D3DRS_POINTSCALEENABLE)
		return primitive == D3DPT_POINTLIST;
	/* Factors 0x8001 through 0x8004 use the constant blend color or its alpha. */
	if (state == D3DRS_BLENDCOLOR)
		return (D3D__RenderState[D3DRS_SRCBLEND] >= 0x8001 && D3D__RenderState[D3DRS_SRCBLEND] <= 0x8004) ||
			(D3D__RenderState[D3DRS_DESTBLEND] >= 0x8001 && D3D__RenderState[D3DRS_DESTBLEND] <= 0x8004);
	if (state == D3DRS_FOGCOLOR)
		return port_graphics.has_pixel_shader_program && port_passed_reads_fog(&port_graphics.pixel_shader_program);
	if (state != D3DRS_SHADOWFUNC)
		return 1;
	if (port_graphics.has_pixel_shader_program)
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			struct D3DBaseTexture const *texture = port_graphics.textures[stage];
			DWORD format = texture ? (texture->Format >> 8) & 0xff : 0;
			if ((format == 0x2a || format == 0x2e) &&
				((port_graphics.pixel_shader_program.PSTextureModes >> (5 * stage)) & 31))
				return 1;
		}
	return 0;
}

/* Decides whether a texture stage uses this state in its current mode.
   Mode 6 uses the 2 by 2 matrix to offset the coordinates. Only mode 2
   counts the W address mode. Border color counts if U, V or, in mode 2,
   W uses border addressing (4). */
static int port_passed_stage_reads(unsigned stage, unsigned state, DWORD mode)
{
	if (state == D3DTSS_ADDRESSW)
		return mode == 2;
	if (state == D3DTSS_BUMPENVMAT00 || state == D3DTSS_BUMPENVMAT01 || state == D3DTSS_BUMPENVMAT11 ||
		state == D3DTSS_BUMPENVMAT10)
		return mode == 6;
	if (state == D3DTSS_BORDERCOLOR)
		return D3D__TextureState[stage][D3DTSS_ADDRESSU] == 4 || D3D__TextureState[stage][D3DTSS_ADDRESSV] == 4 ||
			(mode == 2 && D3D__TextureState[stage][D3DTSS_ADDRESSW] == 4);
	return 1;
}

/* whether a stage's texture mode reads a texel (graphics_pixel.c's modes) */
static int port_passed_mode_reads(DWORD mode)
{
	return (mode >= 1 && mode <= 3) || mode == 6 || mode == 9 || mode == 11 || mode == 12;
}

/* whether a pixel program reads the fog register (3), in a stage it runs
   or in its final sum, as graphics_pixel.c looks for it */
static int port_passed_reads_fog(D3DPIXELSHADERDEF const *program)
{
	DWORD count = program->PSCombinerCount & 0xff, i, shift;
	for (i = 0; i < count && i < 8; i++)
		for (shift = 0; shift < 32; shift += 8)
			if (((program->PSRGBInputs[i] >> shift) & 15) == 3 || ((program->PSAlphaInputs[i] >> shift) & 15) == 3)
				return 1;
	for (shift = 0; shift < 32; shift += 8)
		if (((program->PSFinalCombinerInputsABCD >> shift) & 15) == 3 ||
			(shift && ((program->PSFinalCombinerInputsEFG >> shift) & 15) == 3))
			return 1;
	return 0;
}

/* the kinds of draw that the list counts by themselves */
static void port_passed_draw_kinds(void)
{
	/* the fog factor is the vertex program's fog output; a program that
	   writes none leaves it 1, no fog (graphics_program.c), as the public
	   description of such vertex programs has it. A game that meant fog
	   there gets none, so the draws that read it then are counted */
	if (port_graphics.has_pixel_shader_program && D3D__RenderState[D3DRS_FOGENABLE] &&
		port_passed_reads_fog(&port_graphics.pixel_shader_program))
	{
		port_passed.draws_fog++;
		if (port_pixel_counts.fog_unwritten != port_passed.fog_unwritten_seen)
			port_passed.draws_fog_unwritten++;
	}
	port_passed.fog_unwritten_seen = port_pixel_counts.fog_unwritten;
	/* The slope contributes to the offset on z only. The game's pass
	   with an offset on w sets the slope to zero. Ignore the sign bit
	   so both floating-point zeros count as zero. */
	if (D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] && D3D__RenderState[D3DRS_ZENABLE] == 2 &&
		(D3D__RenderState[D3DRS_POLYGONOFFSETZSLOPESCALE] & 0x7fffffffu))
		port_passed.draws_slope_on_w++;
	if (!port_graphics.has_pixel_shader_program)
	{
		port_passed.draws_no_program++;
		if (port_graphics.textures[0])
			port_passed.draws_no_program_textured++;
	}
	else if (port_graphics.pixel_shader_program.PSCompareMode)
		port_passed.draws_compare_word++;
}

/* whether the draw reads a render state: its switch, if it has one, is on */
static int port_passed_state_in_use(unsigned state, D3DPRIMITIVETYPE primitive)
{
	DWORD const under = port_passed_switch(state);
	return (!under || D3D__RenderState[under]) && port_passed_draw_reads(state, primitive);
}

/* counts the draw for each render state it reads whose value the device passes over, or that the game has not set */
static void port_passed_draw_states(D3DPRIMITIVETYPE primitive)
{
	unsigned state;
	if (port_passed.render_wrong)
		for (state = 0; state < PORT_RENDER_STATE_COUNT; state++)
			if (port_passed.render[state].sets && port_passed.render[state].now_kind >= PASSED_VALUE &&
				port_passed_state_in_use(state, primitive))
				port_passed_drawn(&port_passed.render[state]);
	/* a read state the game has not set yet: the drawing code reads the
	   table's 0 there, where the console's device has a value of its own
	   from the start */
	if (port_passed.render_unset)
		for (state = 0; state < PORT_RENDER_STATE_COUNT; state++)
			if (!port_passed.render[state].sets && port_passed_reads(port_passed.render[state].rule) &&
				port_passed_state_in_use(state, primitive))
				port_passed.render[state].unset_draws++;
}

/* the states of a stage that the draw reads its texture through */
static void port_passed_draw_stage(unsigned stage)
{
	struct D3DBaseTexture const *texture = port_graphics.textures[stage];
	DWORD const mode = (port_graphics.pixel_shader_program.PSTextureModes >> (5 * stage)) & 31;
	unsigned state;
	if (!texture || !port_passed_mode_reads(mode))
		return;
	if (D3D__TextureState[stage][D3DTSS_COLORSIGN] >> 28)
		port_passed.sign_draws[(texture->Format >> 8) & 0xff]++;
	if (!port_passed.stage_wrong && !port_passed.stage_unset[stage])
		return;
	for (state = 0; state < PASSED_STAGE_STATES; state++)
	{
		struct port_passed_row *row = &port_passed.stage[stage][state];
		/* (a state with no rule is counted whatever the read) */
		if (row->rule && !port_passed_stage_reads(stage, state, mode))
			continue;
		if (!row->sets && port_passed_reads(row->rule))
			row->unset_draws++;
		if (row->sets && row->now_kind >= PASSED_VALUE)
			port_passed_drawn(row);
	}
}

void port_passed_draw(D3DPRIMITIVETYPE primitive)
{
	unsigned stage;
	if (!port_passed.ready)
		return;
	port_passed.draws++;
	port_passed_draw_kinds();
	port_passed_draw_states(primitive);
	if (port_graphics.has_pixel_shader_program)
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			port_passed_draw_stage(stage);
	/* the list as the run goes (the head of this file) */
	if (port_passed.every && port_passed.path[0] && !--port_passed.until_write)
	{
		port_passed.until_write = port_passed.every;
		port_passed_write(0);
	}
}

void port_passed_clear(DWORD flags)
{
	if (!port_passed.ready)
		return;
	port_passed.clears++;
	port_passed.clear_flags[flags & 0xff]++;
	/* the colour's four channels, the depth and the stencil are the bits
	   the clear knows (graphics_target.c) */
	if (flags & ~0xf3u)
		port_passed.clears_other_bits++;
}

void port_passed_other(int what)
{
	if (!port_passed.ready)
		return;
	if (what == PORT_PASSED_SCISSORS)
		port_passed.scissors++;
	else if (what == PORT_PASSED_SCALE)
		port_passed.scales++;
	else if (what == PORT_PASSED_CONSTANT_MODE)
		port_passed.constant_modes++;
}

/* for the tests: the sets of a render state (stage below 0) or a stage
   state by kind, and the draws under a value of the last two kinds */
void port_passed_counts_of(int stage, DWORD state, unsigned long counts[5])
{
	struct port_passed_row const *row;
	memset(counts, 0, 5 * sizeof counts[0]);
	if (!port_passed.ready || state >= (stage < 0 ? (DWORD)PORT_RENDER_STATE_COUNT : (DWORD)PASSED_STAGE_STATES) ||
		stage >= (int)PORT_TEXTURE_STAGES)
		return;
	row = stage < 0 ? &port_passed.render[state] : &port_passed.stage[stage][state];
	memcpy(counts, row->sets_by, sizeof row->sets_by);
	counts[4] = row->draws;
}

/* for the tests: the draws that read a state before its first set */
unsigned long port_passed_unset_of(int stage, DWORD state)
{
	if (!port_passed.ready || state >= (stage < 0 ? (DWORD)PORT_RENDER_STATE_COUNT : (DWORD)PASSED_STAGE_STATES) ||
		stage >= (int)PORT_TEXTURE_STAGES)
		return 0;
	return stage < 0 ? port_passed.render[state].unset_draws : port_passed.stage[stage][state].unset_draws;
}

/* for the tests: draws, clears, draws with no pixel
   program, of them with a texture on stage 0, draws with a compare word,
   clears with a bit the clear does not know */
void port_passed_totals(unsigned long counts[6])
{
	counts[0] = port_passed.draws;
	counts[1] = port_passed.clears;
	counts[2] = port_passed.draws_no_program;
	counts[3] = port_passed.draws_no_program_textured;
	counts[4] = port_passed.draws_compare_word;
	counts[5] = port_passed.clears_other_bits;
}

/* for the tests: the calls with an argument other than the game's: scissor
   rectangles, back buffer scales, constant modes */
void port_passed_others(unsigned long counts[3])
{
	counts[0] = port_passed.scissors;
	counts[1] = port_passed.scales;
	counts[2] = port_passed.constant_modes;
}

/* for the tests: the draws with fog on that read the fog register, and of them
   those whose vertex program wrote no fog output */
void port_passed_fog(unsigned long counts[2])
{
	counts[0] = port_passed.draws_fog;
	counts[1] = port_passed.draws_fog_unwritten;
}

static char const *const port_passed_words[4] = {
	"done", "not read; the value is what the device does anyway", "read, but not with this value", "not read"
};

/* the rows of both tables, one after another: the render states (stage -1), then each stage's states */
enum { PASSED_ROWS = PORT_RENDER_STATE_COUNT + PORT_TEXTURE_STAGES * PASSED_STAGE_STATES };
static struct port_passed_row const *port_passed_row_at(unsigned i, int *stage, unsigned *state)
{
	if (i < PORT_RENDER_STATE_COUNT)
	{
		*stage = -1;
		*state = i;
		return &port_passed.render[i];
	}
	i -= PORT_RENDER_STATE_COUNT;
	*stage = (int)(i / PASSED_STAGE_STATES);
	*state = i % PASSED_STAGE_STATES;
	return &port_passed.stage[*stage][*state];
}

static void port_passed_table_write(FILE *file, int stage)
{
	if (stage < 0)
		fprintf(file, "passed over\trender state");
	else
		fprintf(file, "passed over\tstage state %d", stage);
}

/* one row: its number, name, sets by kind, and the values not carried out
   with their sets and draws */
static void port_passed_row_write(FILE *file, int stage, unsigned state, struct port_passed_row const *row)
{
	int kind = row->sets_by[PASSED_OVER] ? PASSED_OVER : row->sets_by[PASSED_VALUE] ? PASSED_VALUE :
		row->sets_by[PASSED_SAME] ? PASSED_SAME : PASSED_DONE, i;
	port_passed_table_write(file, stage);
	fprintf(file, "\t0x%02x\t%s\t%s\tsets %lu (done %lu, same %lu, value %lu, over %lu)\tdraws %lu", state,
		row->rule ? row->rule->name : "a state the game's source does not name", port_passed_words[kind], row->sets,
		row->sets_by[PASSED_DONE], row->sets_by[PASSED_SAME], row->sets_by[PASSED_VALUE], row->sets_by[PASSED_OVER],
		row->draws);
	for (i = 0; i < PASSED_VALUES && (row->value_sets[i] || row->value_draws[i]); i++)
		fprintf(file, "%s0x%lx: %lu sets, %lu draws", i ? "; " : "\t", (unsigned long)row->values[i],
			row->value_sets[i], row->value_draws[i]);
	if (row->more_sets || row->more_draws)
		fprintf(file, "; other values: %lu sets, %lu draws", row->more_sets, row->more_draws);
	fprintf(file, "\n");
}

/* a read state that draws read before its first set */
static void port_passed_unset_write(FILE *file, int stage, unsigned state, struct port_passed_row const *row)
{
	port_passed_table_write(file, stage);
	fprintf(file, "\t0x%02x\t%s\tread before the game set it (the table's 0, %s)\tdraws %lu\tsets after them %lu\n", state,
		row->rule->name, port_passed_kind(row->rule, (DWORD)(stage < 0 ? 0 : stage), 0) == PASSED_DONE ?
		"a value its reader knows" : "no value its reader knows", row->unset_draws, row->sets);
}

/* Writes the report's state tables and summary. Unsupported settings
   come first, then ignored settings that match the device, then states
   read before their first set. A draw counts once per affected state. */
static void port_passed_states_write(FILE *file)
{
	unsigned done = 0, same = 0, over = 0, state, i, pass;
	unsigned long wrong_draws = 0;
	int stage;
	for (pass = 0; pass < 2; pass++)
		for (i = 0; i < PASSED_ROWS; i++)
		{
			struct port_passed_row const *row = port_passed_row_at(i, &stage, &state);
			int const lost = row->sets_by[PASSED_VALUE] || row->sets_by[PASSED_OVER],
				unread = row->sets_by[PASSED_SAME] != 0;
			if (!pass)
				wrong_draws += row->draws;
			if (!row->sets)
				continue;
			if (!pass && lost)
				over++;
			else if (!pass && unread)
				same++;
			else if (!pass)
				done++;
			if (pass ? !lost && unread : lost)
				port_passed_row_write(file, stage, state, row);
		}
	for (i = 0; i < PASSED_ROWS; i++)
	{
		struct port_passed_row const *row = port_passed_row_at(i, &stage, &state);
		if (row->unset_draws)
			port_passed_unset_write(file, stage, state, row);
	}
	fprintf(file, "passed over\tstates set: %u carried out whatever was set, %u not read with only values the device "
		"does anyway, %u with a value not carried out; draws counted under those: %lu\n", done, same, over, wrong_draws);
}

/* a line of the bytes that were counted, each with its count; none where none was */
static void port_passed_bytes_write(FILE *file, char const *what, unsigned long const counts[256])
{
	unsigned i;
	int any = 0;
	for (i = 0; i < 256; i++)
	{
		if (!counts[i])
			continue;
		if (any++)
			fprintf(file, "; ");
		else
			fprintf(file, "passed over\t%s\t", what);
		fprintf(file, "0x%02x: %lu", i, counts[i]);
	}
	if (any)
		fprintf(file, "\n");
}

/* the clears, the draws under something the device reads its own way, and the calls with another argument than the
   game's */
static void port_passed_calls_write(FILE *file)
{
	port_passed_bytes_write(file, "clears by the low byte of their flags", port_passed.clear_flags);
	fprintf(file, "passed over\tclears with a bit the clear does not know\t%lu\n", port_passed.clears_other_bits);
	port_passed_bytes_write(file, "draws under a colour sign by the format of the texture read", port_passed.sign_draws);
	fprintf(file, "passed over\tdraws with the depth offset's slope set while the depth test is on w (the slope is not "
		"read there)\t%lu\n", port_passed.draws_slope_on_w);
	fprintf(file, "passed over\tdraws with no pixel program (the vertex colour alone is drawn), of them with a texture "
		"on stage 0\t%lu, %lu\n", port_passed.draws_no_program, port_passed.draws_no_program_textured);
	fprintf(file, "passed over\tdraws whose pixel program has a compare word (no texture mode the device runs reads it)"
		"\t%lu\n", port_passed.draws_compare_word);
	fprintf(file, "passed over\tdraws with fog on whose pixel program reads the fog register, of them with vertices whose "
		"program wrote no fog output (the factor is then 1, no fog)\t%lu, %lu\n", port_passed.draws_fog,
		port_passed.draws_fog_unwritten);
	fprintf(file, "passed over\tscissor rectangles set, back buffer scales other than 1, constant modes other than the "
		"game's 0x11\t%lu, %lu, %lu\n", port_passed.scissors, port_passed.scales, port_passed.constant_modes);
}

/* what the frame file's notes count too: words, primitives, vertex operations and textures not carried out */
static void port_passed_undrawn_write(FILE *file)
{
	unsigned long read = 0, passed = 0, drawn = 0, vertices = 0, undrawn = 0, runs = 0, faults = 0;
	unsigned i;
	/* (none of these waits for the queued draws: the program's end may come on
	   another thread than the game's, which alone may wait for them) */
	port_push_counts(&read, &passed);
	port_stream_counts(&drawn, &vertices, &undrawn);
	port_program_counts(&runs, &faults);
	fprintf(file, "passed over\tpush words the game wrote itself, of them passed over (methods not run)\t%lu, %lu\n",
		read, passed);
	fprintf(file, "passed over\tprimitives not drawn (no target the device works on, nothing to draw); stream draws not "
		"drawn (an attribute type not read)\t%lu; %lu\n", port_target_counts.undrawn, undrawn);
	fprintf(file, "passed over\tvertex program operations not known\t%lu\n", faults);
	fprintf(file, "passed over\tdraws with a texture of a format not read, with a stage in a texture mode not run"
		"\t%lu, %lu\n", port_pixel_counts.formats_unknown, port_pixel_counts.texture_modes_unknown);
	for (i = 0; i < 256; i++)
		if (port_pixel_unread.formats[i])
			fprintf(file, "passed over\ttexture format 0x%02x not read\tdraws %lu\n", i, port_pixel_unread.formats[i]);
	for (i = 0; i < 32; i++)
		if (port_pixel_unread.modes[i])
			fprintf(file, "passed over\ttexture mode %u not run\tdraws %lu\n", i, port_pixel_unread.modes[i]);
}

/* the whole list, to where it goes */
static void port_passed_list_write(FILE *file)
{
	fprintf(file, "passed over\tthe list of what the game set and the device did not carry out "
		"(HALO2_PORT_PASSED_OVER): %lu draws, %lu clears\n", port_passed.draws, port_passed.clears);
	port_passed_states_write(file);
	port_passed_calls_write(file);
	port_passed_undrawn_write(file);
	fprintf(file, "passed over\tend of the list\n");
	fflush(file);
}

/* the list in its file: written under a name beside it and put in its place
   whole, so that a run stopped in the middle of a write, or a full disk,
   leaves the list of the time before. 0 where it could not be */
static int port_passed_file_write(void)
{
	char part[sizeof port_passed.path + 8];
	FILE *file;
	int whole;
	snprintf(part, sizeof part, "%s.part", port_passed.path);
	file = fopen(part, "w");
	if (!file)
		return 0;
	port_passed_list_write(file);
	whole = !ferror(file); /* fclose does not tell of an earlier write that failed */
	if (fclose(file) == 0 && whole)
		return port_file_replace(part, port_passed.path);
	remove(part);
	return 0;
}

/* the list as it stands. LAST: at the program's end, which may come on another
   thread while the game's still draws; so one thread writes at a time, and
   none after the last */
static void port_passed_write(int last)
{
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_lock(&lock);
	if (port_passed.ready)
	{
		if (!port_passed.path[0])
			port_passed_list_write(stderr);
		else if (!port_passed_file_write())
			port_passed_not_written();
		if (last)
			port_passed.ready = 0;
	}
	pthread_mutex_unlock(&lock);
}
