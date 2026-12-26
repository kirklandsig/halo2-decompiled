/* What the packets of a distributed network game carry between two machines. A packet client fills and
   reads the packets for a view of another machine, through three channels: the entities
   (replication_entity_channel.h), the events and the controls of units. The event dispatcher and the
   relevance source serve the channels. */

#ifndef SIMULATION_EVENT_DISPATCH_AND_CONTROLS_H
#define SIMULATION_EVENT_DISPATCH_AND_CONTROLS_H

#include <xtl.h>
#include "base_definitions.h"
#include "network_configuration_records.h"
#include "machine_address.h"
#include "globals.h"
#include "bitstream.h"
#include "simulation_control.h"
#include "simulation_entity_identifier.h"

enum
{
	_payload_control = 9,
	_payload_motion = 10,
	_payload_entity_creation = 0xc,
	_payload_entity_state = 0xd,
	_payload_event = 0xe
};

struct s_replication_payload_item
{
	short size;
	short type;
	void *data;
};
CHECK_SIZE(s_replication_payload_item, 8);
CHECK_OFFSET(s_replication_payload_item, data, 4);

/* Each block holds one entity operation, event or control. For entities, definition_index is the
   operation and index is the first handle. For events they are the event type and NONE, and
   event_references starts with up to two handles. Controls use index for the unit's control slot.
   The payload items share storage with the raw words used by the event channel. */
struct s_replication_receive_block
{
	long definition_index;
	long index;
	byte event_references[0x34];
	long count;
	union
	{
		void *data[k_replication_payload_capacity * 2];
		s_replication_payload_item items[k_replication_payload_capacity];
	};
};
CHECK_SIZE(s_replication_receive_block, 0x80);
CHECK_OFFSET(s_replication_receive_block, items, 0x40);

/* An s_bitstream, of which only the bit position is used. */
struct s_replication_stream_cursor
{
	byte unknown00[0x10];
	long bit_position;
};

CHECK_OFFSET(s_replication_stream_cursor, bit_position, 0x10);

struct s_replication_event_node;

/* One of the channels that share the packets for a machine: events, entities or controls. For each packet the client
   asks the channels in turn what they have to send, and lets them write the items that matter most. The key of a packet
   is its sequence number. */
class c_view_replicator
{
public:
	virtual bool has_pending_work() { return false; }
	/* Offers items as s_replication_update_candidate, each with a priority and an estimate of its bits. */
	virtual long list_candidates(long observers, long max_count, void *entries) { return 0; }
	/* The bits to reserve for what ends the channel's part of a packet. */
	virtual long get_terminator_bits();
	/* Writes an item, but takes it back if fewer than reserved_bits would be left. */
	virtual void write_item(s_replication_event_node *node, long entity_operation, long observers, long key, s_bitstream *stream, long reserved_bits) {}
	virtual void write_terminator(long key, s_replication_stream_cursor *stream);
	/* Returns an e_replication_read_error. */
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count) { return 0; }
	virtual void apply_block(s_replication_receive_block *block) {}
	virtual void packet_delivered(void *key) {}
	virtual void packet_retired(long key, bool is_delivered) {}     /* the packet has arrived or is lost */
};

/* An item that a channel offers for the next packet. size is in bits. entity_operation is only used by the
   entity channel, for an e_replication_entity_message; the others give NONE. */
struct s_replication_update_candidate
{
	long channel_index;
	real priority;
	long size;
	long entity_operation;
	long index;
};

/* The relevance source (c_replication_relevance_source), as the control channel calls it. */
class c_control_relevance_source
{
public:
	virtual void collect_observers() {}
	virtual void get_update_interval(long control_index, long observers, real *relevance, long *update_interval) {}
};

enum
{
	k_player_control_count = 16,
	k_actor_control_count = 16,
	k_control_count = k_player_control_count + k_actor_control_count,
	/* sets of e_simulation_view_type */
	k_authority_view_mask = 0xa,
	k_synchronous_client_view_mask = 4,
	k_distributed_client_view_mask = 0x10,
	k_client_view_mask = 0x14,
	k_event_channel_count = 15
};

/* The channel of the controls and motions of units. Index 0 to 15 is the unit of a player, 16 to 31 that of
   an actor. active_mask and pending_motion_mask have the controls and motions that wait to be sent, the
   received masks those that arrived and were not taken yet. controls and motion_states serve both
   directions. times has when each index was last sent. */
