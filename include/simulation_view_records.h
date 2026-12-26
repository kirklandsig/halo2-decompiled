/* The simulation world (g_simulation_shared_game) keeps the machines of a game in step. It tracks views
   of remote machines, players, actors and queued tick updates. The watcher follows session membership.
   Distributed worlds also track which entities each machine knows about. */

#ifndef SIMULATION_VIEW_RECORDS_H
#define SIMULATION_VIEW_RECORDS_H

#include "base_definitions.h"
#include "machine_address.h"
#include "player_action.h"
#include "simulation_position_encoding.h"
#include "game_results_snapshot.h"
#include "ring_buffer_record.h"

/* A 12-byte key identifies a player across slot changes. */
typedef dword t_player_key[3];

class c_simulation_world_state;
class c_simulation_view;
struct s_network_observer;

/* This 0x4cd0-byte record holds the last game results sent or received for the view. The authority
   sends changes while active is set. A client accepts changes while is_receiving_results is set. */
struct s_simulation_view_baseline
{
	c_simulation_view *view;
	bool is_stale;
	bool active;
	bool is_receiving_results;
	byte unknown07;
	long sequence;
	s_game_results_snapshot state;
	long time;
};

/* Only distributed games allocate replication data for each view. */
struct s_simulation_view_data
{
	byte unknown00[0x30];
	byte handles[8];	/* The c_replication_entity_channel in replication_entity_channel.h starts here. */
	byte is_entity_channel_initialized;
	bool can_send_entities;
	bool has_entity_allocation_error;
	byte unknown3b[0x5079 - 0x3b];
	bool has_event_allocation_error;
	byte unknown507a[0x6060 - 0x507a];
	s_simulation_view_baseline baseline;
};

/* What a view connects. The type names the other machine. A synchronous game sends every machine the actions of
   all players for each tick, a distributed one sends clients the state of its objects. */
enum e_simulation_view_type
{
	_view_unused = 0,
	_view_synchronous_authority = 1,
	_view_synchronous_client = 2,
	_view_distributed_authority = 3,
	_view_distributed_client = 4
};

/* How far a view is. The two machines must agree on a state ID before it can become established or
   synchronized. */
enum e_simulation_view_state
{
	_view_inactive = 0,
	_view_handshake = 1,
	_view_established = 2,
	_view_start_transfer = 3,
	_view_wait_for_delivery = 4,
	_view_synchronized = 5
};

/* Why a view gave up. The host closes it, a client leaves the game. */
enum e_simulation_view_failure
{
	_view_failure_none,
	_view_failure_connection_closed,
	_view_failure_out_of_sync,
	_view_failure_send_limit,              /* the game state was sent too often without success */
	_view_failure_stalled,                 /* the client held up the game for too long */
	_view_failure_join_data,               /* no room for it, or it is damaged */
	_view_failure_restarted,               /* the other machine began anew */
	_view_failure_invalid_state,
	_view_failure_missing_player,          /* the client does not know a player that the host confirmed */
	_view_failure_no_memory_for_entities,
	_view_failure_no_memory_for_events,
	_view_failure_results_gap              /* an update of the game results is missing */
};

class c_simulation_view
{
public:
	word unknown00;
	short type;                     /* an e_simulation_view_type */
	long datum_index;
	s_simulation_view_data *data;
	c_simulation_world_state *world;
	long world_index;
	s_machine_address address;
	byte unknown1a[2];
	long machine_index;
	s_network_observer *observer;
	long channel_index;
	long failure_reason;            /* an e_simulation_view_failure. The first one stays */
	long state;                     /* an e_simulation_view_state */
	long state_id;
	long remote_state;
	long remote_id;
	long connection_index;
	long local_sequence;
	byte connection_callback[0x75 - 0x44];
	byte is_established;
	byte unknown76[2];
	bool is_synchronized;
	byte unknown79[3];
	dword player_mask;
	long last_action_sequence;
	long last_acknowledged_update;
	bool is_stalling;
	byte unknown89[3];
	long stall_start_time;
	long state_send_attempt_count;
	byte *buffer;
	long buffer_size;
	s_ring_buffer join_queue;       /* what a joining client still has to get, in buffer */
	long queued_chunk_count;
	long next_action_sequence;

