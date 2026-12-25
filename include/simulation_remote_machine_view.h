/* The view that a simulation world has of one other machine: how the two agree step by step that a client
   is in the game, how a joining client gets the game state in chunks, and how tick updates, player
   input and game results travel between them. */

#ifndef SIMULATION_REMOTE_MACHINE_VIEW_H
#define SIMULATION_REMOTE_MACHINE_VIEW_H

class c_simulation_view;

/* Takes a view off its network channel and out of the replication tables, and resets its state. */
void __fastcall simulation_view_close_channel(c_simulation_view *view);

/* Borrows 512 KiB for the join queue and 256 KiB for compression. */
bool __fastcall simulation_view_start_sending_state(c_simulation_view *view);

/* State 5 sends ticks directly. Earlier states queue and try to send them if a join buffer exists, or drop
   them otherwise. Failure to encode or queue a tick fails the view with reason 5. */
void __fastcall simulation_view_send_update(c_simulation_view *view, void *block);

#endif
