/* port/graphics/graphics_vertex.h: the vertex stage (graphics_program.c) and the vertex streams it is fed
   from (graphics_draw.c). */
#ifndef PORT_GRAPHICS_VERTEX_H
#define PORT_GRAPHICS_VERTEX_H

#include "graphics_core.h"

/* a vertex as the vertex program leaves it: its position output (x and y
   in the window, z in 24-bit depth steps, w), its two colour outputs
   (each part kept within 0 to 1), its four texture coordinate outputs and
   its fog output's first part (the fog factor: 1 leaves the pixel as it
   is; 1 too when the program wrote none) */
struct port_vertex_out
{
	float x, y, z, w;
	float color[4];
	float specular[4];
	float texture[4][4];
	float fog;
	float point_size;            /* a point's size in pixels: the point size output's first part, else 1 */
	/* the back's two colour outputs (7 and 8), each part kept within 0 to
	   1: written only while D3DRS_TWOSIDEDLIGHTING is on (port_two_sided) */
	float back[2][4];
};
/* the game turns it on for the small plants alone (placement_draw_models), whose
   program writes output 7 */
#define port_two_sided() (D3D__RenderState[D3DRS_TWOSIDEDLIGHTING] != 0)
/* the bytes of a vertex a check compares: the back's colours only while
   they are written */
#define port_vertex_out_bytes() (port_two_sided() ? sizeof(struct port_vertex_out) : \
	offsetof(struct port_vertex_out, back))
/* D3DDevice_LoadVertexShaderProgram's words: the program goes into the
   program memory at that address and is the one selected */
void port_program_load(DWORD const *program, DWORD address);
/* D3DDevice_SelectVertexShaderDirect's address */
void port_program_select(DWORD address);
/* whether a program is loaded where the selected one starts */
int port_program_ready(void);
/* vertices run, and operations the stage did not know */
void port_program_counts(unsigned long *runs, unsigned long *faults);
/* one vertex through the selected program, the vertex registers as its
   inputs; 1 when it ran */
int port_program_run(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out *out);
/* whether the selected program writes a constant (then each
   vertex depends on the vertices run before it, and none is run twice
   nor reused) */
int port_program_writes_constants(void);
/* whether the selected program can run four vertices at once (it writes no
   constant and knows all its operations; not with HALO2_PORT_VERTEX_FOUR=0 nor
   the words' interpreter), and n vertices (1 to 4) run so: lane l reads
   inputs[l] and fills outs[l], the lanes past n given lane 0's inputs and a
   place whose result is not used */
int port_program_four_ready(void);
int port_program_run_four(float const (*const inputs[4])[4], struct port_vertex_out *const outs[4], int n);
/* up to PORT_PROGRAM_BLOCK vertices (in groups of four) through the program at
   once, each step taken out once for the block and run on each group in turn,
   every lane the same operations in the same order as the four-lane run (so
   every vertex bit for bit the same): lane l reads inputs[l] and fills outs[l]
   for l below n; the caller fills the lanes from n up to the next multiple of
   four with lane 0's inputs and places whose results are not used.
   port_program_block_lanes: the vertices a stream draw gathers for a block
   (PORT_PROGRAM_BLOCK, or HALO2_PORT_VERTEX_BLOCK's number of them, a multiple
   of four from 4 to PORT_PROGRAM_BLOCK; 0 gives 4); and the blocks run (a block
   of one group counts as one). Blocks of 32 and 64 are slower than 16 */
#define PORT_PROGRAM_BLOCK 16
int port_program_run_block(float const (*const inputs[])[4], struct port_vertex_out *const outs[], int n);
int port_program_block_lanes(void);
unsigned long port_program_block_count(void);
/* a block runs in rows (each part of each register one row of the block's
   groups, each step's operands planned once per program and read where they
   lie): the plans made, one at the first block after a program is loaded or
   another selected */
unsigned long port_program_row_plan_count(void);
/* a block whose input rows the caller fills itself: fill is given the
   caller's own word, the lanes (n rounded up to a multiple of four), the
   input registers the program reads (a bit each) and the rows: part i of
   register r of lane l goes to rows[(4 * r + i) * PORT_PROGRAM_BLOCK + l]
   (graphics_draw.c reads the vertex streams so). Only after
   port_program_four_ready and port_program_rows_ready have said yes; each
   vertex comes out as port_program_run_block gives it for the same
   inputs */
typedef void port_program_fill(void const *what, int lanes, DWORD wanted, float *rows);
int port_program_rows_ready(void);
int port_program_run_filled(port_program_fill *fill, void const *what, struct port_vertex_out *const outs[], int n);
/* the blocks the code gave back for the loops to run again, because a
   product of 0 and an infinity or a NaN may be in them */
unsigned long port_program_code_again_count(void);
/* with HALO2_PORT_VERTEX_PLAN=check, the vertices run both
   ways and compared, and those that differed */
void port_program_check_counts(unsigned long *checked, unsigned long *different);

#endif