	void initialize(long datum_index_, short type_, s_simulation_view_data *data_,
		const s_machine_address *address_, long machine_index_);
	bool channel_is_backed_up(void);
	void set_state(long state, long id);
	void fail(long reason);
	void update_established(void);
	void release_buffer(void);
	void detach(void);
	void set_stalling(bool stalling);
	bool has_pending_entity(void);
	bool join_data_is_delivered(void);
	void update_baseline(void);
	bool update_player_mask(dword player_mask, dword valid_mask, const t_player_key *keys);
	void send_player_update(dword controller_mask, const struct s_simulation_player_state *states);
	bool handle_player_update(bool is_out_of_sync, long action_sequence, long acknowledged_update,
		dword controller_mask, const struct s_simulation_player_state *states);
	bool handle_establishment(long new_state, long new_id);
	bool join_data_begin(long starting_update_number);
	bool join_data_receive(long offset, const void *compressed_bytes, long size);
	bool baseline_update(long id, long sequence, const struct s_game_results_update *update);

	bool established(void) const
	{
		return connection_index != NONE && is_established;
	}
};

/* Each tick stores a player's action as the 0x5c bytes of an s_player_action. */
struct s_simulation_player_state
{
	dword data[0x17];
};

/* Each 0x88-byte player record holds the last action and its game time in state_time. */
struct s_simulation_world_player
{
	long player_index;
	long datum_index;
	long control_mode;
	dword key[3];
	byte machine[0x20 - 0x18];
	long world;
	bool is_invalidated;
	bool is_confirmed;
	byte unknown26[2];
	long state_time;
	s_simulation_player_state state;
};

/* Each 0x90-byte actor record holds the last control state and its game time. */
struct s_simulation_world_actor
{
	long actor_index;
	long unit_index;
	long world;
	byte unknown0c[4];
	long time;
	dword state[0x1f];
};

/* Each 0xb4-byte collection entry stores the player's properties in configuration. */
struct s_simulation_owner_player
{
	dword key[3];
	bool has_left_game;
	byte unknown0d[3];
	long time;			/* This is the game time when the player left, or NONE. */
	s_machine_address machine;
	byte unknown1a[2];
	long controller_index;
	long gamepad_index;
	dword configuration[0x24];
};

/* The watcher marks occupied slots in player_mask. See simulation_player_updates.cpp. */
struct s_simulation_player_collection
{
	dword player_mask;
	s_simulation_owner_player players[16];
};

enum
{
	_player_change_leave = 0,
	_player_change_swap = 1,
	_player_change_remove = 2,
	_player_change_add = 3,
	_player_change_configuration = 4,
	k_player_change_type_count = 5
};

enum { k_tick_player_update_capacity = 64 };

struct s_simulation_player_update
{
	long player_index;
	dword key[3];
	long type;
	s_machine_address machine;
	byte unknown1a[2];
	long controller_index;
	long gamepad_index;
	bool has_left_game;
	byte unknown25[3];
	dword configuration[0x24];
	long other_player_index;
	dword other_key[3];
};

/* The masks select the players and actors with input this tick. Only the player actions
   travel in a synchronous update. */
struct s_simulation_tick_controls
{
	union { long tick_sequence; dword tick_sequence_bits; };
	union { bool running; byte running_byte; };
	byte unknown05[3];
	dword player_mask;
	s_player_action actions[16];
	dword actor_mask;
	long actor_indices[16];
	dword actor_states[16][0x1f];
};
CHECK_SIZE(s_simulation_tick_controls, 0xdd0);
CHECK_OFFSET(s_simulation_tick_controls, tick_sequence, 0);
CHECK_OFFSET(s_simulation_tick_controls, running, 4);
CHECK_OFFSET(s_simulation_tick_controls, player_mask, 8);
CHECK_OFFSET(s_simulation_tick_controls, actions, 0xc);
CHECK_OFFSET(s_simulation_tick_controls, actor_mask, 0x5cc);
CHECK_OFFSET(s_simulation_tick_controls, actor_indices, 0x5d0);
CHECK_OFFSET(s_simulation_tick_controls, actor_states, 0x610);

