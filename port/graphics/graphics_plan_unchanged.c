/* port/graphics/graphics_plan_unchanged.c: find spans whose blend leaves
   the target colour unchanged. A light, for example, can cover a wall
   well beyond the reach of its light.

   Start at port_pixel_plan_dark, which runs once per draw. It traces
   zero channels through the pixel program (port_plan_dark_of) and the
   blend (port_plan_dark_blend). It finds which texels, pairs of texels
   or vertex colors make the source contribution zero and the
   destination factor one. In the names here, dark means that the
   channels in question are zero.

   The spans are tested elsewhere, by the functions below. PORT_W(name)
   names a function for a vector form in graphics_lanes.h. Some functions
   are built only for eight lanes.

   PORT_W(textures_dark) tests these inputs as it reads a span. If every
   live lane passes a zero test and PORT_W(numbers) accepts its inputs,
   the span skips the remaining optional texture reads and the combiners.
   PORT_W(finish_shaded) skips the blend but still writes depth and
   stencil where required. When one row supplies two rows, the usual
   finishing steps run with a source color of zero, since the copy takes
   the color words along. A triangle of a single color runs them so too
   (PORT_W(out_still)), or has whole runs of groups blended with that
   zero (PORT_W(still_run)).

   In other eligible triangles, PORT_W(out_dark) shades a span of eight.
   If its colors stay the same and at least three whole groups remain,
   including this one, PORT_W(dark_way) can check how far the row is sure
   to keep its colors. Within that stretch, PORT_W(leave_group) skips
   shading after the tests and writes depth and stencil as needed.
   If passing pixels write depth or change stencil, only whole groups can skip shading.

   For a screen pass, PORT_W(even_unchanged) finds whole runs of spans
   whose colors stay unchanged. A pass that caches filtered rows can
   fill that cache during the test.

   The zero tests rely on multiplication by zero giving zero. The
   constants are finite, but vertex inputs and texture samples derived
   from them can be NaNs, which remain NaNs when multiplied by zero.

   HALO2_PORT_PIXEL_DARK enables this by default. Set it to 0 to disable it. */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"

static int port_pixel_dark_value = -1;

static int port_pixel_dark_mode(void)
{
	if (port_pixel_dark_value < 0)
	{
		char const *asked = getenv("HALO2_PORT_PIXEL_DARK");
		port_pixel_dark_value = !(asked && strcmp(asked, "0") == 0);
	}
	return port_pixel_dark_value;
}

/* Return a mask of output channels that must be zero if the channels
   marked by first_mask and second_mask in their respective slots are zero.
   Each mask has a bit for red, green, blue and alpha, in that order.
   This assumes that a product with a zero factor is zero. A NaN breaks
   that rule. PORT_W(textures_dark) uses PORT_W(numbers) to check
   the inputs before it skips shading. Screen passes use
   port_raster_even_dark to check their inputs. */
