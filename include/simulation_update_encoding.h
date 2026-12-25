/* Machines in a synchronous game exchange tick updates with player actions and changes to the lists of
   machines and players. */

#ifndef SIMULATION_UPDATE_ENCODING_H
#define SIMULATION_UPDATE_ENCODING_H

struct s_bitstream;

/* Sends only the actions selected by the player mask and includes the machine list only on change. */
void __fastcall simulation_update_encode(s_bitstream *stream, void *message);

/* Reads the update of a tick from a bit stream. Returns false if a part is not valid or the stream ended
   early. */
bool __fastcall simulation_update_decode(s_bitstream *stream, void *message);

#endif