/* A client checks the sequence, time and seed before applying the queued tick. */
struct s_simulation_block_data : s_simulation_tick_controls
{
	bool has_machine_changes;
	byte unknowndd1[3];
	s_simulation_machine_list machine_list;
	union { long player_update_count; dword player_update_count_bits; };
	s_simulation_player_update player_updates[k_tick_player_update_capacity];
	bool run_save_callbacks;
	byte unknown403d[3];
	union { long game_time; dword game_time_bits; };
	dword random_seed;
};
CHECK_SIZE(s_simulation_player_update, 0xc8);
CHECK_SIZE(s_simulation_block_data, 0x4048);
CHECK_OFFSET(s_simulation_block_data, has_machine_changes, 0xdd0);
CHECK_OFFSET(s_simulation_block_data, machine_list, 0xdd4);
CHECK_OFFSET(s_simulation_block_data, player_update_count, 0xe38);
CHECK_OFFSET(s_simulation_block_data, player_updates, 0xe3c);
CHECK_OFFSET(s_simulation_block_data, run_save_callbacks, 0x403c);
CHECK_OFFSET(s_simulation_block_data, game_time, 0x4040);
CHECK_OFFSET(s_simulation_block_data, random_seed, 0x4044);

struct s_simulation_block
{
	s_simulation_block_data data;
	s_simulation_block *next;
};

class c_network_game_session;

/* The simulation watcher (g_simulation_session_tracker), which the world belongs to. It follows the session
   and knows the machines in the game (machine_mask and machine_addresses) and the players. */
struct s_simulation_world_owner
{
	byte unknown00[4];
	c_simulation_world_state *world;
	union { byte observer[4]; s_network_observer *channel_monitor; };
	c_network_game_session *session;
	long machine_update_number;
	long membership_version;
	long player_update_number;
	long machine_mask;
	long local_member_index;
	dword machine_addresses[0x18];
	bool has_machine_changes;
	byte unknown85[3];
	s_simulation_player_collection players;
	long checked_machine_mask;
	dword checked_machine_addresses[0x18];
	bool needs_player_acknowledgment;
};

void simulation_player_collection_apply_update(s_simulation_player_collection *collection, const s_simulation_player_update *update);

dword simulation_player_collection_get_active_mask(const s_simulation_player_collection *collection);
bool simulation_watcher_player_valid(long player_index, const s_simulation_world_owner *watcher, const t_player_key *key);
bool simulation_world_player_valid(long player_index, c_simulation_world_state *world, const t_player_key *key);
dword simulation_world_get_confirmed_players(c_simulation_world_state *world);
bool simulation_watcher_get_players(s_simulation_world_owner *watcher, long *machine_mask, dword *player_mask, dword *in_game_mask, dword *machine_addresses, t_player_key *keys, bool force);

void simulation_world_store_remote_actions(c_simulation_world_state *world, s_machine_address *address, dword controller_mask, const s_simulation_player_state *states);
void simulation_world_view_established(c_simulation_world_state *world, c_simulation_view *view, bool established);
void simulation_world_view_synchronized(c_simulation_world_state *world, c_simulation_view *view, bool synchronized);
void simulation_view_baseline_set_active(s_simulation_view_baseline *baseline, bool active);
void simulation_view_baseline_send(s_simulation_view_baseline *baseline);
void simulation_view_baseline_update(s_simulation_view_baseline *baseline);
void __stdcall simulation_view_buffer_disposed(byte *buffer, c_simulation_view *view);
void simulation_world_disconnect(c_simulation_world_state *world);

#include "simulation_entity_table.h"

struct s_replication_event_queue;
struct s_simulation_event_definitions;

