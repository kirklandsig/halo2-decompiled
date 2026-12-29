/* The records of the simulation world, which keeps the machines of a game in step.
   Start with c_simulation_world_state (g_simulation_shared_game), which has the players, the actors, the views of
   the remote machines and the queue of ticks. Each c_simulation_view stands for one remote machine.
   s_simulation_block_data holds one tick. The watcher, s_simulation_world_owner, follows the members of the network
   session. Distributed worlds also track which entities each machine knows about (s_simulation_distribution). */

#ifndef SIMULATION_VIEW_RECORDS_H
#define SIMULATION_VIEW_RECORDS_H

#include "base_definitions.h"
#include "machine_address.h"
#include "player_action.h"
#include "player_datum.h"
#include "unit_control_input.h"
#include "simulation_entity_table.h"
#include "simulation_world_and_updates.h"
#include "simulation_position_encoding.h"
#include "game_results_snapshot.h"
#include "ring_buffer_record.h"

/* The type names the remote machine's role. Synchronous games send player actions every tick.
   Distributed games send changes to individual entities. */
enum e_simulation_view_type
{
	_view_unused = 0,
	_view_synchronous_authority = 1,
	_view_synchronous_client = 2,
	_view_distributed_authority = 3,
	_view_distributed_client = 4
};

/* The steps by which the machine of a view joins the game. Both machines must agree on the ID before the
   view counts as established or synchronized. */
enum e_simulation_view_state
{
	_view_inactive = 0,
	_view_handshake = 1,
	_view_established = 2,
	_view_start_transfer = 3,
	_view_wait_for_delivery = 4,
	_view_synchronized = 5
};

/* Why a view failed. The watcher can replace a failed view or try to reconnect to the host. */
enum e_simulation_view_failure
{
	_view_failure_none,
	_view_failure_connection_closed,
	_view_failure_out_of_sync,
	_view_failure_send_limit,              /* the host exhausted its attempts to queue the saved game */
	_view_failure_stalled,                 /* the client held up the game for too long */
	_view_failure_join_data,               /* no room for it, or it is damaged */
	_view_failure_restarted,               /* the other machine began anew */
	_view_failure_invalid_state,
	_view_failure_missing_player,          /* the client does not know a player that the host confirmed */
	_view_failure_no_memory_for_entities,
	_view_failure_no_memory_for_events,
	_view_failure_results_gap              /* a nonzero results sequence number arrived out of order */
};

/* The role of this machine in the world (c_simulation_world_state::role). Synchronous and distributed are the two
   kinds of network game (see the view types). simulation_world_initialize derives the role from the simulation mode,
   whose numbers are different. */
enum
{
	_world_unused = 0,
	_world_local = 1,
	_world_synchronous_authority = 2,
	_world_synchronous_client = 3,
	_world_distributed_authority = 4,
	_world_distributed_client = 5
};

/* What an s_simulation_player_update does to a player slot. */
enum
{
	_player_change_leave = 0,
	_player_change_swap = 1,
	_player_change_remove = 2,
	_player_change_add = 3,
	_player_change_configuration = 4,
	k_player_change_type_count = 5
};

/* What one tick can hold, and the sizes of the records that are copied word by word. */
enum
{
	k_tick_player_update_capacity = 64,
	k_tick_actor_capacity = 16,
	k_actor_state_words = sizeof(s_unit_control_input) / sizeof(dword),
	k_player_configuration_words = sizeof(s_player_settings_block) / sizeof(dword),
	k_machine_address_words = k_machine_mask_bits * sizeof(s_machine_address) / sizeof(dword)
};

/* A 12-byte key identifies a player across slot changes. */
typedef dword t_player_key[s_player_datum::k_key_words];

class c_network_game_session;
struct s_network_observer;

