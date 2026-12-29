/* Packs and reads the tick updates of a synchronous game. The running flag stays on the host, so the
   received ticks do not advance the client's game.
   The host sends one update per tick with the players' actions, membership changes, game time and
   random seed. */

#ifndef SIMULATION_UPDATE_ENCODING_H
#define SIMULATION_UPDATE_ENCODING_H

struct s_bitstream;

/* Encodes an s_simulation_block_data. Sends selected player actions, the machine list if changed,
   the tick sequence, player changes, the flag for running save callbacks, game time and random seed.
   The running flag and actor controls stay local. The player change count has only five bits,
   though the block holds 64 changes. */
void __fastcall simulation_update_encode(s_bitstream *stream, void *message);

/* Decodes a tick into an s_simulation_block_data and returns true if the actions and changes are valid,
   the time and sequence are nonnegative and the stream has no error. Discard the partially filled
   block on failure. */
bool __fastcall simulation_update_decode(s_bitstream *stream, void *message);

#endif
