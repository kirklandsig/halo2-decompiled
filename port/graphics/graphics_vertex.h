/* port/graphics/graphics_vertex.h: the vertex stage (graphics_program.c): a vertex as it leaves the game's vertex
   program, and the calls that load a program, choose one and run it, for a vertex, for four or for a block. It also has
   the calls that finish a stream draw's vertices, which may first get only where they lie (graphics_streams.c). */
#ifndef PORT_GRAPHICS_VERTEX_H
#define PORT_GRAPHICS_VERTEX_H

#include "graphics_core.h"

/* ---- a vertex as the program leaves it ---- */

struct port_vertex_out
{
	float x, y, z, w;            /* the position: x and y in the window, z in steps of the 24-bit depth word */
	float color[4];              /* the two colors, each part kept within 0 to 1 unless it is NaN */
	float specular[4];
	float texture[4][4];         /* the four texture coordinates */
	float fog;                   /* the fog factor: 1 leaves the pixel as it is; 1 too where the program wrote none */
	float point_size;            /* a point's size in pixels; 1 where the program wrote none */
	float back[2][4];            /* the two colours of a triangle's back: written only while port_two_sided */
};
/* 1 while two-sided lighting is on: a triangle's back then has colors of its own (back, above).
   The game turns it on for the small plants alone (placement_draw_models), whose
   program writes output 7 */
#define port_two_sided() (D3D__RenderState[D3DRS_TWOSIDEDLIGHTING] != 0)
/* the bytes of a vertex a check compares: the back's colours only while
   they are written */
#define port_vertex_out_bytes() (port_two_sided() ? sizeof(struct port_vertex_out) : \
	offsetof(struct port_vertex_out, back))

/* ---- the program ---- */

/* Copies a program into program memory and selects it. address is the instruction slot it
   starts at. program holds D3DDevice_LoadVertexShaderProgram's words: a header word, then
   four words per instruction. What does not fit in program memory is cut.
   If address is outside program memory, the load leaves memory and the selection unchanged. */
void port_program_load(DWORD const *program, DWORD address);
/* Return the bytes to copy for a queued load, including the header and four words per instruction.
   Bits 16 through 23 give the full count. port_program_load clips it to the slots left at the destination. */
static inline size_t port_program_bytes(DWORD const *program)
{
	return (1 + 4 * (size_t)((program[0] >> 16) & 0xffu)) * sizeof(*program);
}
/* Selects the start of the vertex program at the address supplied by
   D3DDevice_SelectVertexShaderDirect. An address outside program memory
   selects address 0. */
void port_program_select(DWORD address);
/* whether the selected start lies below the end of program memory loaded so far */
int port_program_ready(void);
/* whether the selected program writes a constant: each vertex then hangs on
   those run before it, so none is run twice and none is reused */
int port_program_writes_constants(void);

/* ---- vertices run through it ---- */

/* Runs one vertex with the vertex registers as its inputs and fills out. Always returns 1. */
int port_program_run(float const inputs[PORT_VERTEX_REGISTERS][4], struct port_vertex_out *out);

/* whether the selected program can run four vertices at once: it writes no
   constant, all its operations are known, and no setting asks for one vertex at
   a time. Call before running fours or blocks to prepare them */
int port_program_four_ready(void);
/* Runs n vertices at once, from 1 to 4. Lane l reads inputs[l] and
   fills outs[l]. Supply all four lanes. For each unused lane, supply
   lane 0's inputs and a writable output whose result you ignore.
   Always returns 1. */
int port_program_run_four(float const (*const inputs[4])[4], struct port_vertex_out *const outs[4], int n);

/* port_program_run_block runs n vertices, from 1 to PORT_PROGRAM_BLOCK, in groups of four.
   It always returns 1. Each vertex comes out bit for
   bit as by itself. The lanes from n up to the next multiple of four are the
   caller's to fill, as for port_program_run_four. (Blocks of 32 and 64 are slower
   than 16) */
