/* port/graphics/graphics_own.c: goes through the passes that the game's own
   code draws with no material of a level, so that the backend can make their
   shapes before the first draw. A shape is the set of draw states that
   determines a shader and a pipeline (graphics_shapes.h). The passes are the
   pictures of the menus, the blur and the glow, the fog, the sprites, the
   motion sensor, the weather and the like. Each is a function of the game's
   that puts a pixel program together, sets the states and draws, so its
   shapes are known before anything is loaded. The backend makes them while
   the game still reads its files (vulkan/level_shapes.h, port_vk_own_begin).

   port_own_programs holds the pixel programs without their constants.
   The comments name the game's functions they come from. Each row of
   port_own_rows pairs a program with render states and texture stages.
   Several passes can share a program. The depth ramps below build their
   programs from the number of doublings instead.

   Start at port_own_passes at the end of the file. It sets the device
   states for each pass so the backend
   can build the same shape key as at a draw. It restores the states
   after the last call.

   Where a stage's picture comes from the function's caller, its kind is the
   one seen in runs of the whole game over four maps. The rank is 0 for a usual
   pass, which most levels or the menus draw, 1 for one that few levels draw or
   that is known from the code alone. */

#include <stddef.h>
#include <string.h>

#include "graphics_level_internal.h"
#include "graphics_plan.h"   /* combiner input registers */
#include "graphics_shapes.h"

/* (what a row of the tables leaves out is 0) */
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"

/* what a stage reads */
enum
{
	OWN_NONE,
	OWN_SURFACE,                         /* a target the game has drawn into, its sides no powers of two */
	OWN_SURFACE_POWERS,                  /* one whose sides are powers of two */
	OWN_SURFACE_SWIZZLED,                /* a swizzled one */
	OWN_WORDS,                           /* linear words that came from the game's memory */
	OWN_WORDS_POWERS,
	OWN_WORDS_FOUR,                      /* linear with sides of powers of two, four bits a channel */
	OWN_BITMAP                           /* a bitmap: swizzled, blocks or bytes */
};

/* The byte HOW of a stage holds its address mode (D3DTADDRESS_WRAP and the
   others) in the low four bits and its filter in OWN_LINEAR. The magnifying
   and the minifying filter are the same in every pass here. */
#define OWN_LINEAR 0x20                  /* else the nearest texel */
/* A flag in the same byte, set together with D3DTADDRESS_BORDER: the border has OWN_PULSE_BORDER_COLOR, which is black
   but not transparent, where every other border here is 0. The motion sensor's pulse and mask have it
   (motion_sensor_finish_and_composite). The lighter way reads a bitmap with such a border by hand
   (port_vk_light_by_hand), so its shader differs. */
#define OWN_PULSE_BORDER 0x40
#define OWN_PULSE_BORDER_COLOR 0x46000000u

struct port_own_stage
{
	unsigned char kind, how;
};

struct port_own_program
{
	DWORD count, modes, dot, abcd, efg;
	DWORD color_in[8], color_out[8], alpha_in[8], alpha_out[8];
};

/* the render states of a pass */
struct port_own_states
{
	DWORD write;                         /* the channels written, as the game's word */
	DWORD source, destination, operation;   /* the blend; operation 0: none */
	unsigned char depth, compare;        /* the depth test: 0 off, 2 on w, and its function's low byte */
	unsigned char stencil;               /* the stencil written as water_draw_visibility_quad does */
	unsigned char alpha;                 /* the alpha test's function's low byte, 0 none */
};

struct port_own_row
{
	unsigned char program, when, rank;
	struct port_own_states states;
	struct port_own_stage stages[PORT_TEXTURE_STAGES];
	unsigned char formats;               /* 1: its bitmap comes from the level's data, in any of port_own_formats */
};

#define OWN_RGB PORT_WRITE_RGB
#define OWN_RGBA PORT_WRITE_RGBA
#define OWN_ALPHA 0x1000000u
#define OWN_BLUE 0x1u
#define OWN_TRANSITION_OP 0xf006u        /* screen_transition_draw_bitmap sets this operation */

/* ---- the programs ----

   Each row holds the packed words of a pixel program. The low byte of
   count gives the number of combiner stages. Bit 0x100 selects the high
   bit of the alpha value for the multiplexer. Bits 0x1000 and 0x10000
   give each stage its own first and second constant, respectively.
   A clear constant bit makes all stages use stage 0's entry for that
   constant.

   modes holds the texture mode of each stage, five bits a stage, stage 0
   lowest (enum port_texture_mode in graphics_pixel.h). dot holds the
   mappings for dot products, four bits a stage from stage 1.
   color_in and alpha_in hold four inputs a word, one byte each. The low
   four bits name the register (PORT_REG_ZERO and the others in
   graphics_plan.h). Bit 0x10 takes its alpha. Without that bit an alpha
   input takes blue. The top three bits choose the mapping of the value.
   color_out and alpha_out have three destination fields, four bits each
   starting at the low end. They specify where to write the second product,
   the first product and their sum. A zero field discards the result.
   With bit 0x4000 set, the third field directs the product that R0's
   alpha selects instead of the sum.
   abcd and efg hold the inputs of the final combiner.
   See port_combine in graphics_pixel_colour.c. */

enum
{
	P_PICTURE, P_MASKS_THREE, P_MASKS_FOUR, P_GATHER_SHIFT, P_GATHER_SHIFT_ALPHA, P_GATHER_HALF, P_GATHER,
	P_GATHER_FOUR, P_GATHER_WEIGHTED, P_GATHER_WEIGHTED_HALF, P_GATHER_COLOR, P_SPREAD, P_SPREAD_ALPHA, P_COPY,
	P_COPY_COLOR, P_COPY_ALL, P_NEAR, P_FOG_FLAT, P_FOG_TABLES, P_FOG_TABLES_SAVED, P_FOG_TABLE, P_FOG_COVERAGE, P_SPRITE,
	P_TINTED, P_TINTED_PUSHED, P_TRANSITION, P_TRANSITION_INVERSE, P_TRANSITION_BLEND, P_TRANSITION_TWO,
	P_TRANSITION_SIMPLE, P_TRANSITION_KEPT, P_TRANSITION_STRIPS, P_FLASH, P_FLASH_BRIGHTER, P_FLASH_DARKER,
	P_FLASH_INVERSE, P_FLASH_TINT, P_LAST_FRAME, P_SENSOR_PULSE, P_SENSOR_MASK, P_SENSOR_BLIPS, P_SENSOR, P_PLAIN,
	P_NOTHING, P_FLARE, P_DECAL, P_DECAL_BRIGHTER, P_WATER_SEEN, P_WEATHER, P_WEATHER_LINES, P_DECAL_TIMES,
	P_DECAL_DOUBLED, P_DECAL_INVERSE, P_RAY_CLEAR, P_RAY_SEEN, P_RAY_SHAPE, P_RAY_SPREAD, P_RAY, P_SHADE,
	P_COUNT
};