static unsigned port_plan_dark_of(struct port_pixel_plan const *plan, unsigned first_slot, unsigned first_mask,
	unsigned second_slot, unsigned second_mask)
{
	unsigned char zero[PORT_PLAN_SLOTS] = { 0 };
	unsigned begins = plan->span_zero | plan->wide_zero, final[PORT_FINAL_INPUTS] = { 0 }, one = 0, sum, ef, out = 0;
	DWORD i;
	int k, p, w;
	for (i = 0; i < 16; i++)
		if (begins >> i & 1)
			zero[i] = 15;
	zero[first_slot] |= (unsigned char)first_mask;
	zero[second_slot] |= (unsigned char)second_mask;
	/* R0 starts with stage 0's alpha */
	zero[PORT_REG_R0] = (unsigned char)((zero[PORT_REG_R0] & 7) | (zero[PORT_REG_T0] & 8));
	for (i = 0; i < plan->count; i++)
	{
		struct port_plan_stage const *st = &plan->stages[i];
		unsigned in[4] = { 0 }, value[3], kept = 0;
		for (k = 0; k < 4; k++)
			for (p = 0; p < 4; p++)
				if (st->known[k] ? st->span_known[k][p][0] == 0.0f : (zero[st->span[k][p].slot] >> st->span[k][p].part & 1) &&
						st->span_bias[k][p][0] == 0.0f)
					in[k] |= 1u << p;
		value[0] = in[0] | in[1];
		value[1] = in[2] | in[3];
		/* (a dot product is the sum of three, in the colour's parts) */
		if (st->ab_dot)
			value[0] = (value[0] & 8) | ((value[0] & 7) == 7 ? 7 : 0);
		if (st->cd_dot)
			value[1] = (value[1] & 8) | ((value[1] & 7) == 7 ? 7 : 0);
		/* (both, so also whichever of the two a multiplexer takes) */
		value[2] = value[0] & value[1];
		for (p = 0; p < 4; p++)
			if (st->span_scale_bias[p][0] == 0.0f)
				kept |= 1u << p;
		for (k = 0; k < 3; k++)
			value[k] &= kept;
		for (w = 0; w < st->writes; w++)
		{
			struct port_plan_write const *write = &st->write[w];
			unsigned lanes = 0, got;
			for (p = 0; p < 4; p++)
				lanes |= write->lanes[p] ? 1u << p : 0;
			switch (write->source)
			{
			case PORT_PLAN_AB: got = value[0]; break;
			case PORT_PLAN_CD: got = value[1]; break;
			case PORT_PLAN_SUM: got = value[2]; break;
			case PORT_PLAN_AB_BLUE: got = value[0] & 4 ? 15 : 0; break;
			case PORT_PLAN_CD_BLUE:
			default: got = value[1] & 4 ? 15 : 0; break;
			}
			zero[write->slot] = (unsigned char)((zero[write->slot] & ~lanes) | (got & lanes));
		}
	}
	/* final[] holds zero masks for E, F, A, B, C, D in that order.
	   RGB is A*B + (1-A)*C + D. The mask one marks channels where
	   A is known to be 1, so the term containing C vanishes. */
	sum = plan->v1_invert || plan->r0_invert ? 0 : zero[PORT_REG_V1] & zero[PORT_REG_R0] & 7;
	for (ef = 0, k = 0; k < PORT_FINAL_INPUTS; k++)
	{
		struct port_plan_final_input const *in = &plan->final[k];
		if (plan->final_known[k])
			for (p = 0; p < 3; p++)
			{
				final[k] |= plan->final_value[k][p] == 0.0f ? 1u << p : 0;
				one |= k == PORT_FINAL_A && plan->final_value[k][p] == 1.0f ? 1u << p : 0;
			}
		else if (!in->invert)
			final[k] = in->kind == PORT_PLAN_FINAL_SUM ? sum : in->kind == PORT_PLAN_FINAL_EF ? ef :
				in->alpha ? (zero[in->slot] & 8 ? 7 : 0) : zero[in->slot] & 7;
		if (k == PORT_FINAL_F)
			ef = final[PORT_FINAL_E] | final[PORT_FINAL_F];
	}
	for (p = 0; p < 3; p++)
		if ((final[PORT_FINAL_D] >> p & 1) && (plan->abc_known ? plan->span_abc[p][0] == 0.0f :
				((final[PORT_FINAL_A] | final[PORT_FINAL_B]) >> p & 1) && ((final[PORT_FINAL_C] | one) >> p & 1)))
			out |= 1u << p;
	if (!plan->g_invert && (zero[plan->g_slot] >> plan->g_lane & 1))
		out |= 8;
	return out;
}

/* Return 1 if blending leaves every selected target channel unchanged.
   mask selects bytes in the target's packed color. The low four bits of
   zero mark source channels known to be zero, in red, green, blue and
   alpha order. */
static int port_plan_dark_blend(struct port_pixel_state const *state, DWORD mask, unsigned zero)
{
	DWORD from = state->source_factor, to = state->destination_factor;
	int c;
	for (c = 0; c < 4; c++)
	{
		if (!(mask & (c == 3 ? 0xff000000u : 0xff0000u >> (8 * c))))
			continue;
		/* nothing is added, and the target's part stays whole */
		if (!((zero >> c & 1) || (from == D3DBLEND_SRCALPHA && (zero & 8))) ||
			!(to == D3DBLEND_ONE || (to == D3DBLEND_INVSRCALPHA && (zero & 8)) ||
				(to == PORT_BLEND_INV_SRC_COLOR && (zero >> c & 1))))
			return 0;
	}
	return 1;
}

/* Returns which inputs, when zero, leave a pass's pixels as they are, for the raster stage.
   The low four bits are the parts of the first color that must all be zero. The four bits from
   PORT_DARK_SECOND on are those of the second color. No bits for a color mean that it cannot tell.
   PORT_DARK_TEXELS is set if the texels of a single stage can tell. Returns 0 if none of these can. */
unsigned port_pixel_plan_dark_by(struct port_pixel_plan const *plan)
{
	unsigned by;
	DWORD u;
	if (!plan->dark)
		return 0;
	by = plan->dark_parts[PORT_TEXTURE_STAGES] | (unsigned)plan->dark_parts[PORT_TEXTURE_STAGES + 1] << PORT_DARK_SECOND;
	for (u = 0; u < plan->used_count; u++)
		if (plan->dark_parts[plan->used[u]])
			by |= PORT_DARK_TEXELS;
	return by;
}

