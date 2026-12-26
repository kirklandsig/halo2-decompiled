/* The host sends changes to the match results with the view's establishment ID.
   The sequence number starts at zero for each establishment of the view. */

#ifndef SIMULATION_MESSAGE_CODECS_H
#define SIMULATION_MESSAGE_CODECS_H

enum { k_game_results_message_size = 0x4fb8 };

struct s_bitstream;
struct s_game_results_message;

/* Both callbacks use the bit stream directly and ignore the supplied message size. */
void __stdcall message_game_results_encode(s_bitstream *stream, long size, s_game_results_message *message);

/* Reads the identifier and sequence first, then returns whether the results update decoded successfully. */
bool __stdcall message_game_results_decode(s_bitstream *stream, long size, s_game_results_message *message);

#endif