static struct port_own_program const port_own_programs[P_COUNT] = {
	/* interface_quad_set_material and interface_quad_draw: the interface's pictures and the films' (they take up to three;
	   the game gives one) */
	[P_PICTURE] = {0x11102, 0x1, 0, 0xc, 0x1c00, {0x8010902, 0xa010804}, {0x89, 0xac},
		{0x18111912, 0x1a111814}, {0x89, 0xac}},
	/* fog_sheets_blend_begin: four of a bitmap's pictures weighed together, for the
	   fog that lies in patches */
	[P_MASKS_THREE] = {0x11003, 0x8421, 0, 0xb01000c, 0x800,
		{0x8010902, 0xa010b02, 0x9010a02}, {0x3089, 0x30ab, 0xc00}},
	[P_MASKS_FOUR] = {0x11004, 0x8421, 0, 0x2c, 0x2c00, {0x8010902, 0xa010b02, 0x28292a2b, 0xc0d0000},
		{0x3089, 0x30ab, 0xcd, 0xc0}},
	/* render_filter_bloom: the glow, its first pass (with the alpha kept: the
	   game's switch g_bloom_mask_pass_started) */
	[P_GATHER_SHIFT] = {0x11004, 0x8421, 0, 0xf000d, 0xc110000, {0x8200920, 0xa200b20, 0xc200d20, 0xc200140},
		{0x30c00, 0x30d00, 0x30c00, 0x20d00}, {0x18201920, 0x1a201b20, 0x1c201d20, 0x1c110000},
		{0x30c00, 0x30d00, 0x30c00, 0x10d00}},
	[P_GATHER_SHIFT_ALPHA] = {0x11004, 0x8421, 0, 0x1c0f000d, 0xc111d00, {0x8200920, 0xa200b20, 0xc200d20, 0xc200140},
		{0x30c00, 0x30d00, 0x30c00, 0x20d00}, {0x18201920, 0x1a201b20, 0x1c201d20, 0x1c110000},
		{0x30c00, 0x30d00, 0x30c00, 0x10d00}},
	/* the blur's four reads (render_filters_and_visibility.cpp), in its four ways: with a
	   weight for the alpha, plain, and both with more weight for brighter samples */
	[P_GATHER_HALF] = {0x11003, 0x8421, 0, 0xc, 0x1c00, {0x8200920, 0xa200b20, 0xc200d20}, {0x30c00, 0x30d00, 0x30c00},
		{0x18201920, 0x1a201b20, 0x1c121d12}, {0x30c00, 0x30d00, 0xc00}},
	[P_GATHER] = {0x11003, 0x8421, 0, 0xc, 0x1c00, {0x8200920, 0xa200b20, 0xc200d20}, {0x30c00, 0x30d00, 0x30c00},
		{0x18201920, 0x1a201b20, 0x1c201d20}, {0x30c00, 0x30d00, 0x30c00}},
	/* render_target_copy_screen's, the same with a fourth step that does nothing */
	[P_GATHER_FOUR] = {0x11004, 0x8421, 0, 0xc, 0x1c00, {0x8200920, 0xa200b20, 0xc200d20}, {0x30c00, 0x30d00, 0x30c00},
		{0x18201920, 0x1a201b20, 0x1c201d20}, {0x30c00, 0x30d00, 0x30c00}},
	[P_GATHER_WEIGHTED] = {0x11008, 0x8421, 0, 0x40c0d00, 0x1c00,
		{0x8200940, 0xcc012020, 0xc082c09, 0xa200b40, 0xcd012020, 0xd0a2d0b, 0xc200d40, 0xc4012020},
		{0x20c00, 0x30c00, 0xc00, 0x20d00, 0x30d00, 0xd00, 0x20400, 0x30400},
		{0x18201920, 0x1a201b20, 0x1c201d20}, {0x30c00, 0x30d00, 0x30c00}},
	[P_GATHER_WEIGHTED_HALF] = {0x11008, 0x8421, 0, 0x40c0d00, 0x1c00,
		{0x8200940, 0xcc012020, 0xc082c09, 0xa200b40, 0xcd012020, 0xd0a2d0b, 0xc200d40, 0xc4012020},
		{0x20c00, 0x30c00, 0xc00, 0x20d00, 0x30d00, 0xd00, 0x20400, 0x30400},
		{0x18201920, 0x1a201b20, 0x1c121d12}, {0x30c00, 0x30d00, 0xc00}},
	/* screen_transition_blur_begin: the same gathering without the alpha */
	[P_GATHER_COLOR] = {0x11003, 0x8421, 0, 0xd, 0, {0x8200920, 0xa200b20, 0xc200d20}, {0x30c00, 0x30d00, 0x30d00}},
	/* render_filter_bloom: the glow laid over the picture */
	[P_SPREAD] = {0x11001, 0x1, 0, 0xc, 0, {0x8011800}, {0x10c00}},
	[P_SPREAD_ALPHA] = {0x11001, 0x1, 0, 0xc, 0, {0x8011811}, {0x10c00}},
	/* render_target_copy and render_filter_depth_of_field: one picture into another, whole;
	   crosshair_capture_begin and screen_transition_copy_begin, the colour alone; render_target_copy_screen,
	   with one read */
	[P_COPY] = {0x11001, 0x1, 0, 0x8, 0x1800},
	[P_COPY_COLOR] = {0x11001, 0x1, 0, 0x8, 0},
	[P_COPY_ALL] = {0x11001, 0x1, 0, 0xc, 0x1c00, {0x8200000}, {0xc0}, {0x18200000}, {0xc0}},
	/* render_filter_depth_of_field: where something near stands, alone in the alpha */
	[P_NEAR] = {0x11001, 0, 0, 0, 0x2000},
	/* fog_flat_begin: the fog of the sky; fog_layers_begin and
	   fog_sheets_depth_begin: the fog by a table (its depth read as a color, stages
	   0 and 2), of the air and of the patches; fog_sheets_composite_begin: by the saved
	   coverage of the patches */
	[P_FOG_FLAT] = {0x11001, 0, 0, 0x1200000, 0x1100},
	[P_FOG_TABLE] = {0x11004, 0x2621, 0x44, 0xc, 0x1c00, {0x10a021a, 0xc3c0d3d, 0, 0x3d0c1d01}, {0xcd, 0xc00, 0, 0xc00},
		{0x111a120a, 0x110a121a, 0x3c3d0820, 0x3d3c1d11}, {0xcd, 0xcd, 0xcd, 0xc00}},
	[P_FOG_TABLES] = {0x11006, 0xa621, 0x44, 0xc010000, 0xc00,
		{0xa20a120, 0xb0c1b1c, 0x10c020c, 0, 0xa010a02, 0x1c0c3c0d}, {0x10c00, 0xcd, 0x3045, 0, 0xcd, 0xc00},
		{0x1a20b120, 0, 0x2c2d0000, 0x24251a1a, 0x14150000}, {0x10c00, 0, 0x40, 0x58, 0xc0}},
	/* fog_sheets_depth_begin once more, for patches with something see-through in view: their coverage goes into the
	   blue channel, and P_FOG_COVERAGE lays the fog over the picture later */
	[P_FOG_TABLES_SAVED] = {0x11006, 0xa621, 0x44, 0xc, 0,
		{0xa20a120, 0xb0c1b1c, 0x10c020c, 0, 0xa010a02, 0x1c0c3c0d}, {0x10c00, 0xcd, 0x3045, 0, 0xcd, 0xc00},
		{0x1a20b120, 0, 0x2c2d0000, 0x24251a1a, 0x14150000}, {0x10c00, 0, 0x40, 0x58, 0xc0}},
	[P_FOG_COVERAGE] = {0x11001, 0x1, 0, 0x1c010000, 0x1c00, {0}, {0}, {0x8200000}, {0xc0}},
	/* sprite_set_default_states: the sprites */
	[P_SPRITE] = {0x11001, 0x1, 0, 0x80c0000, 0, {0x4140000}, {0xc0}},
	/* screen_transition_distort_begin: the transition's picture times a colour, and pushed about
	   by a second one */
	[P_TINTED] = {0x11001, 0x1, 0, 0x8010000, 0},
	[P_TINTED_PUSHED] = {0x11001, 0x2621, 0x11, 0xa010000, 0},
	/* screen_transition_draw_bitmap: a bitmap of the transition, in its ways: plain, inverse, with
	   a blend operation of its own, simple, and simple with the output alpha set to zero */
	[P_TRANSITION] = {0x11002, 0x1, 0, 0xf200000, 0xc0d1d00, {0x8200211, 0x8011811}, {0, 0xcd}},
	[P_TRANSITION_INVERSE] = {0x11002, 0x1, 0, 0xf110000, 0xc0d1d00, {0x8200211, 0x8011811}, {0x800, 0xcd}},
	[P_TRANSITION_BLEND] = {0x11002, 0x1, 0, 0xf200000, 0xc0d0000, {0x8200211, 0x8011811}, {0, 0xcd}},
	[P_TRANSITION_SIMPLE] = {0x11001, 0x1, 0, 0x8180000, 0x1800, {0}, {0}, {0x18110000}, {0x80}},
	[P_TRANSITION_KEPT] = {0x11001, 0x1, 0, 0x8180000, 0, {0}, {0}, {0x18110000}, {0x80}},
	/* screen_transition_draw_rotating_layers: two bitmaps turned against each other;
	   screen_transition_draw_scrolling_strips: its five strips */
	[P_TRANSITION_TWO] = {0x11002, 0x21, 0, 0xc, 0, {0x8110912}, {0xc00}},
	[P_TRANSITION_STRIPS] = {0x11001, 0x1, 0, 0x8180000, 0x1800, {0x8200000}, {0x80}, {0x18110000}, {0x10080}},
	/* screen_flash_draw: a colour over the whole view: by its alpha or taken away, the brighter or the darker of the two,
	   the view's inverse, and a tint */
	[P_FLASH] = {0x1, 0, 0, 0xc, 0x1c00, {0x1200000}, {0xc00}, {0x11200000}, {0xc00}},
	[P_FLASH_BRIGHTER] = {0x1, 0, 0, 0xc, 0x1c00, {0x1201140}, {0xc00}, {0}, {0xc00}},
	[P_FLASH_DARKER] = {0x1, 0, 0, 0xc, 0x1c00, {0x1201120}, {0xc00}, {0}, {0xc00}},
	[P_FLASH_INVERSE] = {0x1, 0, 0, 0xc, 0x1c00, {0x1411120}, {0xc00}, {0}, {0xc00}},
	[P_FLASH_TINT] = {0x1, 0, 0, 0xc, 0x1c00, {0x11200000}, {0xc00}, {0}, {0xc00}},
	/* render_filter_fade_saved_frame: a copy of the screen that a script asked for, fading over the new frames */
	[P_LAST_FRAME] = {0x11001, 0x1, 0, 0x8110000, 0x1100},
	/* motion_sensor_finish_and_composite: the pulse, the mask, and the finished sensor on the
	   screen; motion_sensor_begin_blips: its blips, added up */
	[P_SENSOR_PULSE] = {0x1, 0x1, 0, 0xc, 0x1c00, {0x8040000}, {0xc0}, {0x18140000}, {0xc0}},
	[P_SENSOR_MASK] = {0x1, 0x1, 0, 0x8, 0x1800},
	[P_SENSOR] = {0x1, 0x1, 0, 0x8, 0x1800, {0x8010000}, {0x80}, {0x18110000}, {0x80}},
	[P_SENSOR_BLIPS] = {0x1, 0x1, 0, 0x8040000, 0},
	/* solid_rectangle_begin: a rectangle of one colour */
	[P_PLAIN] = {0x1, 0, 0, 0xc, 0x1c00, {0x20040000}, {0xc0}, {0x20140000}, {0xc0}},
	/* lens_flares_test_visibility: the lights' visibility, nothing written */
	[P_NOTHING] = {0x11001, 0, 0, 0, 0},
	/* lens_flares_render_additive: the lights' flares */
	[P_FLARE] = {0x11002, 0x1, 0, 0x50f0004, 0xc0d1400, {0x8081524, 0xc0c0408}, {0xc5, 0xd4}},
	/* decal_layer_set_render_state: the marks on surfaces, by their layer: laid over by the
	   alpha (0 and 1), the brighter of the two (4) */
	[P_DECAL] = {0x11001, 0x1, 0, 0xf150000, 0xc1c1c00, {0x8040000}, {0xc0}, {0x18140000}, {0xc0}},
	[P_DECAL_BRIGHTER] = {0x11001, 0x1, 0, 0xc1c0000, 0, {0x8040000}, {0xc0}, {0x18140000}, {0xc0}},
	/* and multiplied (3), multiplied and doubled (2), and laid over by the bitmap's inverse alpha (5) */
	[P_DECAL_TIMES] = {0x11002, 0x1, 0, 0xc, 0, {0, 0x81c203c}, {0, 0xc00}, {0x18140000}, {0xc0}},
	[P_DECAL_DOUBLED] = {0x11002, 0x1, 0, 0xc, 0, {0, 0x81ca03c}, {0, 0xc00}, {0x18140000}, {0xc0}},
	[P_DECAL_INVERSE] = {0x11002, 0x1, 0, 0xf140000, 0xc0d1c00, {0x8040501, 0x182b200b}, {0xcd, 0xd00},
		{0x38140000, 0x1c0d0000}, {0xc0, 0xc0}},
	/* water_draw_visibility_quad: the water's plane, for its count of pixels, no colour written;
	   weather_particles_set_shader: the weather's points with their bitmap */
	[P_WATER_SEEN] = {0x11101, 0, 0, 0, 0, {0xc4200000}, {0xc0}, {0xd4301010}, {0xc0}},
	[P_WEATHER] = {0x11101, 0x8000, 0, 0xc200000, 0x1c80, {0xc4cb0000}, {0xc0}, {0xd4db1010}, {0xc0}},
	/* and the weather as plain lines */
	[P_WEATHER_LINES] = {0x11101, 0, 0, 0xc200000, 0x1c80, {0xc4200000}, {0xc0}, {0xd4301010}, {0xc0}},
	/* lens_flare_draw_glow: the rays of a light the player looks towards: the
	   alpha cleared around it, then written where the light is seen; that
	   and a round mask into two small targets (lens_flare_capture_mask), blurred
	   there (lens_flare_blur_mask), and added to the picture in sixteen sizes */
	[P_RAY_CLEAR] = {0x1, 0, 0, 0, 0x1100},
	[P_RAY_SEEN] = {0x1, 0x1, 0, 0x1c, 0x1c00, {0}, {0}, {0x18200000}, {0x200c0}},
	[P_RAY_SHAPE] = {0x1, 0x21, 0, 0x18, 0x1c00, {0}, {0}, {0x19110000}, {0x100c0}},
	[P_RAY_SPREAD] = {0x2, 0x8421, 0, 0xc, 0, {0xaa00ba0, 0x1c110c11}, {0xc00, 0xc00}, {0x8a009a0}, {0xc00}},
	[P_RAY] = {0x2, 0x1, 0, 0xc080000, 0x1400, {0, 0x3c011c02}, {0, 0xc00}, {0x48200000}, {0xc0}},
	/* simple_shadow_begin: the round shadow on the ground, which darkens what lies behind it */
	[P_SHADE] = {0x11001, 0x1, 0, 0, 0x1c00, {0}, {0}, {0x18140000}, {0xc0}},
};

