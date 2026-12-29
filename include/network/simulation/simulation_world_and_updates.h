/* The simulation world keeps the machines of a game in step. It also rates their connections for the scoreboard.
   Each view tracks one remote machine. The authority (host) sends ticks without actor controls to synchronous clients
   and individual entity changes to distributed clients. The watcher tracks session membership.
   Locally built ticks collect player and machine changes and, while running, player and actor controls.
   Start at simulation_begin_map and simulation_update for the world and simulation_get_next_tick_update
   for ticks. simulation_view_records.h defines the world, view and tick records. */

#ifndef SIMULATION_WORLD_AND_UPDATES_H
#define SIMULATION_WORLD_AND_UPDATES_H

#include "base_definitions.h"
#include "layout_checks.h"

/* A machine mask has one bit for each machine. The simulation is one of the four owners of a channel in
   session_channel_observer.h, after the three network sessions. */
enum
{
	k_machine_mask_bits = 16,
	_simulation_channel_owner = 3
};

/* A synchronous join's compressed save must fit k_join_buffer_size. Host and client each borrow
   that much from the texture cache. The host also borrows a send queue.
   The first k_join_cache_pumps allocation failures each trigger a cache update and retry.
   The timeout includes cache updates but is checked only after those retries. */
enum
{
	k_join_buffer_size = 0x40000,
	k_join_cache_pumps = 30
};
#define k_join_buffer_timeout_seconds 0.1f

/* How far the world is with its connection to the other machines (c_simulation_world_state::connection_state). */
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

/* Walks through the views of a world with world_next_view. */
struct s_view_iterator
{
	dword mask;  /* One bit for each view type to visit. NONE visits all views. */
	long index; /* next world slot to check, starting at zero */
};
CHECK_SIZE(s_view_iterator, 8);

/* Set while replication is reset and the current map restarts. */
extern byte g_simulation_restarting;

/* Writes the player's connection rating and returns true if the scoreboard should show it.
   It always writes the worst of four ratings, from 1 to quality_level_count.
   Only an online session with a current membership and more than one machine shows it. */
bool __fastcall simulation_connection_get_quality(s_player_connection_statistics *entry, long *quality);

/* Gets the e_connection_stage for the joining screen, or none without a simulation. */
long __fastcall simulation_get_connection_stage(void);

/* Sets up a player's slot in the world and selects its control mode, which says where the player's actions come from
   (simulation_controller_action.h). The mode depends on the simulation mode and on whether the player is local.
   Resets a local player's camera if players control the cameras. */
void __fastcall simulation_world_add_player(c_simulation_world_state *world, long player_index);

/* Assigns a unit to an actor slot and resets the slot's controls, even if occupied. Returns the slot. NONE
   requests the first free slot and returns NONE when all 16 are taken. */
long __fastcall simulation_world_add_actor(long actor_slot_index, c_simulation_world_state *world, long unit_index);

/* Returns true if it stores the next matching view in out and advances past it.
   At the end it returns false and leaves out alone. */
bool __fastcall world_next_view(
	c_simulation_world_state *world, s_view_iterator *iterator, c_simulation_view **out);

/* Returns false for synchronous and distributed clients and true for all other world roles. */
bool __fastcall simulation_world_has_authority(c_simulation_world_state *world);

/* Returns true if the normal tick loop may run. The game must have an active level section,
   both game and connection must be running and the simulation must be initialized and not halted.
   A synchronous client can still run catch-up ticks while joining. */
bool __fastcall simulation_is_running(void);

/* Returns true for an initialized, unhalted simulation with a world in use and a connection
   in any state except running. Even a world that gives up counts as waiting. */
bool __fastcall simulation_is_waiting_to_run(void);

/* Stores an actor's controls, one s_unit_control_input from state, and stamps them with the game tick. Only the
   authority does so. actor_slot_index is a control slot from 0 to 15. Empty slots are skipped. */
void __fastcall simulation_world_set_actor_control(
	c_simulation_world_state *world, long actor_slot_index, const dword *state);

/* Frees the player slot and removes its bit from the player mask of each established client view. */
void __fastcall simulation_world_remove_player(c_simulation_world_state *world, long player_index);

/* Clears confirmation for every occupied player slot. A confirmed player is one that all participating clients know. */
void __fastcall simulation_world_unconfirm_players(c_simulation_world_state *world);

/* Returns true if the slot is occupied and the player is marked as confirmed.
   On each update the authority checks the watcher and the client views before confirming a player.
   Distributed views count once transfer starts. Synchronous views count once the host marks
   them synchronized. Clients start with players confirmed. */
bool __fastcall simulation_world_player_is_confirmed(c_simulation_world_state *world, long player_index);

/* Prepares the game state for a joining machine and writes its size in bytes. Runs the callbacks that
   precede a save and sets is_join_state_prepared. The caller must clear that flag and run the after-save
   callback to restore physics, even if it cannot send the state. */
void __fastcall simulation_world_prepare_join_data(c_simulation_world_state *world, long *size);

/* Gets the view that a client has of the authority, or null. */
c_simulation_view *__fastcall simulation_world_get_authority_view(c_simulation_world_state *world);

/* Finds the client view of the machine with the given address, or null. */
c_simulation_view *__fastcall simulation_world_find_view_by_address(
	c_simulation_world_state *world, const s_machine_address *address);

