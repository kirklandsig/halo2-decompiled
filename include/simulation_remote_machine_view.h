/* The view that a simulation world has of one other machine: how the two agree step by step that a client
   is in the game, how a joining client gets the game state in chunks, and how tick updates, player
   input and game results travel between them. */

#ifndef SIMULATION_REMOTE_MACHINE_VIEW_H
#define SIMULATION_REMOTE_MACHINE_VIEW_H

class c_simulation_view;

/* the message of _network_message_type_view_establishment: the state of a view and its id */
struct s_simulation_view_establishment
{
	long state;                     /* an e_simulation_view_state */
	long id;
};

/* Takes a view off its network channel and out of the replication tables, and resets its state. */
void __fastcall simulation_view_close_channel(c_simulation_view *view);

/* Fills the join queue of a view with the number of the next tick and the compressed game state. */
bool __fastcall simulation_view_start_sending_state(c_simulation_view *view);

// A synchronized view sends ticks directly. While joining, ticks need space in the join queue.
void __fastcall simulation_view_send_update(c_simulation_view *view, void *block);

#endif