class c_control_replicator : public c_view_replicator
{
public:
	c_control_replicator() : initialized(false) {}
	~c_control_replicator();
	virtual bool has_pending_work();
	virtual long list_candidates(long observers, long max_count, void *entries);
	virtual void write_item(s_replication_event_node *node, long entity_operation, long observers, long key, s_bitstream *stream, long reserved_bits);
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count);
	virtual void apply_block(s_replication_receive_block *block);

	void reset(c_control_relevance_source *new_source);
	bool take_received_control(long index, s_simulation_control_packet *packet);
	void set_pending_motion(long index, s_player_object_motion const *motion);

	long child_index;
	bool initialized;
	byte unknown09[3];
	c_control_relevance_source *source;
	dword active_mask;
	dword received_control_mask;
	s_simulation_control_packet controls[k_control_count];
	dword times[k_control_count];
	dword pending_motion_mask;
	dword received_motion_mask;
	s_player_object_motion motion_states[k_control_count];
};

enum
{
	k_event_entity_limit = 2        /* the entities that an event names */
};

/* An event as the dispatcher reads it, which is the start of an s_replication_event_node. handles has its
   entities. */
struct s_simulation_event_header
{
	long unknown00;
	long type;
	byte unknown08[8];
	long handles[k_event_entity_limit];
};

class c_replication_relevance_source;
struct s_replication_observer_set;

/* Tells whether an entity of this machine is marked for deletion. source belongs to the view of another machine. */
bool replication_entity_is_being_deleted(c_replication_relevance_source *source, long handle);

// These slots follow c_event_definition in event_definitions.h. The dispatcher skips the name slot.
class c_simulation_event_definition
{
public:
	virtual long event_type() { return 0; }
	virtual void event_name_slot() {}
	virtual long payload_size() { return 0; }
	virtual long entity_count() { return 0; }
	virtual bool allows_pending_deletion() { return false; }
	virtual bool applies_to_recipient(s_simulation_event_header *event, s_replication_observer_set *observers) { return false; }
	virtual void estimate_bits(s_simulation_event_header *event, s_replication_observer_set *observers, long *size) {}
	virtual real relevance(s_simulation_event_header *event, s_replication_observer_set *observers, long maximum_distance_bits) { return 0.0f; }
	virtual void describe(s_simulation_event_header *event, long observers, long maximum_distance_bits, long buffer_size, long buffer) {}
	virtual void encode(long data_size, long payload, long stream) {}
	virtual bool decode(long data_size, void *payload, void *stream) { return false; }
	virtual void apply(long entity_count, long entities, long data_size, void *payload) {}
};

/* The registry of definitions (s_simulation_definition_registry), of which this code uses the events. */
struct s_simulation_event_definitions
{
	byte unknown00[0x84];
	long count;
	c_simulation_event_definition *handlers[1];
};

#include "simulation_entity_table.h"

/* Pending events that can arrive during deletion keep the entity alive until they leave the queue. */
// Callers skip NONE. The full handle must match, including the salt.
inline s_simulation_entity *simulation_event_entity_try_get(c_simulation_entity_database *datums, long handle)
{
	return datums->entries[handle & k_entity_index_mask].identifier == handle ?
		&datums->entries[handle & k_entity_index_mask] : 0;
}

// The event queue calls these slots through c_replication_event_dispatch.
class c_simulation_event_dispatcher
{
public:
	virtual long decode_event(long event_type, long entity_references, long maximum_count,
		long *count, s_replication_payload_item *items, void *stream);
	virtual void apply_event(long event_type, long entity_references, long item_count, s_replication_payload_item *item);
	virtual void encode_event(long event_type, long data_size, long payload, long stream);
	virtual void release_entity_holds(s_simulation_event_header *event);
	virtual void rate_event(s_simulation_event_header *event, s_replication_observer_set *observers, real *priority, long *size);
	virtual void describe_event(s_simulation_event_header *event, long observers, long buffer_size, long buffer);

	byte world_binding[0xc];
	s_simulation_event_definitions *handlers;
	c_simulation_entity_database *datums;
};

/* The network time in milliseconds. It stands still while a frame sends its packets. */
inline long time_now()
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

struct s_replication_event_candidate;

/* Each queued event stores its type in definition_index and its start time in time. For each view,
   timeout limits the age in milliseconds before sending. Even with NONE, an irrelevant event can expire.
   The active_mask bits mark views awaiting delivery. The done_mask bits mark packets in flight by view. */
struct s_replication_event_node
{
	long has_started;
	long definition_index;
	long time;
	long timeout;
	long first_entity_index;
	long second_entity_index;
	void *data;
	long size;
	dword active_mask;
	dword done_mask;
	s_replication_event_node *next;
};

