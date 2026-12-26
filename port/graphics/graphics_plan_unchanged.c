/* port/graphics/graphics_plan_unchanged.c: the pixels a draw leaves as they were.

   Much of what a scene is laid over with adds nothing where it is laid: a
   light's draw covers a whole wall and the light ends long before it, a
   mark's texture is empty around the mark. Such a pixel still read every
   texture and ran the program, to add 0. Here a draw's program is looked at
   once: which of its texels (or corners' colours), being 0, makes every
   part of the colour 0 that the blend would add. A span reads those stages
   first; where each of its lanes has such a 0, the others are not read, the
   program is not run, and the span's colour is 0. The blend, the depth and
   the stencil go on as ever, so the bytes are the same: 0 times any factor
   is 0, and the target's part comes back times 1.

   What is known to be 0 is followed by the exact rules alone: 0 times any
   number is 0, 0 plus 0 is 0, and a mapping or an output's step that adds
   something ends it. Constants are always numbers; the corners' values, and
   so a texel at a place made of them, may not be, and a lane where one is
   none is worked out (PORT_W(numbers)).
   HALO2_PORT_PIXEL_DARK: unset or 1, so; 0, every span is worked out */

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

/* the parts (a bit each) of the draw's colour that are 0 where the parts
   PARTS of the register SLOT are, and the parts MORE of OTHER */
static unsigned port_plan_dark_of(struct port_pixel_plan const *plan, unsigned slot, unsigned parts, unsigned other,
	unsigned more)
{
	unsigned char zero[PORT_PLAN_SLOTS] = { 0 };
	unsigned begins = plan->span_zero | plan->wide_zero, final[6] = { 0 }, one = 0, sum, ef, out = 0;
	DWORD i;
	int k, p, w;
	for (i = 0; i < 16; i++)
		if (begins >> i & 1)
			zero[i] = 15;
	zero[slot] |= (unsigned char)parts;
	zero[other] |= (unsigned char)more;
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
			got = write->source == PORT_PLAN_AB ? value[0] : write->source == PORT_PLAN_CD ? value[1] :
				write->source == PORT_PLAN_SUM ? value[2] : value[write->source == PORT_PLAN_AB_BLUE ? 0 : 1] & 4 ? 15 : 0;
			zero[write->slot] = (unsigned char)((zero[write->slot] & ~lanes) | (got & lanes));
		}
	}
	/* the final combiner: E, F, A, B, C, D */
	sum = plan->v1_invert || plan->r0_invert ? 0 : zero[PORT_REG_V1] & zero[PORT_REG_R0] & 7;
	for (ef = 0, k = 0; k < 6; k++)
	{
		struct port_plan_final_input const *in = &plan->final[k];
		if (plan->final_known[k])
			for (p = 0; p < 3; p++)
			{
				final[k] |= plan->final_value[k][p] == 0.0f ? 1u << p : 0;
				one |= k == 2 && plan->final_value[k][p] == 1.0f ? 1u << p : 0;
			}
		else if (!in->invert)
			final[k] = in->kind == PORT_PLAN_FINAL_SUM ? sum : in->kind == PORT_PLAN_FINAL_EF ? ef :
				in->alpha ? (zero[in->slot] & 8 ? 7 : 0) : zero[in->slot] & 7;
		if (k == 1)
			ef = final[0] | final[1];
	}
	for (p = 0; p < 3; p++)
		if ((final[5] >> p & 1) && (plan->abc_known ? plan->span_abc[p][0] == 0.0f :
				((final[2] | final[3]) >> p & 1) && ((final[4] | one) >> p & 1)))
			out |= 1u << p;
	if (!plan->g_invert && (zero[plan->g_slot] >> plan->g_lane & 1))
		out |= 8;
	return out;
}

/* whether a draw of STATE leaves the channels MASK as they were where the
   parts ZERO of its colour are 0 */
static int port_plan_dark_blend(struct port_pixel_state const *state, DWORD mask, unsigned zero)
{
	DWORD from = state->source_factor, to = state->destination_factor;
	int c;
	for (c = 0; c < 4; c++)
	{
		if (!(mask & (c == 3 ? 0xff000000u : 0xff0000u >> (8 * c))))
			continue;
		/* nothing is added, and the target's part stays whole */
		if (!((zero >> c & 1) || (from == 0x302 && (zero & 8))) ||
			!(to == 1 || (to == 0x303 && (zero & 8)) || (to == 0x301 && (zero >> c & 1))))
			return 0;
	}
	return 1;
}