/* ---- the passes ---- */

#define S_LINEAR(kind) {{kind, OWN_LINEAR | D3DTADDRESS_CLAMP}}
#define S_NEAREST(kind) {{kind, D3DTADDRESS_CLAMP}}
#define S_WRAPPED(kind) {{kind, OWN_LINEAR | D3DTADDRESS_WRAP}}
#define S_FOUR(kind) {{kind, OWN_LINEAR | D3DTADDRESS_CLAMP}, {kind, OWN_LINEAR | D3DTADDRESS_CLAMP}, \
	{kind, OWN_LINEAR | D3DTADDRESS_CLAMP}, {kind, OWN_LINEAR | D3DTADDRESS_CLAMP}}
#define S_FOUR_WRAPPED(kind) {{kind, OWN_LINEAR | D3DTADDRESS_WRAP}, {kind, OWN_LINEAR | D3DTADDRESS_WRAP}, \
	{kind, OWN_LINEAR | D3DTADDRESS_WRAP}, {kind, OWN_LINEAR | D3DTADDRESS_WRAP}}
/* a bitmap in the last of the four stages alone, by what it does past its edges */
#define S_FOURTH(address) {{OWN_NONE, 0}, {OWN_NONE, 0}, {OWN_NONE, 0}, {OWN_BITMAP, OWN_LINEAR | address}}
#define S_FOG_READS {OWN_SURFACE, D3DTADDRESS_CLAMP}, {OWN_NONE, 0}, \
	{OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_CLAMP}
#define S_FOG_TABLE {S_FOG_READS}
#define S_FOG_TABLES {S_FOG_READS, {OWN_SURFACE, OWN_LINEAR | D3DTADDRESS_CLAMP}}

