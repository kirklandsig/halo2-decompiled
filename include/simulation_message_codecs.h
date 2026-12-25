/* These codecs write and read messages for establishing a view, running a synchronous game, reporting game
   results and testing the connection. */

#ifndef SIMULATION_MESSAGE_CODECS_H
#define SIMULATION_MESSAGE_CODECS_H

struct s_bitstream;
struct s_game_results_message;

void __stdcall message_game_results_encode(s_bitstream *stream, long size, s_game_results_message *message);
bool __stdcall message_game_results_decode(s_bitstream *stream, long size, s_game_results_message *message);

#endif