int port_pixel_plan_dark_texels(struct port_pixel_plan const *plan)
{
	return plan->dark && !plan->dark_read;
}

/* Set up the zero tests and texture read order once per draw, after
   graphics_queue.c or graphics_bands.c begins the plan. mask selects
   the target channels the draw writes. */
void port_pixel_plan_dark(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD mask)
{
	static unsigned char const tries[3] = { 8, 7, 15 };
	unsigned skippable = 0;
	DWORD u, count = 0, pass;
	int any = 0, k;
	if (!plan)
		return;
	plan->dark = 0;
	if (plan->wide != PORT_WIDE_PLAIN || plan->check || plan->kill || !state->blend || state->alpha_test || !mask ||
		(state->operation != D3DBLENDOP_ADD && state->operation != PORT_BLEND_OP_REVERSE_SUBTRACT) || !port_pixel_dark_mode())
		return;
	memset(plan->dark_parts, 0, sizeof(plan->dark_parts));
	memset(plan->dark_twos, 0, sizeof(plan->dark_twos));
	for (u = 0; u < plan->used_count + 2; u++)
	{
		DWORD stage = u < plan->used_count ? plan->used[u] : PORT_TEXTURE_STAGES + u - plan->used_count;
		unsigned slot = stage < PORT_TEXTURE_STAGES ? PORT_REG_T0 + stage :
			stage == PORT_TEXTURE_STAGES ? PORT_REG_V0 : PORT_REG_V1;
		/* Try alpha, RGB, then all four channels, using only the
		   channels available in this register. */
		unsigned held = stage < PORT_TEXTURE_STAGES ? (unsigned)plan->textures[stage].held :
			plan->wide_reads & (stage == PORT_TEXTURE_STAGES ? PORT_WIDE_READS_V0 : PORT_WIDE_READS_V1) ? 15 : 0;
		/* (an alpha that is always 1 is never 0) */
		int const alpha_one = stage < PORT_TEXTURE_STAGES && plan->textures[stage].alpha_one;
		if (stage < PORT_TEXTURE_STAGES && (plan->alike >> stage & 1))
			continue;
		for (k = 0; k < 3; k++)
		{
			unsigned const parts = tries[k] & held;
			if (parts && !((parts & 8) && alpha_one) &&
				port_plan_dark_blend(state, mask, port_plan_dark_of(plan, slot, parts, slot, 0)))
			{
				plan->dark_parts[stage] = (unsigned char)parts;
				any = 1;
				break;
			}
		}
	}
	/* two texels that do together what neither does alone: a light's colour
	   and its shine, each added for itself */
	for (u = 0; u < plan->used_count; u++)
		for (pass = u + 1; pass < plan->used_count; pass++)
		{
			DWORD a = plan->used[u], b = plan->used[pass];
			unsigned held_a = (unsigned)plan->textures[a].held & PORT_PARTS_RGB;
			unsigned held_b = (unsigned)plan->textures[b].held & PORT_PARTS_RGB;
			if (((plan->alike >> a | plan->alike >> b) & 1) ||
				plan->dark_parts[a] || plan->dark_parts[b] || !held_a || !held_b ||
				!port_plan_dark_blend(state, mask,
					port_plan_dark_of(plan, PORT_REG_T0 + a, held_a, PORT_REG_T0 + b, held_b)))
				continue;
			plan->dark_twos[a] |= (unsigned char)(1u << b);
			plan->dark_twos[b] |= (unsigned char)(1u << a);
			any = 1;
		}
	if (!any)
		return;
	/* Read mandatory stages first so their counts are kept. dark_read
	   marks the end of this group. The seven passes order the rest:
	   0 and 1 test single stages, 2 to 4 test pairs (most partners
	   first), 5 and 6 take the rest. Within the first and last groups,
	   a single read comes before several reads. */
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		if (state->texture_modes[stage] == 1 && !plan->textures[stage].shadow)
			skippable |= 1u << stage;
		else
			plan->dark_order[count++] = stage;
	}
	plan->dark_read = count;
	for (pass = 0; pass < 7; pass++)
		for (u = 0; u < plan->used_count; u++)
		{
			DWORD stage = plan->used[u], several = plan->textures[stage].most > 1;
			DWORD others = (DWORD)__builtin_popcount(plan->dark_twos[stage]);
			if ((skippable >> stage & 1) &&
				pass == (plan->dark_parts[stage] ? several : others ? 5 - others : 5 + several))
				plan->dark_order[count++] = stage;
		}
	plan->dark = 1;
}