/* A distributed view keeps the last results sent by the host or accepted by the client. */
struct s_simulation_view_baseline
{
	c_simulation_view *view;
	bool is_stale;  /* A gap in the received sequence fails the view at the next check. */
	bool active;  /* The host checks for changes while active. */
	bool is_receiving_results;  /* The client accepts updates while established. */
	byte unknown07;
	long sequence;  /* Next number to send or expect for this view ID. */
	s_game_results_snapshot state;
	long time;  /* Network time of the last send check in milliseconds, or NONE before the first. */
};

/* Each distributed view slot contains the packet client, its channels, the relevance source and
   the results baseline. The relevance source rates updates by distance and where the remote
   players are looking. The view checks the entity and event channels for allocation failures.
   See c_replication_view_storage in simulation_event_dispatch_and_controls.h for the fields
   between and around the two allocation error flags. */
struct s_simulation_view_data
{
	byte slot_and_packet_client[0x30];
	byte entity_channel_header[8];  /* The virtual table and child_index of the view's c_replication_entity_channel. */
	byte is_entity_channel_initialized;
	bool can_send_entities;
	bool has_entity_allocation_error;
	byte entity_channel_tail_and_event_header[0x5079 - 0x3b];
	bool has_event_allocation_error;
	byte event_tail_controls_and_relevance[0x6060 - 0x507a];
	s_simulation_view_baseline baseline;
};

/* One entry in g_simulation_views connects the world to another machine. The host keeps a view
   of each client. A client follows the host through its authority view. */
class c_simulation_view
{
public:
	word salt;  /* Set by the view pool when the slot is allocated. */
	short type;                     /* an e_simulation_view_type */
	long datum_index;  /* Handle in the view pool, shared with data when present. */
	s_simulation_view_data *data;
	c_simulation_world_state *world;
	long world_index;  /* Slot in world->views, or NONE while detached. */
	s_machine_address address;
	byte unknown1a[2];
	long machine_index;  /* Remote member in the session. */
	s_network_observer *observer;
	long channel_index;  /* Index in the network observer, or NONE when closed. */
	long failure_reason;            /* an e_simulation_view_failure. The first one stays */
	long state;                     /* an e_simulation_view_state */
	long state_id;  /* Host-assigned ID for the local state, or NONE while inactive or in the handshake. */
	long remote_state;  /* State and ID last announced by the other machine. */
	long remote_id;
	long connection_index;  /* Link connection, or NONE when closed. */
	long local_sequence;  /* Connection sequence when the channel opened. */
	byte connection_callback[0x75 - 0x44];  /* Storage for the connection callback up to is_established. */
	/* The host assigns state_id before the client confirms it. Both ends must reach _view_established
	   with the same ID before the connection allows all registered handlers to read and write
	   packets. Until then, only handlers with the packet flag take part. */
	byte is_established;
	byte unknown76[2];
	bool is_synchronized;
	byte unknown79[3];
	dword player_mask;  /* Players this client acknowledges with matching keys. */
	long last_action_sequence;  /* Last accepted input from the client, or NONE. */
	long last_acknowledged_update;  /* Last host tick the client has acknowledged, or NONE. */
	bool is_stalling;
	byte unknown89[3];
	long stall_start_time;  /* Network time in milliseconds when the client began holding up ticks. */
	long state_send_attempt_count;
	byte *buffer;
	long buffer_size;  /* Capacity of the outgoing join queue in bytes. */
	s_ring_buffer join_queue;       /* what a joining client still has to get, in buffer */
	long queued_chunk_count;  /* Includes the starting tick and the empty end marker. */
	long next_action_sequence;  /* Next input number to send to the host. */

	/* Records the remote machine and starts inactive, without a world or channel. */
	void initialize(long datum_index_, short type_, s_simulation_view_data *data_,
		const s_machine_address *address_, long machine_index_);

	/* True if game results have to wait or the channel is closed. */
	bool channel_is_backed_up(void);