/* Returns true if the machine counts as connected. Before initialization all machines count.
   An unused world counts none. A world in use counts itself even while joining.
   Other machines need a synchronized client view. */
bool __fastcall simulation_machine_is_ready(const s_machine_address *address);

/* Returns true only if the simulation is initialized and has halted. */
bool __fastcall simulation_is_halted();

/* Changes the connection state. Any state except running stops ticks, including catch-up.
   From joining, such a change counts as a failed join and releases any incoming save buffer. */
void __fastcall world_set_connection_state(c_simulation_world_state *world, long connection_state);

/* Suspends a departing host in one call if joining or two if running. While suspending,
   world updates return views past establishment to the established state unless they have failed. */
void __fastcall simulation_world_suspend_authority(c_simulation_world_state *world);

/* Suspends a joining, running or suspending client. Leaves other connection states unchanged. */
void __fastcall simulation_world_suspend_client(c_simulation_world_state *world);

/* Detaches and frees every view of the world. */
void __stdcall simulation_world_dispose_views(c_simulation_world_state *world);

/* Returns true if the synchronous client's queue accepts this tick from the host.
   Accepting a tick can also run catch-up ticks. Allocation failure requests a halt.
   Any tick received during a save transfer marks the world out of sync. Otherwise old ticks are
   ignored, and a gap or a new tick outside running or catch-up marks the world out of sync. */
bool __fastcall simulation_world_queue_block(
	c_simulation_world_state *world, const s_simulation_block_data *data);

/* Allocates a view for a remote machine and fills the first free world slot. Does nothing if allocation fails.
   The caller must ensure that a slot is free. type is an e_simulation_view_type, the role of the remote machine. */
void __stdcall simulation_world_create_view(
	short type, const s_machine_address *address, long machine_index, long unused);

/* Updates a player's connection statistics and returns true if they change. Before initialization
   the record stays untouched. Clients and players without readings get zeros.
   The host uses a remote player's view. For local players it averages readings across views
   after dropping the configured fraction at each end of the sorted values. */
bool __fastcall simulation_update_player_connection_statistics(
	long player_index, s_player_connection_statistics *entry);

/* Fails a view whose connection has closed and closes its channel. An earlier failure reason stays. */
void __stdcall simulation_view_connection_closed(c_simulation_view *view);

/* Encodes one tick into destination and always returns true, even if the stream overflows.
   It clears capacity bytes before encoding and writes the rounded-up byte count to size. */
bool __fastcall simulation_update_write_to_buffer(long capacity, byte *destination, void *block, long *size);

/* Clears the tick block and returns true if it decodes a valid tick from the supplied buffer.
   The buffer holds size bytes. A leading debug marker or an invalid update returns false. */
bool __fastcall simulation_update_read_from_buffer(void *block, byte *source, long size);

/* Submits actions selected by mask bits 0 to 3, one per local user slot.
   A synchronous client must have an authority view and sends only once it is synchronized.
   Other machines pass actions to matching player controllers, if any. */
void __fastcall simulation_world_submit_local_actions(
	c_simulation_world_state *world, s_player_action *actions, dword mask);

/* Distributes the tick and advances the expected sequence to the next tick. Clients send nothing.
   A synchronous host sends or queues the tick without the running flag or actor controls.
   Until the host marks a client view synchronized, it drops the tick if that view has no join buffer.
   A distributed host queues controls for selected actors and players with units, skipping
   empty actor slots and each player's own view for that player's controls. */
void __fastcall simulation_distribute_tick_update(byte *block);

/* Disconnects the world, releases its views and clears the player and actor slots. Distributed games also
   reset the entity table and detach the event and entity records before the world becomes unused. */
void __stdcall simulation_world_dispose(c_simulation_world_state *world);

/* Rebuilds the world as a client's when this machine loses host status and always returns true.
   It keeps the local address, restores the players who have not left and disables results collection. */
bool __fastcall simulation_world_become_client(c_simulation_world_state *world);

/* Returns true if this client takes over as host.
   A synchronous client cannot take over while receiving join data. Otherwise it rebuilds as host.
   A distributed client takes ownership of the entities in place. */
bool __fastcall simulation_world_become_authority(c_simulation_world_state *world);

/* Handles halt and restart requests, then updates the watcher and world once per running frame.
   Does nothing unless the game is running and the simulation is initialized and not halted.
   With the world in use, a failed watcher
   update or a client falling out of sync halts the simulation. */
void __fastcall simulation_update(void);

/* Sets up the world, watcher and game results for a new map. A map restart keeps all three. */
void simulation_begin_map(void);

/* Clears the block and fills it with the next tick from the game or a synchronous client's queue.
   A synchronous client must have a tick in the queue before this call.
   Clients flag a mismatch in sequence, game time or random seed as a loss of synchronization. */
void __fastcall simulation_get_next_tick_update(s_simulation_block_data *block);

/* Applies actor controls, machine changes and player updates in order. A failed player update requests a
   halt and skips the remaining players. Clients still run the save callbacks if requested. */
void __stdcall simulation_apply_tick_update(byte *block);

/* Makes, applies and distributes a tick outside the normal loop when the watcher reports changes.
   Does nothing unless the game is running and the simulation is initialized and not halted. */
void __fastcall simulation_flush_watcher_changes(void);

#endif