/* B_OVER multiplies the source by its alpha. B_LAID takes the source
   as it is. Both multiply the destination by one minus the source alpha.
   B_ADDED adds both colours. B_FOG uses the constant blend colour
   as the source factor. */
#define B_OVER D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, D3DBLENDOP_ADD
#define B_LAID D3DBLEND_ONE, D3DBLEND_INVSRCALPHA, D3DBLENDOP_ADD
#define B_ADDED D3DBLEND_ONE, D3DBLEND_ONE, D3DBLENDOP_ADD
#define B_FOG D3DBLEND_CONSTANTCOLOR, D3DBLEND_INVSRCALPHA, D3DBLENDOP_ADD
#define B_GLOW PORT_BLEND_INV_DEST_COLOR, D3DBLEND_ONE, D3DBLENDOP_ADD
#define B_ALPHA_ADD D3DBLEND_SRCALPHA, D3DBLEND_ONE, D3DBLENDOP_ADD
#define B_MULTIPLY PORT_BLEND_DEST_COLOR, PORT_BLEND_ZERO, D3DBLENDOP_ADD
#define B_DOUBLE_MULTIPLY PORT_BLEND_DEST_COLOR, PORT_BLEND_SRC_COLOR, D3DBLENDOP_ADD
#define B_CONSTANT_ALPHA D3DBLEND_CONSTANTALPHA, D3DBLEND_INVCONSTANTALPHA, D3DBLENDOP_ADD
#define B_ADD_CONSTANT D3DBLEND_ONE, D3DBLEND_CONSTANTCOLOR, D3DBLENDOP_ADD
#define B_FLASH(op) PORT_BLEND_INV_DEST_COLOR, PORT_BLEND_INV_CONSTANT_COLOR, op
#define B_NONE 0, 0, 0
/* the depth test on w: the pixel at or before what is there, behind it, or
   anywhere; no pass here writes the depth */
#define Z_BEFORE D3DZB_USEW, (D3DCMP_LESSEQUAL & 0xff)
#define Z_BEHIND D3DZB_USEW, (D3DCMP_GREATER & 0xff)
#define Z_ALWAYS D3DZB_USEW, (D3DCMP_ALWAYS & 0xff)

#define WEATHER_STATES(mask) {mask, B_OVER, Z_BEFORE, 0, D3DCMP_GREATEREQUAL & 0xff}

