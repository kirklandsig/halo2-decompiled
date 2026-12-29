/* Simulation messages pack positions within the level bounds, offsets relative to other objects and
   the addresses of the machines in the game. */

#ifndef SIMULATION_POSITION_ENCODING_H
#define SIMULATION_POSITION_ENCODING_H

#include "base_definitions.h"
#include "machine_address.h"
#include "simulation_world_and_updates.h"

struct s_bitstream;

/* When the machine list changes, the tick carries a 16-bit mask and one six-byte address per set bit,
   starting with the lowest slot. In memory each address stays at its slot index. */
struct s_simulation_machine_list
{
	dword mask;
	union
	{
		byte addresses[k_machine_mask_bits][sizeof(s_machine_address)];
		s_machine_address machines[k_machine_mask_bits];
	};
};
CHECK_SIZE(s_simulation_machine_list, 0x64);
CHECK_OFFSET(s_simulation_machine_list, addresses, 4);

/* Writes a world position with the given number of bits per coordinate, rounded to an even grid between the bounds of the
   loaded level section. If keep_inside is set and rounding takes a point from inside the world to outside it, tries
   nearby grid points in order. Sends the original rounded point if none is inside. */
void __fastcall simulation_write_position(
	s_bitstream *stream, real const *position, long bits, bool keep_inside);

/* Reconstructs three world coordinates using the loaded level section's bounds. */
void __fastcall simulation_read_position(s_bitstream *stream, real *position, long bits);

/* Returns true if the rounded coordinates differ by at most one quantization step on each axis. */
byte __fastcall simulation_positions_close(long bits, real const *first, real const *second);

/* Writes a position in a reference frame that the reader knows. Each coordinate spans -10 to 10 world units. */
void __fastcall simulation_write_relative_position(s_bitstream *stream, long bits, real const *position);

/* Reads local coordinates into position. The caller uses the reference frame to recover the world position.
   For a weapon shot, the caller applies the target node's current transform. */
void __fastcall simulation_read_relative_position(s_bitstream *stream, long bits, real *position);

/* Writes the machine mask followed by the addresses of the machines present. */
void __fastcall simulation_write_machines(s_bitstream *stream, s_simulation_machine_list const *machines);

/* Reads the machine list and returns true if the stream has no error or overflow.
   The mask selects the slots that receive addresses. Clears the addresses of absent machines.
   Returns false if the stream runs out. */
bool __fastcall simulation_read_machines(s_bitstream *stream, s_simulation_machine_list *machines);

#endif