	/* Announces a change or fails the view on an invalid transition. Inactive and handshake
	   require NONE. Establishment accepts any nonnegative ID. Transfer, delivery and
	   synchronization must advance one state at a time with the same ID. */
	void set_state(long new_state, long id);

	/* Makes the view inactive and keeps the first reason until the channel reopens. */
	void fail(long reason);

	/* Checks both states and IDs and tells the world when establishment or synchronization changes. */
	void update_established(void);

	/* Returns the outgoing join queue to the texture cache if the view still holds it. */
	void release_buffer(void);

	/* Releases any synchronous client queue and removes the view from its world. */
	void detach(void);

	/* Records whether the client is holding up the host and when the stall begins.
	   Fails the view if the client is still stalling after at least two seconds. */
	void set_stalling(bool stalling);

	/* Returns true while sending is enabled and the joining client has yet to acknowledge creation
	   of an entity whose definition marks it required_for_join. This includes creations the host
	   has yet to send. */
	bool has_pending_entity(void);

	/* Returns true when the view has finished delivering the join data. In a synchronous game
	   the queue must be empty or absent. In a distributed game has_pending_entity must be false. */
	bool join_data_is_delivered(void);

	/* Checks distributed views for allocation failures and gaps in results before sending changes. */
	void check_failures_and_send_results(void);

	/* Updates the player mask and returns true if the view is established and handles the message.
	   Returns false until established. Keeps slots in both the client's occupied and active masks
	   whose keys match the world and watcher. Missing confirmed players fail a distributed view
	   from transfer onward and a synchronous client view from synchronization onward.
	   The message still counts as handled in either case. */
	bool update_player_mask(dword occupied_mask, dword active_mask, const t_player_key *keys);

	/* Sends the selected users' actions and acknowledges the tick before expected_tick_sequence.
	   Sends nothing until the view is synchronized. Newer ticks may still be waiting in the queue. */
	void send_player_update(dword user_mask, const struct s_simulation_player_state *states);

	/* Checks a synchronous client's input and returns true for an out-of-sync report or a message
	   with valid action and tick sequences. An out-of-sync report fails the view.
	   Otherwise, returns false if either sequence goes backward or the client acknowledges
	   a future tick. Only a running world stores the sequences and input. */
	bool handle_player_update(bool is_out_of_sync, long action_sequence, long acknowledged_update,
		dword user_mask, const struct s_simulation_player_state *states);

	/* Records the other machine's state and ID and returns true even if the handshake fails.
	   The host leads and the client follows its ID. Without a world or connection, returns false
	   and records neither value. */
	bool handle_establishment(long new_state, long new_id);

	/* Starts receiving a save and returns true when the joining client has a buffer and a starting tick.
	   A synchronous client clears its tick queue and resumes at starting_update_number.
	   Returns false outside the join or during another transfer. Failure to allocate the buffer
	   fails the view and returns false. */
	bool join_data_begin(long starting_update_number);

	/* Returns true if the client appends the next compressed bytes in order or successfully
	   unpacks the completed save. Zero size ends the save with the total byte count in offset.
	   Returns false outside a transfer. A failed append or load fails the view and returns false. */
	bool join_data_receive(long offset, const void *compressed_bytes, long size);

	/* Returns true if it applies the results update or ignores one with an older view ID.
	   An applied update changes the view's baseline and loads the results into the game.
	   Newer IDs return false. For the current ID, returns false unless receiving results.
	   Sequence zero restarts numbering. Any other unexpected sequence returns false and
	   marks the results stale for the next view check. */
	bool apply_results_update(long id, long sequence, const struct s_game_results_update *update);

	bool established(void) const
	{
		return connection_index != NONE && is_established;
	}
};

/* A view sends one action per selected user. The world caches the same words for the player. */
struct s_simulation_player_state
{
	dword data[sizeof(s_player_action) / sizeof(dword)];
};

