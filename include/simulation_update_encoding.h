/* Synchronous games send one update per tick with the players' actions, membership changes,
   game time and random seed. */

#ifndef SIMULATION_UPDATE_ENCODING_H
#define SIMULATION_UPDATE_ENCODING_H

struct s_bitstream;

/* Encodes an s_simulation_block_data. Only selected player actions and a changed machine list travel
   with the tick sequence, player changes, save request, time and seed. */
void __fastcall simulation_update_encode(s_bitstream *stream, void *message);

/* Decodes into an s_simulation_block_data. Rejects invalid actions or changes, too many player
   updates, a negative time or sequence, or a stream that ends early. */
bool __fastcall simulation_update_decode(s_bitstream *stream, void *message);

#endif