static struct port_own_row const port_own_rows[] = {
	/* the films, the menus and the loading screen */
	{P_PICTURE, PORT_OWN_MENUS, 0, {OWN_RGB, B_LAID}, S_LINEAR(OWN_WORDS)},
	{P_PICTURE, PORT_OWN_MENUS, 0, {OWN_RGB, B_OVER}, S_LINEAR(OWN_WORDS_FOUR)},
	{P_PICTURE, PORT_OWN_MENUS, 0, {OWN_RGB, B_OVER}, S_LINEAR(OWN_WORDS_POWERS)},
	{P_PICTURE, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_OVER}, S_LINEAR(OWN_BITMAP)},
	{P_PICTURE, PORT_OWN_MENUS, 0, {OWN_RGB, B_OVER}, S_LINEAR(OWN_WORDS)},
	{P_FLASH, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_LAID}},
	/* the glow, the blur and the copies between them */
	{P_GATHER_SHIFT, PORT_OWN_ALWAYS, 0, {OWN_RGBA, B_NONE}, S_FOUR(OWN_SURFACE)},
	{P_GATHER_HALF, PORT_OWN_ALWAYS, 0, {OWN_RGBA, B_NONE}, S_FOUR(OWN_SURFACE)},
	{P_GATHER_WEIGHTED, PORT_OWN_ALWAYS, 0, {OWN_RGBA, B_NONE}, S_FOUR(OWN_SURFACE)},
	{P_SPREAD, PORT_OWN_ALWAYS, 0, {OWN_RGBA, B_GLOW}, S_LINEAR(OWN_SURFACE)},
	{P_GATHER, PORT_OWN_ALWAYS, 0, {OWN_RGBA, B_NONE}, S_FOUR(OWN_SURFACE)},
	{P_GATHER, PORT_OWN_ALWAYS, 0, {OWN_RGBA, B_NONE}, S_FOUR(OWN_SURFACE_POWERS)},
	{P_GATHER_SHIFT, PORT_OWN_MENUS, 0, {OWN_RGBA, B_NONE}, S_FOUR(OWN_WORDS)},
	{P_GATHER, PORT_OWN_LEVELS, 0, {OWN_RGBA, B_NONE}, S_FOUR(OWN_WORDS_POWERS)},
	{P_COPY, PORT_OWN_ALWAYS, 1, {OWN_RGBA, B_NONE}, S_NEAREST(OWN_SURFACE)},
	{P_COPY, PORT_OWN_ALWAYS, 1, {OWN_RGBA, B_NONE}, S_LINEAR(OWN_SURFACE)},
	{P_COPY, PORT_OWN_ALWAYS, 1, {OWN_RGBA, B_CONSTANT_ALPHA}, S_LINEAR(OWN_SURFACE)},
	{P_COPY, PORT_OWN_LEVELS, 1, {OWN_RGBA, B_LAID}, S_NEAREST(OWN_SURFACE)},
	{P_NEAR, PORT_OWN_LEVELS, 1, {OWN_ALPHA, B_NONE, Z_BEHIND}},
	{P_COPY_ALL, PORT_OWN_ALWAYS, 1, {OWN_RGBA, B_NONE}, S_LINEAR(OWN_SURFACE)},
	{P_GATHER_FOUR, PORT_OWN_LEVELS, 1, {OWN_RGBA, B_NONE}, S_FOUR(OWN_SURFACE)},
	{P_GATHER_SHIFT_ALPHA, PORT_OWN_LEVELS, 0, {OWN_RGBA, B_NONE}, S_FOUR(OWN_SURFACE)},
	{P_SPREAD_ALPHA, PORT_OWN_LEVELS, 0, {OWN_RGBA, B_GLOW}, S_LINEAR(OWN_SURFACE)},
	{P_GATHER_WEIGHTED_HALF, PORT_OWN_LEVELS, 1, {OWN_RGBA, B_NONE}, S_FOUR(OWN_SURFACE)},
	/* the fog */
	{P_MASKS_THREE, PORT_OWN_ALWAYS, 0, {OWN_RGBA, B_NONE}, S_FOUR_WRAPPED(OWN_BITMAP)},
	{P_FOG_FLAT, PORT_OWN_ALWAYS, 0, {OWN_RGBA, B_FOG, Z_BEFORE}},
	{P_FOG_TABLES, PORT_OWN_ALWAYS, 0, {OWN_RGBA, B_FOG}, S_FOG_TABLES},
	{P_FOG_TABLE, PORT_OWN_ALWAYS, 0, {OWN_RGBA, B_FOG}, S_FOG_TABLE},
	{P_FOG_TABLE, PORT_OWN_ALWAYS, 1, {OWN_RGBA, B_FOG, Z_BEFORE}, S_FOG_TABLE},
	/* (fog_layers_begin skips the far depth where the fog does not cover the sky) */
	{P_FOG_TABLE, PORT_OWN_ALWAYS, 1, {OWN_RGBA, B_FOG, Z_BEHIND}, S_FOG_TABLE},
	{P_FOG_TABLES, PORT_OWN_ALWAYS, 1, {OWN_RGBA, B_FOG, Z_BEHIND}, S_FOG_TABLES},
	{P_MASKS_FOUR, PORT_OWN_LEVELS, 0, {OWN_RGBA, B_NONE}, S_FOUR_WRAPPED(OWN_BITMAP)},
	{P_FOG_COVERAGE, PORT_OWN_LEVELS, 1, {OWN_RGBA, B_FOG}, S_NEAREST(OWN_SURFACE)},
	{P_FOG_TABLES_SAVED, PORT_OWN_LEVELS, 1, {OWN_BLUE, B_NONE}, S_FOG_TABLES},
	/* the sprites, the lights, the motion sensor, the marks on surfaces, the water, the weather */
	{P_SPRITE, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_LAID, Z_BEFORE}, S_WRAPPED(OWN_BITMAP), 1},
	{P_NOTHING, PORT_OWN_LEVELS, 0, {0, B_NONE, Z_BEFORE}},
	{P_FLARE, PORT_OWN_LEVELS, 0, {OWN_RGB, B_ALPHA_ADD}, S_WRAPPED(OWN_BITMAP)},
	{P_FLARE, PORT_OWN_LEVELS, 1, {OWN_RGB, B_ALPHA_ADD, Z_BEFORE}, S_WRAPPED(OWN_BITMAP)},
	{P_SENSOR_PULSE, PORT_OWN_LEVELS, 0, {OWN_RGB, D3DBLEND_ONE, D3DBLEND_SRCALPHA, D3DBLENDOP_ADD},
		{{OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_BORDER | OWN_PULSE_BORDER}}},
	{P_SENSOR_MASK, PORT_OWN_LEVELS, 0, {OWN_RGB, PORT_BLEND_ZERO, D3DBLEND_SRCALPHA, D3DBLENDOP_ADD},
		{{OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_BORDER | OWN_PULSE_BORDER}}},
	{P_SENSOR_BLIPS, PORT_OWN_LEVELS, 0, {OWN_RGB, B_ADDED}, {{OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_BORDER}}},
	{P_SENSOR, PORT_OWN_LEVELS, 0, {OWN_RGB, B_LAID, Z_ALWAYS}, S_LINEAR(OWN_SURFACE_SWIZZLED)},
	{P_SENSOR, PORT_OWN_LEVELS, 0, {OWN_RGB, B_LAID}, S_LINEAR(OWN_SURFACE_SWIZZLED)},
	{P_PLAIN, PORT_OWN_LEVELS, 0, {OWN_RGB, B_OVER}},
	{P_DECAL, PORT_OWN_LEVELS, 1, {OWN_RGB, B_LAID, Z_BEFORE}, S_LINEAR(OWN_BITMAP), 1},
	{P_DECAL_BRIGHTER, PORT_OWN_LEVELS, 0, {OWN_RGB, D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_MAX, Z_BEFORE},
		S_LINEAR(OWN_BITMAP), 1},
	{P_DECAL_TIMES, PORT_OWN_LEVELS, 0, {OWN_RGB, B_MULTIPLY, Z_BEFORE}, S_LINEAR(OWN_BITMAP), 1},
	{P_DECAL_DOUBLED, PORT_OWN_LEVELS, 0, {OWN_RGB, B_DOUBLE_MULTIPLY, Z_BEFORE}, S_LINEAR(OWN_BITMAP), 1},
	{P_DECAL_INVERSE, PORT_OWN_LEVELS, 0, {OWN_RGB, B_LAID, Z_BEFORE}, S_LINEAR(OWN_BITMAP), 1},
	{P_WATER_SEEN, PORT_OWN_LEVELS, 1, {0, B_NONE, Z_BEFORE, 1}},
	/* (weather_particles_render sets neither the channels it writes nor what its bitmap does past its edges: both are
	   what the draw before it left, so each of the six ways is listed, and both of the weather drawn as lines) */
	{P_WEATHER, PORT_OWN_LEVELS, 1, WEATHER_STATES(OWN_RGB), S_FOURTH(D3DTADDRESS_WRAP)},
	{P_WEATHER, PORT_OWN_LEVELS, 1, WEATHER_STATES(OWN_RGB), S_FOURTH(D3DTADDRESS_CLAMP)},
	{P_WEATHER, PORT_OWN_LEVELS, 1, WEATHER_STATES(OWN_RGB), S_FOURTH(D3DTADDRESS_BORDER)},
	{P_WEATHER, PORT_OWN_LEVELS, 1, WEATHER_STATES(OWN_RGBA), S_FOURTH(D3DTADDRESS_WRAP)},
	{P_WEATHER, PORT_OWN_LEVELS, 1, WEATHER_STATES(OWN_RGBA), S_FOURTH(D3DTADDRESS_CLAMP)},
	{P_WEATHER, PORT_OWN_LEVELS, 1, WEATHER_STATES(OWN_RGBA), S_FOURTH(D3DTADDRESS_BORDER)},
	{P_WEATHER_LINES, PORT_OWN_LEVELS, 1, WEATHER_STATES(OWN_RGB)},
	{P_WEATHER_LINES, PORT_OWN_LEVELS, 1, WEATHER_STATES(OWN_RGBA)},
	{P_RAY_CLEAR, PORT_OWN_LEVELS, 1, {OWN_ALPHA, B_NONE}},
	{P_RAY_SEEN, PORT_OWN_LEVELS, 1, {OWN_ALPHA, B_NONE, Z_BEFORE}, S_LINEAR(OWN_BITMAP)},
	{P_RAY_SHAPE, PORT_OWN_LEVELS, 1, {OWN_RGBA, B_NONE},
		{{OWN_SURFACE, OWN_LINEAR | D3DTADDRESS_CLAMP}, {OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_CLAMP}}},
	{P_RAY_SPREAD, PORT_OWN_LEVELS, 1, {OWN_RGB, PORT_BLEND_DEST_ALPHA, PORT_BLEND_ZERO, D3DBLENDOP_ADD},
		{{OWN_SURFACE_SWIZZLED, OWN_LINEAR | D3DTADDRESS_BORDER}, {OWN_SURFACE_SWIZZLED, OWN_LINEAR | D3DTADDRESS_BORDER},
		{OWN_SURFACE_SWIZZLED, OWN_LINEAR | D3DTADDRESS_BORDER}, {OWN_SURFACE_SWIZZLED, OWN_LINEAR | D3DTADDRESS_BORDER}}},
	{P_RAY, PORT_OWN_LEVELS, 1, {OWN_RGB, B_ALPHA_ADD}, S_LINEAR(OWN_SURFACE_SWIZZLED)},
	{P_SHADE, PORT_OWN_LEVELS, 1, {OWN_RGBA, PORT_BLEND_ZERO, D3DBLEND_INVSRCALPHA, D3DBLENDOP_ADD, Z_BEFORE},
		S_LINEAR(OWN_BITMAP)},
	{P_FLASH, PORT_OWN_LEVELS, 1, {OWN_RGB, D3DBLEND_ONE, D3DBLEND_ONE, PORT_BLEND_OP_REVERSE_SUBTRACT}},
	{P_FLASH_BRIGHTER, PORT_OWN_LEVELS, 1, {OWN_RGB, B_FLASH(PORT_BLEND_OP_MAX)}},
	{P_FLASH_DARKER, PORT_OWN_LEVELS, 1, {OWN_RGB, B_FLASH(PORT_BLEND_OP_MIN)}},
	{P_FLASH_INVERSE, PORT_OWN_LEVELS, 1, {OWN_RGB, B_FLASH(D3DBLENDOP_ADD)}},
	{P_FLASH_TINT, PORT_OWN_LEVELS, 1, {OWN_RGB, D3DBLEND_ONE, PORT_BLEND_INV_CONSTANT_COLOR, D3DBLENDOP_ADD}},
	{P_LAST_FRAME, PORT_OWN_LEVELS, 1, {OWN_RGBA, B_LAID}, S_NEAREST(OWN_SURFACE)},
	/* (the marker over a teammate's head, hud_draw_teammate_marker) */
	{P_PICTURE, PORT_OWN_LEVELS, 1, {OWN_RGB, B_LAID}, S_LINEAR(OWN_BITMAP)},
	/* the screen transition, which the menus' own level draws too */
	{P_TRANSITION, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_LAID}, S_WRAPPED(OWN_BITMAP)},
	{P_TRANSITION_TWO, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_LAID},
		{{OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_CLAMP}, {OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_CLAMP}}},
	{P_TRANSITION_INVERSE, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_MULTIPLY}, S_WRAPPED(OWN_BITMAP)},
	{P_TINTED, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_ADD_CONSTANT}, S_NEAREST(OWN_SURFACE)},
	{P_COPY_COLOR, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_NONE}, S_NEAREST(OWN_SURFACE)},
	{P_GATHER_COLOR, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_ADD_CONSTANT}, S_FOUR(OWN_SURFACE)},
	{P_TRANSITION_SIMPLE, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_LAID}, S_WRAPPED(OWN_BITMAP)},
	{P_TRANSITION_STRIPS, PORT_OWN_ALWAYS, 0, {OWN_RGB, B_LAID}, S_WRAPPED(OWN_BITMAP)},
	{P_TRANSITION_KEPT, PORT_OWN_LEVELS, 1, {OWN_RGB, B_LAID}, S_WRAPPED(OWN_BITMAP)},
	{P_TRANSITION_BLEND, PORT_OWN_LEVELS, 1, {OWN_RGB, D3DBLEND_ONE, D3DBLEND_INVSRCALPHA, OWN_TRANSITION_OP},
		S_WRAPPED(OWN_BITMAP)},
	{P_TINTED, PORT_OWN_LEVELS, 1, {OWN_RGB, B_NONE}, S_NEAREST(OWN_SURFACE)},
	{P_TINTED_PUSHED, PORT_OWN_LEVELS, 1, {OWN_RGB, B_ADD_CONSTANT},
		{{OWN_SURFACE, D3DTADDRESS_CLAMP}, {OWN_NONE, 0}, {OWN_SURFACE, OWN_LINEAR | D3DTADDRESS_CLAMP}}},
	{P_COPY_COLOR, PORT_OWN_LEVELS, 1, {OWN_RGB, B_NONE}, S_LINEAR(OWN_SURFACE)},
};