/* The world stores a player action as words. s_simulation_controller in simulation_controller_action.h
   reads the same slot with a typed action, machine address and world pointer. */
struct s_simulation_world_player
{
	long player_index;  /* Slot number, or NONE when vacant. */
	long datum_index;  /* Handle in g_player_records. */
	long control_mode;  /* See simulation_controller_action.h. */
	t_player_key key;
	byte machine[0x20 - 0x18];  /* Machine address followed by two unused bytes. */
	long world;  /* Address of the owning world, zero when the slot is vacant. */
	bool is_invalidated;  /* The watcher prevents confirmation when the player leaves. */
	bool is_confirmed;  /* On the host, the watcher and each client view counted by
		simulation_world_get_shared_players know the player. Set from the start on a client. */
	byte unknown26[2];
	long state_time;  /* Game tick of the last action, or NONE before any input. */
	s_simulation_player_state action;
};

/* The world reuses an actor's last unit controls until they expire. */
struct s_simulation_world_actor
{
	long actor_slot_index;  /* This slot's number, or NONE when vacant. The AI's actor index is a different one. */
	long unit_index;  /* Object that receives the controls. */
	long world;  /* Address of the owning world, zero when the slot is vacant. */
	byte unused0c[4];  /* The constructor clears only the first byte. None are read. */
	long time;  /* Game tick of the last controls, or NONE until set. */
	dword state[k_actor_state_words];  /* The controls, an s_unit_control_input. */
};

/* The watcher keeps a departed player's key and departure tick until the slot is removed. */
struct s_simulation_watcher_player
{
	t_player_key key;
	bool has_left_game;
	byte unknown0d[3];
	long time;			/* Game tick of departure, or NONE while playing. */
	s_machine_address machine;
	byte unknown1a[2];
	long user_index;        /* User slot on the machine, 0 to 3 or NONE. */
	long controller_index;  /* Physical controller, 0 to 3 or NONE. */
	dword configuration[k_player_configuration_words];  /* Submitted player settings. */
};

/* The watcher marks all occupied slots in player_mask, including players who have left. */
struct s_simulation_player_collection
{
	dword player_mask;
	s_simulation_watcher_player players[k_variant_player_limit];
};

/* The watcher puts one change in the tick for each departure, swap, removal, addition or
   settings change. A swap carries both keys, with a zero key for an empty slot. */
struct s_simulation_player_update
{
	long player_index;
	t_player_key key;
	long type;  /* _player_change_leave through _player_change_configuration */
	s_machine_address machine;
	byte unknown1a[2];
	long user_index;        /* User slot on the machine, 0 to 3 or NONE. */
	long controller_index;  /* Physical controller, 0 to 3 or NONE. */
	bool has_left_game;
	byte unknown25[3];
	dword configuration[k_player_configuration_words];  /* Submitted player settings. */
	long other_player_index;
	t_player_key other_key;
};
CHECK_SIZE(s_simulation_player_update, 0xc8);

/* The masks select the players and actors with input this tick. A synchronous update sends
   the tick sequence, player mask and selected player actions. The running flag and actor
   controls stay local. */
struct s_simulation_tick_controls
{
	union
	{
		long tick_sequence;
		dword tick_sequence_bits;
	};
	union
	{
		bool running;
		byte running_byte;
	};
	byte unknown05[3];
	dword player_mask;
	s_player_action actions[k_variant_player_limit];
	dword actor_mask;
	long actor_indices[k_tick_actor_capacity];  /* Unit object index for each selected actor. */
	dword actor_states[k_tick_actor_capacity][k_actor_state_words];
};
CHECK_SIZE(s_simulation_tick_controls, 0xdd0);
CHECK_OFFSET(s_simulation_tick_controls, tick_sequence, 0);
CHECK_OFFSET(s_simulation_tick_controls, running, 4);
CHECK_OFFSET(s_simulation_tick_controls, player_mask, 8);
CHECK_OFFSET(s_simulation_tick_controls, actions, 0xc);
CHECK_OFFSET(s_simulation_tick_controls, actor_mask, 0x5cc);
CHECK_OFFSET(s_simulation_tick_controls, actor_indices, 0x5d0);
CHECK_OFFSET(s_simulation_tick_controls, actor_states, 0x610);

