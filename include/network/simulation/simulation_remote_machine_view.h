/* Closes the channel of a view and sends a client the saved game and the ticks of a synchronous game.
   A view (c_simulation_view) represents one remote machine. The host and client agree on its ID as they join.
   In a synchronous game the host sends tick updates without the running flag or actor controls.
   If the game is already in progress, the host queues a saved game and the ticks the client needs to catch up. */

#ifndef SIMULATION_REMOTE_MACHINE_VIEW_H
#define SIMULATION_REMOTE_MACHINE_VIEW_H

class c_simulation_view;
struct s_simulation_block_data;

/* Each machine announces its own progress in a view establishment message. */
struct s_simulation_view_establishment
{
	long state;  /* e_simulation_view_state in simulation_view_records.h */
	long id;     /* NONE until the host assigns an ID at establishment. */
};

/* Makes the view inactive, unregisters its replication channels and releases its observer channel.
   The view remains attached to the world. */
void __fastcall simulation_view_close_channel(c_simulation_view *view);

/* Fills the join queue for a client that joins a game in progress: the next tick number, then the compressed
   game state. Returns true if all of it is queued. Returns false if borrowing memory, compressing the save
   or queuing it fails. Counts every attempt. */
bool __fastcall simulation_view_start_sending_state(c_simulation_view *view);

/* Sends one tick, an s_simulation_block_data, to the client. The tick goes out directly once the local view
   reaches _view_synchronized. Before that it goes into the join queue behind the save, and the host then
   tries to send queued data. A missing queue drops the tick and a failed enqueue fails the view. */
void __fastcall simulation_view_send_update(c_simulation_view *view, s_simulation_block_data *block);

#endif
