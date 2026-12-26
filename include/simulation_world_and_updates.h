/* The simulation world tracks the machines in a game, their connections and who hosts. Each tick
   it combines player and actor controls with changes to the players and machines. */

#ifndef SIMULATION_WORLD_AND_UPDATES_H
#define SIMULATION_WORLD_AND_UPDATES_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	k_machine_mask_bits = 16,
	_simulation_channel_owner = 3
};

enum
{
	_world_connection_unused = 0,
	_world_connection_gave_up = 1,
	_world_connection_disconnected = 2,
	_world_connection_joining = 3,
	_world_connection_running = 4,
	_world_connection_suspending = 5,
	_world_connection_suspended = 6
};

struct s_player_connection_statistics;
class c_simulation_world_state;
class c_simulation_view;
struct s_machine_address;
struct s_simulation_block_data;
struct s_player_action;

/* Each bit selects a view type. NONE visits all views. */
struct s_view_iterator
{
	dword mask;
	long index; /* next world slot to check, starting at zero */
};
CHECK_SIZE(s_view_iterator, 8);

/* Set while replication is reset and the current map restarts. */
extern byte g_simulation_restarting;

/* Always writes the worst of four ratings, from 1 to quality_level_count. Returns true to show it
   only in an online session with a current membership and more than one machine. */
bool __fastcall simulation_connection_get_quality(s_player_connection_statistics *entry, long *quality);

/* Gets the e_connection_stage for the joining screen, or none without a simulation. */
long __fastcall simulation_get_connection_stage(void);

/* Selects a control mode from the game mode and player locality. Resets the camera for a local player. */
void __fastcall simulation_world_add_player(c_simulation_world_state *world, long player_index);

/* Returns the assigned slot and resets its controls, even if occupied. NONE requests the first free
   slot and returns NONE when all 16 are taken. */
long __fastcall simulation_world_add_actor(long actor_index, c_simulation_world_state *world, long unit_index);

/* Stores the next matching view in out and advances past it. At the end returns false and leaves out alone. */
bool __fastcall world_next_view(
	c_simulation_world_state *world, s_view_iterator *iterator, c_simulation_view **out);

/* Returns false for synchronous and distributed clients and true for all other world roles. */
bool __fastcall simulation_world_has_authority(c_simulation_world_state *world);

/* Ticks can run when the game has an active level section, both game and connection are running
   and the simulation is initialized and has not halted. */
bool __fastcall simulation_is_running(void);

/* An active world waits in every connection state except running, unless the simulation has halted. */
bool __fastcall simulation_is_waiting_to_run(void);

/* On the authority, copies one s_unit_control_input from state and stamps it with the game tick.
   actor_index is a control slot from 0 to 15. Empty slots are skipped. */
void __fastcall simulation_world_set_actor_control(
	c_simulation_world_state *world, long actor_index, const dword *state);

/* Frees the player slot and removes its bit from the player mask of each established client view. */
void __fastcall simulation_world_remove_player(c_simulation_world_state *world, long player_index);

/* Clears confirmation for every occupied player slot. */
void __fastcall simulation_world_unconfirm_players(c_simulation_world_state *world);

/* Returns the cached confirmation flag for an occupied slot, false for an empty one. Clients start
   with players confirmed. */
bool __fastcall simulation_world_player_is_confirmed(c_simulation_world_state *world, long player_index);

/* Runs the callbacks that precede a save, marks the join state ready and writes its size in bytes. */
void __fastcall simulation_world_prepare_join_data(c_simulation_world_state *world, long *size);

/* Gets the view that a client has of the authority, or null. */
c_simulation_view *__fastcall simulation_world_get_authority_view(c_simulation_world_state *world);

/* Finds the client view of the machine with the given address, or null. */
c_simulation_view *__fastcall simulation_world_find_view_by_address(
	c_simulation_world_state *world, const s_machine_address *address);

/* Without a simulation every machine is ready. An active world counts its own machine as ready and
   requires a synchronized client view for any other machine. */
bool __fastcall simulation_machine_is_ready(const s_machine_address *address);

/* Returns true only if the simulation is initialized and has halted. */
bool __fastcall simulation_is_halted();