/* The authority adds roster changes to the controls. A synchronous client checks the tick
   number, game time and random seed before applying the update. */
struct s_simulation_block_data : s_simulation_tick_controls
{
	bool has_machine_changes;  /* Apply machine_list before the player updates. */
	byte unknowndd1[3];
	s_simulation_machine_list machine_list;
	union
	{
		long player_update_count;
		dword player_update_count_bits;
	};
	s_simulation_player_update player_updates[k_tick_player_update_capacity];
	bool run_save_callbacks;  /* Tells clients to run the save callbacks this tick. */
	byte unknown403d[3];
	union
	{
		long game_time;  /* Game ticks at the start of the update. */
		dword game_time_bits;
	};
	dword random_seed;
};
CHECK_SIZE(s_simulation_block_data, 0x4048);
CHECK_OFFSET(s_simulation_block_data, has_machine_changes, 0xdd0);
CHECK_OFFSET(s_simulation_block_data, machine_list, 0xdd4);
CHECK_OFFSET(s_simulation_block_data, player_update_count, 0xe38);
CHECK_OFFSET(s_simulation_block_data, player_updates, 0xe3c);
CHECK_OFFSET(s_simulation_block_data, run_save_callbacks, 0x403c);
CHECK_OFFSET(s_simulation_block_data, game_time, 0x4040);
CHECK_OFFSET(s_simulation_block_data, random_seed, 0x4044);

/* One tick waiting in the synchronous client's queue, oldest first. */
struct s_simulation_block
{
	s_simulation_block_data data;
	s_simulation_block *next;
};

/* The watcher (g_simulation_session_tracker) tracks the session roster and passes changes to the world. */
struct s_simulation_world_owner
{
	byte vtable[sizeof(void *)];  /* c_lifecycle_watcher in network_lifecycle.h */
	c_simulation_world_state *world;
	s_network_observer *observer;
	c_network_game_session *session;
	long machine_update_number;  /* Session change count last applied to machines, or NONE. */
	long membership_version;  /* Version of the member list last applied to machines, or NONE. */
	long player_update_number;  /* Session change count last applied to players, or NONE to check again. */
	long machine_mask;
	long local_member_index;  /* NONE until the local address is found. */
	dword machine_addresses[k_machine_address_words];
	bool has_machine_changes;  /* The next tick takes the new list. */
	byte unknown85[3];
	s_simulation_player_collection players;
	long checked_machine_mask;  /* Machines against which the watcher last checked departures. */
	dword checked_machine_addresses[k_machine_address_words];
	bool needs_player_acknowledgment;  /* A client still has to tell the host which players it knows. */
};

struct s_replication_event_queue;
struct s_simulation_event_definitions;

/* The distributed world's event dispatcher, also read as c_simulation_event_dispatcher. */
struct s_event_distribution
{
	void *vtable;
	bool initialized;
	byte unknown05[3];
	c_simulation_world_state *world;
	s_replication_event_queue *queue;
	s_simulation_event_definitions *definitions;
	c_simulation_entity_database *entity_store;
};

/* What a distributed world adds for its entities and events. entity_table records which machines know each entity
   (replication_entity_channel.h). entity_store holds the entities themselves: the type, creation data and state of
   each (simulation_entity_table.h). event_queue holds the events that wait to be sent, and events is their dispatcher.
   Initialization constructs the objects in s_simulation_distribution_storage. Disposal uses only their virtual
   tables, in s_simulation_distribution_dispatchers. */