#define PORT_PROGRAM_BLOCK 16
int port_program_run_block(float const (*const inputs[])[4], struct port_vertex_out *const outs[], int n);
/* Returns the number of vertices a stream draw gathers for one block.
   The default is PORT_PROGRAM_BLOCK. HALO2_PORT_VERTEX_BLOCK selects
   a value from 4 through PORT_PROGRAM_BLOCK, rounded down to a multiple
   of four. Values below 4, including zero, select four vertices.
   Values above PORT_PROGRAM_BLOCK select PORT_PROGRAM_BLOCK. */
int port_program_block_lanes(void);

/* The program's results in two parts: where a vertex lies (x, y, z and w), and all the others. A draw can run the
   first for each of its vertices, see which triangles are left, and run the second for their vertices alone. Together
   the two write what the whole program writes, bit for bit. PORT_PROGRAM_WHOLE asks for both at once.
   PORT_PROGRAM_PARTS is how many choices there are */
enum port_program_part { PORT_PROGRAM_WHOLE, PORT_PROGRAM_PLACE, PORT_PROGRAM_REST, PORT_PROGRAM_PARTS };
/* Returns 1 if machine code is available for the whole program and both
   parts and running the two parts costs less. The estimate assumes that
   the surviving triangles use two in five vertices, as in a level.
   Both parts repeat any work they share, such as computing a figure's
   bone positions. Enough repeated work makes the whole program cheaper.
   port_program_four_ready and port_program_rows_ready must both return 1 first. */
int port_program_parts_pay(void);
/* Writes a block's inputs directly into the rows of the vertex program, for port_program_run_part. It gets the caller's
   WHAT, how many lanes to fill, a mask with a bit for each input register that is read, and the rows. Component i of
   register r for lane l belongs in rows[(4 * r + i) * PORT_PROGRAM_BLOCK + l]. */
typedef void port_program_fill(void const *what, int lanes, DWORD wanted, float *rows);
/* Returns 1 when the program can take its inputs from a port_program_fill */
int port_program_rows_ready(void);
/* Runs a block of N vertices through the program or a part of it, with the inputs that FILL writes. Each vertex gets the
   same results as from port_program_run_block. A part leaves the other results of a vertex as they are.
   port_program_four_ready and port_program_rows_ready must have returned 1 first. OUTS has a writable vertex for each of N
   rounded up to a multiple of four, which is also how many lanes FILL is asked for */
int port_program_run_part(enum port_program_part part, port_program_fill *fill, void const *what,
	struct port_vertex_out *const outs[], int n);

/* ---- a stream draw's vertices, where they lie first (graphics_streams.c) ---- */

/* Returns 1 while vertices of the draw at hand may have x, y, z and w alone: until port_vertices_finish_all or the end of
   the draw */
int port_vertices_unfinished(void);
/* Works out the other results of the vertices that COUNT triangles name, those that have none yet. Returns how many
   there were, and their numbers in *made until the next call. x, y, z and w stay as they are */
unsigned port_vertices_finish(unsigned const (*corners)[3], unsigned count, unsigned const **made);
/* the same for every vertex of the draw. port_vertices_unfinished returns 0 from then on, until the next such draw */
void port_vertices_finish_all(void);

/* ---- counts, for the notes and the tests ---- */

/* vertices run (one run in two parts counts twice), and operations the stage did not know */
void port_program_counts(unsigned long *runs, unsigned long *faults);
/* blocks run (one of a single group counts too) */
unsigned long port_program_block_count(void);
/* plans of a program's rows made: the first block may use machine code
   already kept for the program without making a plan */
unsigned long port_program_row_plan_count(void);
/* blocks the machine code gave back to be run again without it, as a product of
   0 and an infinity or NaN may be in them */
unsigned long port_program_code_again_count(void);
/* with HALO2_PORT_VERTEX_PLAN=check, the vertices run both
   ways and compared, and those that differed */
void port_program_check_counts(unsigned long *checked, unsigned long *different);

#endif
