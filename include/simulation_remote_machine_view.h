/* A view represents one remote machine. The host and client agree on its ID as they join.
   In a synchronous game already in progress, the host queues a saved game and the ticks
   the client needs to catch up. */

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

/* Returns true if the view queues the next tick number followed by the compressed game state.
   Counts every attempt. Returns false if borrowing memory, compressing the save or queuing it fails. */
bool __fastcall simulation_view_start_sending_state(c_simulation_view *view);

/* Sends one s_simulation_block_data directly once the local view reaches _view_synchronized.
   Earlier ticks go behind the save, then the host tries to send queued data. A missing queue
   drops the tick and a failed enqueue fails the view. */
void __fastcall simulation_view_send_update(c_simulation_view *view, s_simulation_block_data *block);

#endif