struct s_simulation_distribution
{
	byte entity_table[0x2048];               /* an s_replication_entity_table */
	byte event_queue[0x2098 - 0x2048];       /* an s_replication_event_queue */
	c_simulation_entity_database entity_store;
	s_event_distribution events;
};
CHECK_OFFSET(s_simulation_distribution, entity_store, 0x2098);
CHECK_OFFSET(s_simulation_distribution, events, 0xa0ac);

/* The local simulation world owns the remote views, control slots and queue of incoming ticks. */
class c_simulation_world_state
{
public:
	c_simulation_world_state();

	s_simulation_world_owner *watcher;  /* g_simulation_session_tracker */
	s_simulation_distribution *distribution;  /* Null unless the game is distributed. */
	long role;  /* _world_unused through _world_distributed_client */
	byte has_local_address;  /* The watcher has supplied local_address. */
	s_machine_address local_address;
	byte unknown13;
	long local_member_index;  /* NONE until the local machine is known. */
	long connection_state;  /* _world_connection_* in simulation_world_and_updates.h */
	long connection_state_time;  /* Network time in milliseconds, used for join timeouts. */
	long joining_machine_mask;  /* Machines the host waits for at the start. */
	bool can_run_ticks;
	bool is_catching_up;
	byte unknown26[2];
	long expected_tick_sequence;  /* Next tick to produce or consume. */
	bool is_out_of_sync;
	byte unknown2d;
	byte save_sync_pending;  /* The authority requests save callbacks on the next running tick. */
	byte view_creation_enabled;  /* Allows the watcher to open views on established channels. */
	long failed_join_count;
	long recovery_start_time;  /* Network time in milliseconds when recovery began. */
	long next_state_id;  /* ID the host will assign when both ends reach the handshake. */
	long view_count;
	c_simulation_view *views[k_machine_mask_bits - 1];  /* One per remote machine. */
	s_simulation_world_player players[k_variant_player_limit];
	s_simulation_world_actor actors[k_tick_actor_capacity];
	byte is_join_state_prepared;
	byte unknown11fd[3];
	long buffer_size;  /* Compressed bytes received, or NONE outside a transfer. */
	byte *buffer;  /* Compressed game state borrowed from the texture cache. */
	long last_send_failure_time;  /* Network time in milliseconds of the last failed send attempt, or NONE. */
	long first_queued_update;  /* Next tick to take from the queue. */
	long last_queued_update;  /* Most recent tick added, one less than first_queued_update when empty. */
	long block_count;
	s_simulation_block *first_block;
	s_simulation_block *last_block;

	void clear_players(void);
	void clear_actors(void);
};

CHECK_OFFSET(c_simulation_world_state, local_member_index, 0x14);
CHECK_OFFSET(c_simulation_world_state, last_send_failure_time, 0x1208);
CHECK_OFFSET(s_simulation_world_owner, observer, 8);

/* Updates the watcher's roster. Swaps move keys and departure times while settings stay with the slot. */
void simulation_player_collection_apply_update(
	s_simulation_player_collection *collection, const s_simulation_player_update *update);

/* Returns the occupied slots whose players have not left. */
dword simulation_player_collection_get_active_mask(const s_simulation_player_collection *collection);

/* Returns true if the watcher slot holds a player with this key who has not left the game.
   The caller must supply a valid slot number. The function uses player_index directly. */
bool simulation_watcher_player_valid(
	long player_index, const s_simulation_world_owner *watcher, const t_player_key *key);

/* Returns true if the slot is occupied in the world, the player is active in the watcher
   and both records match the supplied key. The low 16 bits of player_index select the slot. */
bool simulation_world_player_valid(
	long player_index, c_simulation_world_state *world, const t_player_key *key);

/* Returns occupied slots marked confirmed. Clients mark their slots confirmed from the start. */
dword simulation_world_get_confirmed_players(c_simulation_world_state *world);