/* An event that the event channel offers for the next packet: an s_replication_update_candidate with a node
   in place of the index. */
struct s_replication_event_candidate
{
	long channel_index;
	real priority;
	long size;
	long entity_operation;
	s_replication_event_node *node;
};

/* The event dispatcher (c_simulation_event_dispatcher), as the event queue calls it. */
class c_replication_event_dispatch
{
public:
	virtual long decode_event(long type, dword *items, long count, long *produced, dword *data, s_bitstream *stream) { return 0; }
	virtual void apply_event(long type, dword *items, long count, dword *data) {}
	virtual void encode_event(long type, long size, void const *data, s_bitstream *stream) {}
	virtual void release_entity_holds(s_replication_event_node *node) {}
	virtual void rate_event(s_replication_event_node *node, long observers, real *priority, long *size) {}
};

class c_replication_event_channel;

/* The queue of the events that wait to be sent, shared by the views of all machines. */
struct s_replication_event_queue
{
	struct s_replication_entity_table *entities;
	c_replication_event_dispatch *manager;
	dword sender_mask;
	c_replication_event_channel *senders[k_event_channel_count];
	long count;
	s_replication_event_node *head;
};

void replication_node_remove(s_replication_event_queue *owner, s_replication_event_node *node);
s_replication_event_node *replication_node_free(s_replication_event_node *node, long flags);

/* The events that a packet carried. They are kept until the packet is known to have arrived or to be lost. */
struct s_replication_packet_event_link
{
	s_replication_event_node *node;
	s_replication_packet_event_link *next;
};

struct s_replication_packet_events
{
	long key;
	s_replication_packet_event_link *links;
	s_replication_packet_events *next;
};

/* The channel of the events. It sends events from the shared queue to one machine; view_index is the number of
   its view, the bit in the masks of the events. pending counts the events to be sent, in_flight_event_count
   those under way in a packet. */
class c_replication_event_channel : public c_view_replicator
{
public:
	c_replication_event_channel() : is_initialized(0) {}
	~c_replication_event_channel();
	virtual bool has_pending_work();
	virtual long list_candidates(long observers, long max_count, void *entries);
	virtual void write_item(s_replication_event_node *node, long entity_operation, long observers, long key, s_bitstream *stream, long reserved_bits);
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count);
	virtual void apply_block(s_replication_receive_block *block);
	virtual void packet_delivered(void *key);
	virtual void packet_retired(long key, bool is_delivered);

	void settle_packet_events(long key, bool is_delivered);

	long child_index;
	byte is_initialized;
	byte has_allocation_error;
	byte unknown0a[2];
	long view_index;
	s_replication_packet_events *requests;
	long request_count;
	s_replication_event_queue *owner;
	long delivered_event_count;
	long pending;
	long in_flight_event_count;
};

/* The connection's built-in client adds one bit to each packet. Its functions stand in the same order as those of
   c_connection_client in link_connection.cpp. The connection registers this client only for packets, so it is not told
   whether they arrive. */
class c_link_connection_own_client
{
public:
	virtual long unused_slot() { return 0; }
	virtual bool should_close(long) { return false; }
	virtual bool has_data(bool *is_reliable) { return false; }
	virtual long reserve_bits(long capacity, long available) { return 1; }
	virtual bool write_packet(long sequence, s_bitstream *out, long client_bits, long reserved_bits);
	virtual long read_packet(dword *sequence, s_bitstream *stream);
	virtual void message_delivered(void *packet_key) {}
	virtual void message_retired(long sequence, long was_delivered) {}
};

class c_replication_relevance_source;

/* The places of the three channels in a packet client. */
enum e_packet_channel
{
	_packet_channel_events,
	_packet_channel_entities,
	_packet_channel_controls,

	k_packet_channel_count
};

/* The packet client sorts candidates from all three channels by priority. It considers up to 256,
   skipping items whose estimated size exceeds the remaining space. The relevance source supplies
   observers for the other machine and rates controlled units. */
class c_replication_packet_client : public c_link_connection_own_client
{
public:
	c_replication_packet_client() { is_initialized = false; }
	~c_replication_packet_client();
	virtual bool has_data(bool *is_reliable);
	virtual long reserve_bits(long capacity, long available);
	virtual bool write_packet(long sequence, s_bitstream *out, long client_bits, long reserved_bits);
	virtual long read_packet(dword *sequence, s_bitstream *stream);
	virtual void message_delivered(void *packet_key);
	virtual void message_retired(long sequence, long was_delivered);

