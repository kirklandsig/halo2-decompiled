/* The two functions that write and read the match results message, and the size of the decoded message in bytes.
   network_message_types_register_game_results adds them to the message table. The other messages of
   simulation_message_codecs.cpp have registration functions of their own, declared in network_message_types.h.
   A view is one machine's connection to another (c_simulation_view). The host sends changes to the match results with
   the view's establishment ID. The sequence number starts at zero for each establishment of the view. */

#ifndef SIMULATION_MESSAGE_CODECS_H
#define SIMULATION_MESSAGE_CODECS_H

enum { k_game_results_message_size = 0x4fb8 };

struct s_bitstream;
struct s_game_results_message;

/* Writes the view's ID, the sequence number and the changed results. Both functions use the bit stream directly and
   ignore the supplied message size. */
void __stdcall message_game_results_encode(s_bitstream *stream, long size, s_game_results_message *message);

/* Reads the identifier and sequence first, then returns whether the results update decoded successfully. */
bool __stdcall message_game_results_decode(s_bitstream *stream, long size, s_game_results_message *message);

#endif