/* Returns true when it copies the machines, occupied and active player masks and keys
   and clears the acknowledgment request. Without a request or force, returns false
   and leaves the outputs untouched. */
bool simulation_watcher_get_players(s_simulation_world_owner *watcher, long *machine_mask, dword *player_mask,
	dword *in_game_mask, dword *machine_addresses, t_player_key *keys, bool force);

/* Stores actions for remote synchronous players at the current tick. The mask selects user slots at address. */
void simulation_world_store_remote_actions(c_simulation_world_state *world, s_machine_address *address,
	dword user_mask, const s_simulation_player_state *states);

/* Sends the client's player acknowledgment when the authority view becomes established.
   Establishing the view again or for the first time after losing authority also requests
   a game restart. */
void simulation_world_view_established(
	c_simulation_world_state *world, c_simulation_view *view, bool established);

/* Starts the joining client's world running when its authority view synchronizes. */
void simulation_world_view_synchronized(
	c_simulation_world_state *world, c_simulation_view *view, bool synchronized);

/* Starts a fresh results sequence for the host or client, or stops the exchange. */
void simulation_view_baseline_set_active(s_simulation_view_baseline *baseline, bool active);

/* Sends changed results until the final snapshot and records the time even if nothing changed. */
void simulation_view_baseline_send(s_simulation_view_baseline *baseline);

/* Checks for results at startup, on final scores and at intervals. A busy channel defers the send. */
void simulation_view_baseline_send_if_due(s_simulation_view_baseline *baseline);

/* Releases the synchronous client view's queue if the texture cache reclaimed its buffer. */
void __stdcall simulation_view_buffer_disposed(byte *buffer, c_simulation_view *view);

/* Disposes all views and moves an active world to the disconnected state. */
void simulation_world_disconnect(c_simulation_world_state *world);

/* Returns the occupied slot selected by the low 16 bits, or NULL. The high 16 bits hold the salt,
   which the pool assigns on allocation and can reuse after it wraps. The lookup ignores the salt,
   so an old handle can find a new player. */
static __forceinline s_simulation_world_player *world_player_get(c_simulation_world_state *world, long player_index)
{
	s_simulation_world_player *result = NULL;
	long index = player_index & k_player_slot_mask;
	if (index >= 0 && index < sizeof(world->players) / sizeof(world->players[0]))
	{
		s_simulation_world_player *player = &world->players[index];
		if (player->player_index != NONE)
			result = player;
	}
	return result;
}

/* Tells whether a synchronous client is receiving a save, which it is while buffer_size is not NONE.
   The repeated tests match the original's code. */
inline bool world_receiving_join_data(c_simulation_world_state *world)
{
	bool result = false;
	long role = world->role;
	if (role && (role == _world_synchronous_client || role == _world_distributed_client) &&
		role != _world_distributed_authority && role != _world_distributed_client)
		result = world->buffer_size != NONE;
	return result;
}

/* Returns true if it borrows a 256 KiB buffer from the texture cache and sets the incoming
   byte count to zero. */
bool world_buffer_allocate(c_simulation_world_state *world);

/* Appends the bytes to the incoming save and returns true if it copies them and advances the byte count.
   A transfer must be in progress. The size must be positive, the offset must equal the number of bytes
   already received and the new bytes must fit in the buffer. */
bool world_buffer_append(c_simulation_world_state *world, long size, const void *data, long offset);

/* Unpacks the incoming save into the game state and returns true only for a full game state.
   Requires exactly size compressed bytes. Releases the complete buffer after trying to load it.
   A bad save requests a map unload. */
bool world_buffer_complete(c_simulation_world_state *world, long size);

/* Frees queued ticks and resets the sequence range. */
void simulation_world_update_queue_clear(c_simulation_world_state *world);

/* Turns catch-up on or off. Turning it on runs all available ticks immediately. */
void simulation_world_set_catching_up(c_simulation_world_state *world, bool catch_up);

#endif