#define OWN_ROWS (sizeof(port_own_rows) / sizeof(port_own_rows[0]))

/* ---- the depth ramps ---- */

/* depth_ramp_set_pixel_shader turns the depth into a ramp between two
   distances, by doubling it as often as the ramp is steep: a program for each
   number of doublings, and for each of the four things that use it. Two of
   them have another form for a ramp close to the eye */
enum
{
	RAMP_AIR,                            /* the air's fog, at most 6 doublings */
	RAMP_PATCHES,                        /* the fog that lies in patches, at most 7 */
	RAMP_WEATHER,                        /* the weather's drifting layers (weather_layer_draw), at most 7 */
	RAMP_SPRITES,                        /* sprites fading near the surface behind them (sprite_strip_draw), at most 9 */
	RAMPS
};

struct port_own_ramp
{
	unsigned char use, near_form;
	unsigned char saved;                 /* the patches' coverage saved for later (P_FOG_TABLES_SAVED) */
	unsigned char doublings;
	unsigned char depth;                 /* the depth test, off where the ramp starts at or before the near plane */
};

/* The ramps the function can come to, each with the depth test and without. A ramp as long as the view is deep needs
   no doubling. The near form stretches the range by 256. Its table starts at one doubling, though a range
   that spans zero to one after scaling and rounding needs none. */
static struct port_own_ramps
{
	unsigned char use, near_form, saved;
	unsigned char fewest, most;          /* doublings */
	unsigned char usual;                 /* the number most maps have, with the depth test (0 none) */
} const port_own_ramps[] = {
	{RAMP_AIR, 0, 0, 0, 6, 5},
	{RAMP_PATCHES, 0, 0, 0, 7}, {RAMP_PATCHES, 1, 0, 1, 7},
	/* The table assumes that a sprite's unscaled fade range spans less than a sixteenth of the far distance. */
	{RAMP_SPRITES, 0, 0, 5, 9}, {RAMP_SPRITES, 1, 0, 1, 9},
	{RAMP_WEATHER, 0, 0, 0, 7},
	{RAMP_PATCHES, 0, 1, 0, 7}, {RAMP_PATCHES, 1, 1, 1, 7}
};

#define OWN_RAMP_ROWS (sizeof(port_own_ramps) / sizeof(port_own_ramps[0]))

/* Returns the output word that doubles the ramp zero, one or two times at this stage.
   FROM counts the doublings already accounted for elsewhere, including the one reserved
   for the final stage. The output doubles once for FROM + 1 doublings and twice for
   more (the game's filter_output_shift). */
static DWORD port_own_shift(int doublings, int from)
{
	return (doublings > from + 1 ? 0x20000u : doublings > from ? 0x10000u : 0) | 0xd00u;
}

/* Returns the input word of stage 4, the first stage that doubles the ramp. Above three doublings
   the word adds the ramp's alpha to itself, because the output shift alone cannot double it enough. */
static DWORD port_own_first_input(int doublings)
{
	return 0x1d201d00 | (doublings > 3 ? 0x20 : 0);
}

/* Returns the output word of the stage that ends the ramp. One doubling is reserved for that stage
   in any ramp that needs one. */
static DWORD port_own_final_output(int doublings)
{
	return doublings > 0 ? 0x10d00 : 0xd00;
}

/* Set up stages 0 to 3 to reconstruct depth from its bytes and subtract the ramp's start.
   The near form changes the inputs. Air and sprites also set stage 0's alpha operation. */
static void port_own_start_ramp(struct port_own_ramp const *r, struct port_own_program *p)
{
	/* In an alpha input, bit 4 selects alpha. The unmarked V0 and V1 inputs read blue. */
	enum { T0_ALPHA = PORT_REG_T0 | 0x10 };
	DWORD const input = r->near_form ? PORT_REG_V1 : PORT_REG_V0;
	memset(p, 0, sizeof(*p));
	p->count = 0x11108;
	p->modes = r->use == RAMP_AIR ? 0x1 : r->use == RAMP_WEATHER ? 0x8421 : 0x21;
	p->color_in[0] = 0x8010802;
	p->color_out[0] = 0x3045;
	p->color_in[1] = PS_COMBINERINPUTS(input, 0x20, 0x11, 0x40);
	p->color_out[1] = 0xc00;
	p->alpha_in[1] = PS_COMBINERINPUTS(input, 0x20, 0x91, 0x40);
	p->alpha_out[1] = 0xc00;
	p->color_in[2] = 0x2020;
	p->color_out[2] = 0x4d00;
	p->alpha_in[2] = PS_COMBINERINPUTS(r->near_form ? PORT_REG_V0 : T0_ALPHA, 0x20, 0x11, 0x40);
	p->alpha_out[2] = 0xd00;
	p->color_in[3] = 0xcc202d20;
	p->color_out[3] = 0xc00;
	p->alpha_in[3] = 0xdd202df1;
	p->alpha_out[3] = 0xd00;
}

/* Apply the ramp's doublings and mix in the air's fog colour. */
static void port_own_finish_air_ramp(struct port_own_ramp const *r, struct port_own_program *p)
{
	p->alpha_in[0] = 0x8200000;
	p->alpha_out[0] = 0x40;
	p->alpha_in[4] = port_own_first_input(r->doublings);
	p->alpha_out[4] = port_own_shift(r->doublings, 1);
	p->alpha_in[5] = 0x1d201220;
	p->alpha_out[5] = port_own_shift(r->doublings, 4);
	p->color_in[6] = 0x1341134;
	p->color_out[6] = 0x45;
	p->alpha_in[6] = 0x1d120c02;
	p->alpha_out[6] = port_own_final_output(r->doublings);
	p->alpha_in[7] = 0x11141d05;
	p->alpha_out[7] = 0xc00;
	p->abcd = 0x114000f;
	p->efg = 0x1d041c00;
}

/* Apply the ramp's doublings while combining the three weather textures. */
static void port_own_finish_weather_ramp(struct port_own_ramp const *r, struct port_own_program *p)
{
	p->color_in[4] = PS_COMBINERINPUTS(0x19, 0x01, 0x1a, 0x02);
	p->color_out[4] = 0x3045;
	p->alpha_in[4] = port_own_first_input(r->doublings);
	p->alpha_out[4] = port_own_shift(r->doublings, 1);
	p->color_in[5] = PS_COMBINERINPUTS(0x24, 0x25, 0x1b, 0x01);
	p->color_out[5] = 0x1045;
	p->alpha_in[5] = 0x1d201d00 | (r->doublings > 6 ? 0x20 : 0);
	p->alpha_out[5] = port_own_shift(r->doublings, 4);
	p->color_in[6] = 0x4250000;
	p->color_out[6] = 0xd0;
	p->alpha_in[6] = 0x1d120c02;
	p->alpha_out[6] = port_own_final_output(r->doublings);
	p->alpha_in[7] = 0x1d2d0000;
	p->alpha_out[7] = 0xd0;
	p->abcd = 0x1d010000;
	p->efg = 0x1d00;
}