/* (graphics_raster.c, once a draw, right after the plan is begun: MASK the
   channels the draw writes) */
void port_pixel_plan_dark(struct port_pixel_plan *plan, struct port_pixel_state const *state, DWORD mask)
{
	static unsigned char const tries[3] = { 8, 7, 15 };
	unsigned skipped = 0;
	DWORD u, count = 0, pass;
	int any = 0, k;
	if (!plan)
		return;
	plan->dark = 0;
	if (plan->wide != 1 || plan->check || plan->kill || !state->blend || state->alpha_test || !mask ||
		(state->operation != 0x8006 && state->operation != 0x800b) || !port_pixel_dark_mode())
		return;
	memset(plan->dark_parts, 0, sizeof(plan->dark_parts));
	memset(plan->dark_twos, 0, sizeof(plan->dark_twos));
	for (u = 0; u < plan->used_count + 2; u++)
	{
		DWORD stage = u < plan->used_count ? plan->used[u] : PORT_TEXTURE_STAGES + u - plan->used_count;
		unsigned slot = stage < PORT_TEXTURE_STAGES ? PORT_REG_T0 + stage : stage == PORT_TEXTURE_STAGES ? PORT_REG_V0 : PORT_REG_V1;
		/* (the parts of the register that are there to be looked at) */
		unsigned held = stage < PORT_TEXTURE_STAGES ? (unsigned)plan->textures[stage].held :
			plan->wide_reads & (stage == PORT_TEXTURE_STAGES ? PORT_WIDE_READS_V0 : PORT_WIDE_READS_V1) ? 15 : 0;
		if (stage < PORT_TEXTURE_STAGES && (plan->alike >> stage & 1))
			continue;
		for (k = 0; k < 3; k++)
			if ((tries[k] & held) && port_plan_dark_blend(state, mask, port_plan_dark_of(plan, slot, tries[k] & held, slot, 0)))
			{
				plan->dark_parts[stage] = (unsigned char)(tries[k] & held);
				any = 1;
				break;
			}
	}
	/* two texels that do together what neither does alone: a light's colour
	   and its shine, each added for itself */
	for (u = 0; u < plan->used_count; u++)
		for (pass = u + 1; pass < plan->used_count; pass++)
		{
			DWORD a = plan->used[u], b = plan->used[pass];
			unsigned held_a = (unsigned)plan->textures[a].held & 7, held_b = (unsigned)plan->textures[b].held & 7;
			if (((plan->alike >> a | plan->alike >> b) & 1) || plan->dark_parts[a] || plan->dark_parts[b] || !held_a || !held_b ||
				!port_plan_dark_blend(state, mask, port_plan_dark_of(plan, PORT_REG_T0 + a, held_a, PORT_REG_T0 + b, held_b)))
				continue;
			plan->dark_twos[a] |= (unsigned char)(1u << b);
			plan->dark_twos[b] |= (unsigned char)(1u << a);
			any = 1;
		}
	if (!any)
		return;
	/* the stages that are always read (those whose reads are counted by
	   more than their levels: a cube map, a volume, a depth map), then the
	   ones that may answer, a texture of one read before one of several,
	   then those that answer in twos, the one with the most others first,
	   and the rest last */
	for (u = 0; u < plan->used_count; u++)
	{
		DWORD stage = plan->used[u];
		if (state->texture_modes[stage] == 1 && !plan->textures[stage].shadow)
			skipped |= 1u << stage;
		else
			plan->dark_order[count++] = stage;
	}
	plan->dark_read = count;
	for (pass = 0; pass < 7; pass++)
		for (u = 0; u < plan->used_count; u++)
		{
			DWORD stage = plan->used[u], several = plan->textures[stage].most > 1;
			DWORD others = (DWORD)__builtin_popcount(plan->dark_twos[stage]);
			if ((skipped >> stage & 1) && pass == (plan->dark_parts[stage] ? several : others ? 5 - others : 5 + several))
				plan->dark_order[count++] = stage;
		}
	plan->dark = 1;
}