	bool is_initialized;
	byte unknown05[3];
	long view_index;
	c_view_replicator *children[k_packet_channel_count];
	long channel_reserved_bits[k_packet_channel_count];
	long total_reserved_bits;
	c_replication_relevance_source *source;
};

struct s_relevance_vector
{
	real v[3];
};

/* An observer uses the player's unit or, if absent, the fallback object for position and aim. */
struct s_replication_observer
{
	long player_index;
	long replicated_object_index;
	s_relevance_vector position;
	s_relevance_vector aim_goal;
	byte desired_zoom_level;
	byte unknown21[3];
};

/* The object, the player and the view, as far as c_replication_relevance_source reads them. */
struct s_relevance_object_view
{
	byte unknown00[0x64];
	s_relevance_vector position;
	byte unknown70[0xd4 - 0x70];
	long replicated_object_index;
	byte unknownd8[0x15c - 0xd8];
	s_relevance_vector aim_goal;
	byte unknown168[0x241 - 0x168];
	byte desired_zoom_level;
};

struct s_relevance_player_view
{
	byte unknown00[0x1a];
	short unknown1a;
	short unknown1c;
	byte unknown1e[0x2c - 0x1e];
	long unit_index;
	long fallback_object_index;
	byte unknown34[0x21c - 0x34];
};

struct s_relevance_object_header
{
	byte unknown00[8];
	s_relevance_object_view *object;
};

struct s_replication_relevance_view
{
	byte unknown00[2];
	byte kind;                      /* an e_simulation_view_type */
	byte unknown03[5];
	void *data;                     /* a c_replication_view_storage */
	void *world;
	byte unknown10[4];
	s_machine_address address;
	byte unknown1a[0x78 - 0x1a];
	byte is_synchronized;
	byte unknown79[3];
	long player_mask;
};

class c_replication_relevance_source;

/* The players of the machine that a view stands for, up to four. Only the host's views of clients collect them. Another
   view has no observers and a player mask of NONE. */
struct s_replication_observer_set
{
	c_replication_relevance_source *owner;
	byte is_unsynchronized;
	byte unknown05[3];
	long player_mask;
	long count;
	s_replication_observer entries[4];
};

/* Rates what is sent to a machine by how much its players see of it. */
class c_replication_relevance_source
{
public:
	virtual s_replication_observer_set *collect_observers();
	/* Gives the relevance of the unit of a control index and the milliseconds that may pass between two updates. */
	virtual void get_update_interval(long control_index, long observers, real *relevance, long *update_interval);

	s_replication_relevance_view *world;
	s_replication_observer_set observers;
};

struct s_replication_world_player
{
	long unknown00;
	long player_record_index;
};

s_replication_world_player *__stdcall simulation_world_find_player_by_controller(void *table, s_machine_address *address, long controller_index);
long simulation_world_get_controlled_unit(void *table, long index);
void __stdcall simulation_object_get_update_interval(long object_index, struct s_relevance_observers const *observers, real *relevance, long *interval_milliseconds);

class c_replication_entity_channel;
struct s_bitstream;
bool replication_entity_write_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long observers, long reserved_bits);
bool replication_entity_write_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits);
bool replication_entity_write_chain_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long observers, long reserved_bits);
bool replication_entity_write_chain_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits);
bool replication_entity_write_update(c_replication_entity_channel *self, s_bitstream *stream, long index, long observers, long reserved_bits);

#include "replication_entity_channel.h"

/* The replication data of a view of a distributed game: the packet client, its three channels and the relevance
   source. */
class c_replication_view_storage
{
public:
	c_replication_view_storage();
	long unknown00;
	c_replication_packet_client packet_client;
	c_replication_entity_channel entity_channel;
	c_replication_event_channel event_channel;
	c_control_replicator control_channel;
	c_replication_relevance_source relevance_source;
};

/* The replication data of a view (c_simulation_view, s_replication_relevance_view) */
#define VIEW_STORAGE(view) ((c_replication_view_storage *)(view)->data)

/* The entity channel of the machine that a set of observers belongs to: what it knows of the entities. */
#define OBSERVERS_ENTITY_CHANNEL(observers) \
	(&VIEW_STORAGE(((s_replication_observer_set *)(observers))->owner->world)->entity_channel)

struct s_simulation_world_actor;
struct s_unit_control_input;

/* Takes any new control from the authority and caches it for the actor's unit. Returns false if no control
   has arrived or its age in seconds reaches g_network_configuration.control_expiry_time. */
bool __stdcall simulation_world_actor_get_control(
	s_simulation_world_actor *actor, long *object_index, s_unit_control_input *output);

#endif