/* Set stage 5's alpha for sprites and patches, adding a doubling above six. */
static inline __attribute__((always_inline)) void port_own_ramp_alpha(struct port_own_program *p, int doublings)
{
	p->alpha_in[5] = 0xd200d00 | (doublings > 6 ? 0x20 : 0);
	p->alpha_out[5] = port_own_shift(doublings, 4);
}

/* Apply the ramp's doublings and fade the sprite near the surface behind it. */
static void port_own_finish_sprite_ramp(struct port_own_ramp const *r, struct port_own_program *p)
{
	p->alpha_in[0] = 0x19140000;
	p->alpha_out[0] = 0x90;
	p->color_in[4] = port_own_first_input(r->doublings);
	p->color_out[4] = port_own_shift(r->doublings, 1);
	p->alpha_in[4] = 0xdd201120;
	p->alpha_out[4] = 0xc00;
	p->color_in[5] = 0x2020;
	p->color_out[5] = 0x4400;
	port_own_ramp_alpha(p, r->doublings);
	p->color_in[6] = 0x1d201220;
	p->color_out[6] = port_own_shift(r->doublings, 7);
	p->alpha_in[6] = 0x18201120;
	p->alpha_out[6] = 0xc00;
	p->color_in[7] = PS_COMBINERINPUTS(0, 0, r->near_form ? 0x20 : 0, 0x20);
	p->color_out[7] = 0x4500;
	p->alpha_in[7] = 0xd120c02;
	p->alpha_out[7] = port_own_final_output(r->doublings);
	p->abcd = 0x41d1105;
	p->efg = 25u << 8;
}

/* Apply the ramp's doublings and combine the result with the fog patches. */
static void port_own_finish_patch_ramp(struct port_own_ramp const *r, struct port_own_program *p)
{
	p->color_in[4] = port_own_first_input(r->doublings);
	p->color_out[4] = port_own_shift(r->doublings, 1);
	p->alpha_in[4] = 0x18011120;
	p->alpha_out[4] = 0xc00;
	p->color_in[5] = 0x39111912;
	p->color_out[5] = 0xd00;
	port_own_ramp_alpha(p, r->doublings);
	p->alpha_in[6] = 0x1d120c02;
	p->alpha_out[6] = port_own_final_output(r->doublings);
	p->alpha_in[7] = 0x1d0d0d20;
	p->alpha_out[7] = 0x4d00;
	p->abcd = r->saved ? 0x1d : 0x1d010000;
	p->efg = r->saved ? 0 : 0x1d00;
}

/* Build the depth ramp program for one pass as depth_ramp_set_pixel_shader does. */
static void port_own_ramp_program(struct port_own_ramp const *r, struct port_own_program *p)
{
	port_own_start_ramp(r, p);
	if (r->use == RAMP_AIR)
	{
		port_own_finish_air_ramp(r, p);
		return;
	}
	if (r->use == RAMP_WEATHER)
	{
		port_own_finish_weather_ramp(r, p);
		return;
	}
	if (r->use == RAMP_SPRITES)
	{
		port_own_finish_sprite_ramp(r, p);
		return;
	}
	port_own_finish_patch_ramp(r, p);
}

/* ---- the states ---- */

/* The bitmap formats that shapes tell apart. A stage gets the header of a
   small stand-in for the game's picture. A shape depends on whether the
   picture is linear, whether its sides are powers of two and the divisor of
   each channel, such as 255 for eight bits or 15 for four (port_level_format
   in graphics_level_tables.c). So a bitmap in any format counts as one of
   OWN_FORMATS. */
#define OWN_FORMATS 4
/* (8-8-8-8, which the compressed blocks count as too, 5-6-5, 4-4-4-4, 1-5-5-5) */
static unsigned char const port_own_formats[OWN_FORMATS] = {0x06, 0x05, 0x04, 0x02};

/* Bind a representative texture for this stage, leaving unused stages empty. */
static void port_own_bind_texture(struct D3DBaseTexture *headers, int stage, int kind, int format)
{
	DWORD word = 0, size = 0;
	if (kind == OWN_SURFACE_SWIZZLED || kind == OWN_BITMAP)
		port_level_header_swizzled(kind == OWN_BITMAP ? port_own_formats[format] : 0x06, 0, 1, &word, &size);
	else if (kind != OWN_NONE)
	{
		int powers = kind == OWN_WORDS_POWERS || kind == OWN_WORDS_FOUR || kind == OWN_SURFACE_POWERS;
		port_level_header_linear(kind == OWN_WORDS_FOUR ? 0x1d : 0x12, powers, &word, &size);
	}
	port_level_bind_texture(headers, stage, word, size);
}

/* the device's states, program and textures set for one pass; HEADERS are the textures */
static void port_own_set(struct port_own_program const *p, struct port_own_states const *states,
	struct port_own_stage const stages[PORT_TEXTURE_STAGES], int format, struct D3DBaseTexture *headers)
{
	D3DPIXELSHADERDEF *program = &port_graphics.pixel_shader_program;
	int i;
	D3D__RenderState[D3DRS_COLORWRITEENABLE] = states->write;
	D3D__RenderState[D3DRS_ALPHABLENDENABLE] = states->operation != 0;
	D3D__RenderState[D3DRS_SRCBLEND] = states->source;
	D3D__RenderState[D3DRS_DESTBLEND] = states->destination;
	D3D__RenderState[D3DRS_BLENDOP] = states->operation ? states->operation : D3DBLENDOP_ADD;
	D3D__RenderState[D3DRS_ZENABLE] = states->depth;
	D3D__RenderState[D3DRS_ZFUNC] = states->depth ? 0x200u | states->compare : D3DCMP_ALWAYS;
	D3D__RenderState[D3DRS_ZWRITEENABLE] = 0;
	D3D__RenderState[D3DRS_SOLIDOFFSETENABLE] = 0;
	D3D__RenderState[D3DRS_FOGENABLE] = 0;
	D3D__RenderState[D3DRS_STIPPLEENABLE] = 0;
	D3D__RenderState[D3DRS_ALPHATESTENABLE] = states->alpha != 0;
	D3D__RenderState[D3DRS_ALPHAFUNC] = 0x200u | states->alpha;
	D3D__RenderState[D3DRS_STENCILENABLE] = states->stencil;
	if (states->stencil)
	{
		/* written wherever the depth test passes */
		D3D__RenderState[D3DRS_STENCILFAIL] = D3DSTENCILOP_REPLACE;
		D3D__RenderState[D3DRS_STENCILZFAIL] = D3DSTENCILOP_KEEP;
		D3D__RenderState[D3DRS_STENCILPASS] = D3DSTENCILOP_REPLACE;
		D3D__RenderState[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
		D3D__RenderState[D3DRS_STENCILMASK] = 255;
		D3D__RenderState[D3DRS_STENCILWRITEMASK] = 255;
	}
	memset(program, 0, sizeof(*program));
	program->PSCombinerCount = p->count;
	program->PSTextureModes = p->modes;
	program->PSDotMapping = p->dot;
	program->PSFinalCombinerInputsABCD = p->abcd;
	program->PSFinalCombinerInputsEFG = p->efg;
	memcpy(program->PSRGBInputs, p->color_in, sizeof(p->color_in));
	memcpy(program->PSRGBOutputs, p->color_out, sizeof(p->color_out));
	memcpy(program->PSAlphaInputs, p->alpha_in, sizeof(p->alpha_in));
	memcpy(program->PSAlphaOutputs, p->alpha_out, sizeof(p->alpha_out));
	port_graphics.has_pixel_shader_program = 1;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		DWORD *s = D3D__TextureState[i], mode = stages[i].how & 15;
		DWORD filter = stages[i].how & OWN_LINEAR ? D3DTEXF_LINEAR : D3DTEXF_POINT;
		port_own_bind_texture(headers, i, stages[i].kind, format);
		s[D3DTSS_ALPHAKILL] = 0;
		s[D3DTSS_COLORSIGN] = 0;
		if (stages[i].kind == OWN_NONE)
			continue;
		s[D3DTSS_ADDRESSU] = s[D3DTSS_ADDRESSV] = s[D3DTSS_ADDRESSW] = mode;
		s[D3DTSS_MAGFILTER] = s[D3DTSS_MINFILTER] = filter;
		s[D3DTSS_MIPFILTER] = D3DTEXF_NONE;
		s[D3DTSS_MIPMAPLODBIAS] = 0;
		s[D3DTSS_MAXMIPLEVEL] = 0;
		s[D3DTSS_BORDERCOLOR] = stages[i].how & OWN_PULSE_BORDER ? OWN_PULSE_BORDER_COLOR : 0;
	}
}