/* Changes the connection state. Leaving running stops catch-up and ticks. A failed join releases any
   join buffer and increments the failure count. */
void __fastcall world_set_substate(c_simulation_world_state *world, long substate);

/* A running host enters the suspending state for one update so views can rejoin. A joining or
   already suspending host goes straight to suspended. */
void __fastcall simulation_world_suspend_authority(c_simulation_world_state *world);

/* Suspends a joining, running or suspending client. Leaves other connection states unchanged. */
void __fastcall simulation_world_suspend_client(c_simulation_world_state *world);

/* Detaches and frees every view of the world. */
void __stdcall simulation_world_dispose_views(c_simulation_world_state *world);

/* Any tick received during a save transfer marks the world out of sync. Otherwise old ticks are
   ignored, and a gap or a new tick outside running or catch-up marks the world out of sync.
   Returns true only after a successful push, which can also run catch-up ticks. A failed push requests a halt. */
bool __fastcall simulation_world_queue_block(
	c_simulation_world_state *world, const s_simulation_block_data *data);

/* Allocates a view for a remote machine and fills the first free world slot. Does nothing if allocation fails. */
void __stdcall simulation_world_create_view(
	short type, const s_machine_address *address, long machine_index, long unused);

/* On the authority, uses the remote player's view or a trimmed mean of views for a local player.
   Unavailable measurements become zero. Returns whether the record changed. Without a simulation
   the record is untouched. */
bool __fastcall simulation_update_player_connection_statistics(
	long player_index, s_player_connection_statistics *entry);

/* Preserves any earlier failure reason, otherwise marks the view inactive. Always closes its channel. */
void __stdcall simulation_view_connection_closed(c_simulation_view *view);

/* Clears capacity bytes, encodes one tick and writes the rounded-up byte count to size. Always returns
   true, even if the stream overflowed. */
bool __fastcall simulation_update_write_to_buffer(long capacity, byte *destination, void *block, long *size);

/* Clears the tick block and decodes size bytes. Returns false for a debug marker or an invalid update. */
bool __fastcall simulation_update_read_from_buffer(void *block, byte *source, long size);

/* Each bit of mask selects the action at the same local user slot, 0 to 3. A synchronous client
   sends the selected actions to the authority once synchronized. Other machines give them to the
   players' simulation controllers. */
void __fastcall simulation_world_submit_local_actions(
	c_simulation_world_state *world, s_player_action *actions, dword mask);

/* A synchronous host sends the tick without the running flag or actor controls. A distributed
   host sends player and actor controls. Every machine advances its expected sequence to the
   tick after this one. */
void __fastcall simulation_distribute_tick_update(byte *block);

/* Disconnects the world, releases its views and clears the player and actor slots. Distributed games also
   reset the entity table and detach the event and entity records before the world becomes unused. */
void __stdcall simulation_world_dispose(c_simulation_world_state *world);

/* After losing host status, rebuilds the world as a client with the same local address and players.
   Disables results collection and returns true. */
bool __fastcall simulation_world_become_client(c_simulation_world_state *world);

/* A synchronous client cannot take over while receiving join data. Otherwise it rebuilds as host.
   A distributed client takes ownership of the entities in place. Returns true on takeover. */
bool __fastcall simulation_world_become_authority(c_simulation_world_state *world);

/* In a running game, handles halt and restart requests before updating the watcher and world. A failed
   watcher update or a client falling out of sync halts the simulation. */
void __fastcall simulation_update(void);

/* Sets up the world, watcher and game results for a new map. A map restart keeps all three. */
void simulation_begin_map(void);

/* Fills a tick from the game or the synchronous client queue. Clients flag a mismatch in sequence,
   game time or random seed as a loss of synchronization. */
void __fastcall simulation_get_next_tick_update(s_simulation_block_data *block);

/* Applies actor controls, machine changes and player updates in order. A failed player update requests a
   halt and skips the remaining players. Clients still run the save callbacks if requested. */
void __stdcall simulation_apply_tick_update(byte *block);

/* When the game is running and the watcher reports changes, makes and applies a tick outside the
   normal loop. The host also distributes it. A halted simulation skips this step. */
void __fastcall simulation_flush_watcher_changes(void);

#endif
