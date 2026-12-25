/* Simulation messages encode each coordinate with a fixed number of bits. */

#ifndef SIMULATION_POSITION_ENCODING_H
#define SIMULATION_POSITION_ENCODING_H

#include "base_definitions.h"

struct s_bitstream;
struct s_simulation_machine_list;

/* With keep_inside, rounding an interior point outside the world triggers a search for the first interior
   neighbour in g_simulation_position_nudge_table. */
void __fastcall simulation_write_position(
	s_bitstream *stream, real const *position, long bits, bool keep_inside);

void __fastcall simulation_read_position(s_bitstream *stream, real *position, long bits);

/* Tells whether two positions in the world differ by at most one unit on each axis when quantized. */
byte __fastcall simulation_positions_close(long bits, real const *a, real const *b);

/* Writes a position relative to a point that the reader knows; each axis is limited to -10 to 10. */
void __fastcall simulation_write_relative_position(s_bitstream *stream, long bits, real const *position);

void __fastcall simulation_read_relative_position(s_bitstream *stream, long bits, real *position);

/* Writes the machines of a game: the mask, then the addresses of those present. */
void __fastcall simulation_write_machines(s_bitstream *stream, s_simulation_machine_list const *machines);

/* Clears the addresses of absent machines and returns false if the stream runs out. */
bool __fastcall simulation_read_machines(s_bitstream *stream, s_simulation_machine_list *machines);

#endif