/* ---- the call ---- */

/* One pass: a row and which of the bitmap formats, or a ramp where row is NULL. */
struct port_own_pass
{
	struct port_own_row const *row;
	struct port_own_ramp ramp;
	int format, rank;
};

/* Puts ramp number I of RAMPS into PASS: two for each number of doublings, with the depth test and without.
   Returns how many RAMPS has. An I past them leaves PASS alone. */
static size_t port_own_ramp_at(struct port_own_ramps const *ramps, size_t i, struct port_own_pass *pass)
{
	size_t const count = 2 * (size_t)(ramps->most - ramps->fewest + 1);
	if (i < count)
	{
		struct port_own_ramp const ramp = {ramps->use, ramps->near_form, ramps->saved,
			(unsigned char)(ramps->fewest + i / 2), !(i & 1)};
		pass->ramp = ramp;
		pass->rank = !(ramps->usual && ramp.doublings == ramps->usual && ramp.depth);
	}
	return count;
}

/* Finds pass number I. Returns 0 past the last pass. The rows come first, then the ramps. The remaining formats
   for rows marked FORMATS come last and have rank 1. */
static int port_own_pass_at(size_t i, struct port_own_pass *pass)
{
	size_t k;
	memset(pass, 0, sizeof(*pass));
	if (i < OWN_ROWS)
	{
		pass->row = &port_own_rows[i];
		pass->rank = pass->row->rank;
		return 1;
	}
	i -= OWN_ROWS;
	for (k = 0; k < OWN_RAMP_ROWS; k++)
	{
		size_t const count = port_own_ramp_at(&port_own_ramps[k], i, pass);
		if (i < count)
			return 1;
		i -= count;
	}
	for (k = 0; k < OWN_ROWS; k++)
		if (port_own_rows[k].formats)
		{
			if (i < OWN_FORMATS - 1)
			{
				pass->row = &port_own_rows[k];
				pass->format = (int)i + 1;
				pass->rank = 1;
				return 1;
			}
			i -= OWN_FORMATS - 1;
		}
	return 0;
}

/* how many passes of at most this rank there are */
int port_own_count(int most_rank)
{
	struct port_own_pass pass;
	int count = 0;
	size_t i;
	for (i = 0; port_own_pass_at(i, &pass); i++)
		count += pass.rank <= most_rank;
	return count;
}

/* Record which stages read surfaces and whether every texture is known
   to have just one level. A bitmap's temporary header has one level,
   but the bitmap the game supplies can have more. */
static void port_own_record_stages(struct port_own_stage const *stages, struct port_level_pass *told)
{
	int stage;
	told->one_level = 1;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		if (stages[stage].kind >= OWN_SURFACE && stages[stage].kind <= OWN_SURFACE_SWIZZLED)
			told->surfaces |= 1u << stage;
		if (stages[stage].kind == OWN_BITMAP)
			told->one_level = 0;
	}
}

/* Sets the device's states for a row and says in TOLD what its stages read. */
static void port_own_row_set(struct port_own_row const *row, int format, struct D3DBaseTexture *headers,
	struct port_level_pass *told)
{
	port_own_set(&port_own_programs[row->program], &row->states, row->stages, format, headers);
	port_own_record_stages(row->stages, told);
}

/* Sets the device's program, render states and textures for a depth ramp.
   Records in TOLD which stages read a surface and whether all textures
   are known to have just one level. */
static void port_own_ramp_set(struct port_own_ramp const *ramp, struct D3DBaseTexture *headers, struct port_level_pass *told)
{
	/* (each without the depth test and with it) */
	static struct port_own_states const fog[2] = {{OWN_RGBA, B_FOG}, {OWN_RGBA, B_FOG, Z_BEFORE}};
	static struct port_own_states const saved[2] = {{OWN_BLUE, B_NONE}, {OWN_BLUE, B_NONE, Z_BEFORE}};
	static struct port_own_states const drift[2] = {
		{OWN_RGB, B_LAID, 0, 0, 0, D3DCMP_GREATER & 0xff}, {OWN_RGB, B_LAID, Z_BEFORE, 0, D3DCMP_GREATER & 0xff}};
	static struct port_own_states const sprite[2] = {
		{OWN_RGBA, B_ALPHA_ADD}, {OWN_RGBA, B_ALPHA_ADD, Z_BEFORE}};
	/* the depth on stage 0, then what each use reads beside it */
	static struct port_own_stage const read[RAMPS][PORT_TEXTURE_STAGES] = {
		[RAMP_AIR] = {{OWN_SURFACE, D3DTADDRESS_CLAMP}},
		[RAMP_PATCHES] = {{OWN_SURFACE, D3DTADDRESS_CLAMP}, {OWN_SURFACE, OWN_LINEAR | D3DTADDRESS_CLAMP}},
		[RAMP_WEATHER] = {{OWN_SURFACE, D3DTADDRESS_CLAMP}, {OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_WRAP},
			{OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_WRAP}, {OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_WRAP}},
		[RAMP_SPRITES] = {{OWN_SURFACE, D3DTADDRESS_CLAMP}, {OWN_BITMAP, OWN_LINEAR | D3DTADDRESS_WRAP}}};
	struct port_own_states const *states = ramp->use == RAMP_SPRITES ? sprite : ramp->use == RAMP_WEATHER ? drift :
		ramp->saved ? saved : fog;
	struct port_own_program program;
	port_own_ramp_program(ramp, &program);
	port_own_set(&program, &states[ramp->depth], read[ramp->use], 0, headers);
	port_own_record_stages(read[ramp->use], told);
}

/* Visit the menus, levels or both as selected by WHEN, in increasing
   rank through MOST_RANK. Call PASS with the device set for each pass.
   Return the number of calls, including the one that returns 0 to stop.
   PASS must not call port_own_passes again. */
int port_own_passes(int when, int most_rank, int (*pass)(struct port_level_pass const *, void *), void *context)
{
	static struct D3DBaseTexture headers[PORT_TEXTURE_STAGES];
	static struct port_device_saved saved;
	struct port_own_pass one;
	int count = 0, rank, go_on = 1;
	size_t i;
	port_device_save(&saved);
	for (rank = 0; rank <= most_rank && go_on; rank++)
		for (i = 0; go_on && port_own_pass_at(i, &one); i++)
		{
			struct port_level_pass told;
			/* (the ramps are the levels') */
			if (one.rank != rank || !(when & (one.row ? one.row->when : PORT_OWN_LEVELS)))
				continue;
			memset(&told, 0, sizeof(told));
			told.layer = PORT_LEVEL_OWN;
			told.rank = (unsigned)rank;
			if (one.row)
				port_own_row_set(one.row, one.format, headers, &told);
			else
				port_own_ramp_set(&one.ramp, headers, &told);
			count++;
			go_on = pass(&told, context);
		}
	port_device_restore(&saved);
	return count;
}
