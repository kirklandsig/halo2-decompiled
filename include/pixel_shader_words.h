/* Names for the packed words of a pixel shader (D3DPIXELSHADERDEF). The device calculates a pixel in up to
   eight stages, called combiners, and a final one. Each stage has one calculation for color and one for alpha.
   It multiplies input A by B and C by D. Each product and their sum can go to separate registers.
   The final stage makes the color A * B + (1 - A) * C + D and takes the alpha from input G. */

#ifndef PIXEL_SHADER_WORDS_H
#define PIXEL_SHADER_WORDS_H

/* Where an input comes from and where a result goes. A result can also replace the vertex color or a texture's
   color for the stages after it. PS_COMBINERINPUTS packs four inputs, a byte each with A on top.
   The final stage has two such words, one for A, B, C and D and one for E, F and G. */
enum e_combiner_register
{
	_combiner_zero = 0,
	_combiner_constant0 = 1,
	_combiner_constant1 = 2,
	_combiner_vertex_color = 4,
	_combiner_second_vertex_color = 5,
	_combiner_texture0 = 8,
	_combiner_texture1 = 9,
	_combiner_texture2 = 10,
	_combiner_texture3 = 11,
	_combiner_temporary0 = 12,
	_combiner_temporary1 = 13,
	_combiner_product_ef = 15 /* E * F, in the final stage only */
};

/* These bits select a register component and tell the combiner how to change its value.
   All forms except k_combiner_signed and k_combiner_signed_negated read a value from 0 to 1.
   The result can be negative. */
enum
{
	/* the alpha of the register in place of its color. The calculation for alpha reads the blue without it. */
	k_combiner_alpha = 0x10,
	k_combiner_inverted = 0x20, /* 1 minus the value */
	k_combiner_expanded = 0x40, /* twice the value minus 1 */
	k_combiner_expanded_negated = 0x60, /* 1 minus twice the value */
	k_combiner_half_minus = 0xa0, /* one half minus the value */
	k_combiner_signed = 0xc0, /* the value itself, from -1 to 1 */
	k_combiner_signed_negated = 0xe0, /* minus the value */

	_combiner_one = _combiner_zero | k_combiner_inverted,
	_combiner_minus_one = _combiner_zero | k_combiner_expanded,
	_combiner_one_half = _combiner_zero | k_combiner_half_minus
};

/* An output word names the registers for A * B, for C * D and for A * B + C * D. */
#define COMBINER_PRODUCT_TO(destination) ((destination) << 4)
#define COMBINER_SECOND_PRODUCT_TO(destination) (destination)
#define COMBINER_SUM_TO(destination) ((destination) << 8)
enum
{
	k_combiner_dot_product = 0x2000, /* A * B becomes red times red plus green times green plus blue times blue. */
	k_combiner_choose_product = 0x4000, /* In place of the sum, one of the products: C * D if a bit of temporary 0's
	                                       alpha is set, else A * B. k_combiner_choose_by_high_bit selects the bit. */
	k_combiner_result_doubled = 0x10000,
	k_combiner_result_quadrupled = 0x20000,
	k_combiner_result_halved = 0x30000
};

/* PSCombinerCount: the number of stages with these flags. Without a constant's per-stage flag, every stage
   reads that constant from the first stage. */
enum
{
	k_combiner_choose_by_high_bit = 0x100, /* k_combiner_choose_product tests the high bit of temporary 0's alpha. */
	k_combiner_constant0_per_stage = 0x1000,
	k_combiner_constant1_per_stage = 0x10000,
	k_combiner_constants_per_stage = k_combiner_constant0_per_stage | k_combiner_constant1_per_stage
};

/* PSFinalCombinerInputsEFG: a flag below the three inputs. It limits the sum of the second vertex color and
   temporary 0 to 1. The weather's shader sets it and does not read the sum. */
enum { k_combiner_clamp_color_sum = 0x80 };

/* PSTextureModes: five bits for each of the four textures. 1 reads a flat image. */
enum
{
	k_texture_modes_first_only = 1,
	k_texture_modes_first_two = 1 | (1 << 5),
	k_texture_modes_all_four = 1 | (1 << 5) | (1 << 10) | (1 << 15)
};

#endif
