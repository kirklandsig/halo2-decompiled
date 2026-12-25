/* The simulation world (g_simulation_shared_game) keeps the machines of a game in step. */

#ifndef SIMULATION_WORLD_AND_UPDATES_H
#define SIMULATION_WORLD_AND_UPDATES_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_player_connection_statistics;
class c_simulation_world_state;
// Each bit selects a view type. NONE visits all views.
struct s_view_iterator
{
	dword mask;
	long index;
};
CHECK_SIZE(s_view_iterator, 8);

enum
{
	k_synchronous_client_view_mask = 4,
	k_client_view_mask = 0x14,
	k_machine_mask_bits = 16,
	_stream_writing = 1,
	_stream_reading = 3,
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

class c_simulation_view;
struct s_machine_address;
struct s_simulation_block_data;
struct s_player_action;

/* Rates connection statistics from 1 to quality_level_count, by the worst of the four measurements.
   Returns whether the rating is to be shown: only in a session of network type 2 with more than one
   member. */
bool __fastcall simulation_connection_get_quality(s_player_connection_statistics *entry, long *quality);

/* Gets the stage of joining for the joining screen, or 0 without a simulation. */
long __fastcall simulation_get_connection_stage(void);

/* Sets up the world record of a player. */
void __fastcall simulation_world_add_player(c_simulation_world_state *world, long player_index);

/* Assigns a unit to the specified actor slot, even if occupied. An index of -1 selects the first free slot
   and returns -1 if all 16 are taken. */
long __fastcall simulation_world_add_actor(long index, c_simulation_world_state *world, long unit_index);

/* Gets the next view of the iteration; false when there is none left. */
bool __fastcall world_next_view(
	c_simulation_world_state *world, s_view_iterator *iterator, c_simulation_view **out);

/* Tells whether this machine is the authority of the world and not a client. */
bool __fastcall simulation_world_has_authority(c_simulation_world_state *world);

/* Tells whether a game is in progress and its world is connected, so that ticks may run. */
bool __fastcall simulation_is_running(void);

/* A world that has not halted counts as waiting in every connection state except running (4). */
bool __fastcall simulation_is_waiting_to_run(void);

/* Stores the control state of an actor and its time, if this machine is the authority. */
void __fastcall simulation_world_set_actor_control(
	c_simulation_world_state *world, long actor_index, const dword *state);

/* Frees the player slot and removes its bit from the player mask of each established client view. */
void __fastcall simulation_world_remove_player(c_simulation_world_state *world, long player_index);

/* Clears confirmation for every occupied player slot. */
void __fastcall simulation_world_unconfirm_players(c_simulation_world_state *world);

/* Clients count players as confirmed from the start. The authority checks the watcher and client views. */
bool __fastcall simulation_world_player_is_confirmed(c_simulation_world_state *world, long player_index);

/* Readies the game state to be sent to a joining machine, with the callbacks that run before a save, and
   gets its size. */
void __fastcall simulation_world_prepare_join_data(c_simulation_world_state *world, long *size);

/* Gets the view that a client has of the authority, or null. */
c_simulation_view *__fastcall simulation_world_get_authority_view(c_simulation_world_state *world);

/* Finds the client view of the machine with the given address, or null. */
c_simulation_view *__fastcall simulation_world_find_view_by_address(
	c_simulation_world_state *world, const s_machine_address *address);

/* Without a simulation every machine is ready. An active world counts its own machine as ready and
   requires a synchronized client view for any other machine. */
bool __fastcall simulation_machine_is_ready(const s_machine_address *address);

bool __fastcall simulation_is_halted();
void __fastcall world_set_substate(c_simulation_world_state *world, long substate);

/* Suspends the world of an authority that has begun to leave the session: a running world goes to the suspending
   state so its views can rejoin. The next call completes suspension. */
void __fastcall simulation_world_suspend_authority(c_simulation_world_state *world);

/* Suspends the world of a client that has begun to leave the session. */
void __fastcall simulation_world_suspend_client(c_simulation_world_state *world);

/* Detaches and frees every view of the world. */
void __stdcall simulation_world_dispose_views(c_simulation_world_state *world);

/* Any update during join data reception marks the client out of sync. */
bool __fastcall simulation_world_queue_block(
	c_simulation_world_state *world, const s_simulation_block_data *data);

void __stdcall simulation_world_create_view(
	short type, const s_machine_address *address, long machine_index, long unused);

/* Returns whether the statistics changed. */
bool __fastcall simulation_update_player_connection_statistics(
	long player_index, s_player_connection_statistics *entry);

/* Fails the view and detaches it from its channel when its connection closes. */
void __stdcall simulation_view_connection_closed(c_simulation_view *view);

bool __fastcall simulation_update_write_to_buffer(long capacity, byte *destination, void *block, long *size);
bool __fastcall simulation_update_read_from_buffer(void *block, byte *source, long size);

/* Hands the actions of the players at this machine's controllers to the world, or on a synchronous client
   sends them to the authority. mask has a bit for each of the four controllers. */
void __fastcall simulation_world_submit_local_actions(
	c_simulation_world_state *world, s_player_action *actions, dword mask);

/* Passes a tick update on to the clients: the whole of it in a synchronous game, only the controls of the
   players and actors in a distributed one. */
void __fastcall simulation_distribute_tick_update(byte *block);

/* Disconnects the world, releases its views and clears the player and actor slots. Distributed games also
   reset the entity table and detach the event and entity records before the world becomes unused. */
void __stdcall simulation_world_dispose(c_simulation_world_state *world);

/* simulation_watcher_update calls this only when an authority loses host status. */
bool __fastcall simulation_world_become_client(c_simulation_world_state *world);

/* Turns the world of a client into that of the authority, because this machine hosts now. */
bool __fastcall simulation_world_become_authority(c_simulation_world_state *world);

/* Applies halt and restart requests before updating the watcher and world. */
void __fastcall simulation_update(void);

/* Sets up the world, the watcher and the game results for a new map. A restart of the map leaves them
   alone. */
void simulation_begin_map(void);

void __fastcall simulation_get_next_tick_update(s_simulation_block_data *block);

/* Applies actor controls, machine changes and player updates in order. A failed player update requests a
   halt and skips the remaining players. Clients still run the save callbacks if requested. */
void __stdcall simulation_apply_tick_update(byte *block);

/* Applies pending machine and player changes while the normal tick loop is stopped. The authority
   distributes the update to clients. */
void __fastcall simulation_flush_watcher_changes(void);

extern byte g_simulation_restarting;

#endif