/* The event dispatcher, with the world, the queue, the definitions and the entities it works with. */
struct s_event_distribution
{
	void *vtable;
	bool initialized;
	byte unknown05[3];
	c_simulation_world_state *world;
	s_replication_event_queue *owner;
	s_simulation_event_definitions *definitions;
	c_simulation_entity_database *entities;
};

/* A distributed world tracks event senders and replicated entities. The entity table records
   which machines know each entity (replication_entity_channel.h). */
struct s_simulation_distribution
{
	byte entities[0x2048];            /* an s_replication_entity_table */
	byte event_queue[0x2098 - 0x2048];       /* an s_replication_event_queue */
	c_simulation_entity_database replicated_entries;
	s_event_distribution events;
};
CHECK_OFFSET(s_simulation_distribution, replicated_entries, 0x2098);
CHECK_OFFSET(s_simulation_distribution, events, 0xa0ac);

/* The world role is derived from the simulation mode in simulation_world_initialize.
   Each network mode has a different number from its corresponding role. */
enum
{
	_world_unused = 0,
	_world_local = 1,
	_world_synchronous_authority = 2,
	_world_synchronous_client = 3,
	_world_distributed_authority = 4,
	_world_distributed_client = 5
};

class c_simulation_world_state
{
public:
	c_simulation_world_state();
	s_simulation_world_owner *owner;
	s_simulation_distribution *distribution;
	long state;
	byte has_local_address;
	s_machine_address local_address;
	byte unknown13;
	long local_member_index;
	long connection_state;
	long connection_state_time;
	long joining_machine_mask;
	bool can_run_ticks;
	bool is_catching_up;
	byte unknown26[2];
	long expected_tick_sequence;
	bool is_out_of_sync;
	byte unknown2d;
	byte save_sync_pending;
	byte views_created;
	long failed_join_count;
	long recovery_start_time;
	long next_state_id;
	long view_count;
	c_simulation_view *views[15];
	s_simulation_world_player players[16];
	s_simulation_world_actor actors[16];
	byte is_join_state_prepared;
	byte unknown11fd[3];
	long buffer_size;
	byte *buffer;
	long last_send_failure_time;
	long first_queued_update;
	long last_queued_update;
	long block_count;
	s_simulation_block *first_block;
	s_simulation_block *last_block;

	void clear_players(void);
	void clear_actors(void);
};

CHECK_OFFSET(c_simulation_world_state, local_member_index, 0x14);
CHECK_OFFSET(c_simulation_world_state, last_send_failure_time, 0x1208);
CHECK_OFFSET(s_simulation_world_owner, channel_monitor, 8);

/* Only the low 16 bits select the player slot. The lookup does not check the salt. */
static __forceinline s_simulation_world_player *world_player_get(c_simulation_world_state *world, long player_index)
{
	s_simulation_world_player *result = NULL;
	long index = player_index & 0xffff;
	if (index >= 0 && index < sizeof(world->players) / sizeof(world->players[0]))
	{
		s_simulation_world_player *player = &world->players[index];
		if (player->player_index != NONE)
			result = player;
	}
	return result;
}

/* Only a synchronous client (state 3) can receive join data here. While receiving, buffer_size counts
   bytes received so far and is NONE otherwise. The repeated tests match the original's code. */
inline bool world_receiving_join_data(c_simulation_world_state *world)
{
	bool result = false;
	long state = world->state;
	if (state && (state == _world_synchronous_client || state == _world_distributed_client) && state != _world_distributed_authority && state != _world_distributed_client)
		result = world->buffer_size != NONE;
	return result;
}

bool world_buffer_allocate(c_simulation_world_state *world);
bool world_buffer_append(c_simulation_world_state *world, long size, const void *data, long offset);
bool world_buffer_complete(c_simulation_world_state *world, long size);
void simulation_world_update_queue_clear(c_simulation_world_state *world);
void simulation_world_set_catching_up(c_simulation_world_state *world, bool catch_up);

#endif
