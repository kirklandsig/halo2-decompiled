/* In a distributed game each remote machine gets one packet client. It shares packet space
   among events, changes to entities and unit controls, giving priority to what that machine's
   players can see. A good place to begin is c_replication_view_storage, near the end: it holds what one view (the
   connection to one machine) needs, the packet client and its three channels. The views share one event queue.
   c_simulation_event_dispatcher connects that queue to the game's event definitions. */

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
#include "simulation_view_records.h"
#include "replication_entity_channel.h"

/* What a decoded piece of a packet holds (s_replication_payload_item::type). */
enum
{
	_payload_control = 9,
	_payload_motion = 10,
	_payload_entity_creation = 0xc,
	_payload_entity_state = 0xd,
	_payload_event = 0xe
};

enum
{
	k_player_control_count = k_variant_player_limit,
	k_actor_control_count = k_tick_actor_capacity,
	k_control_count = k_player_control_count + k_actor_control_count,
	/* sets of e_simulation_view_type */
	k_authority_view_mask = (1 << _view_synchronous_authority) | (1 << _view_distributed_authority),
	k_synchronous_client_view_mask = 1 << _view_synchronous_client,
	k_distributed_client_view_mask = 1 << _view_distributed_client,
	k_client_view_mask = k_synchronous_client_view_mask | k_distributed_client_view_mask,
	k_event_channel_count = k_replication_entity_channel_count
};

enum
{
	k_event_entity_limit = 2        /* the entities that an event names */
};

/* Channel order in each packet. */
enum e_packet_channel
{
	_packet_channel_events,
	_packet_channel_entities,
	_packet_channel_controls,

	k_packet_channel_count
};

class c_replication_relevance_source;
struct s_replication_event_node;

/* One decoded payload in a packet. Packet cleanup frees data unless the channel has taken it. */
struct s_replication_payload_item
{
	short size;  /* Bytes in memory. */
	short type;  /* One of the _payload_ values above. */
	void *data;
};
CHECK_SIZE(s_replication_payload_item, 8);
CHECK_OFFSET(s_replication_payload_item, data, 4);

/* Each block holds one entity operation, event or control. In the entity channel's view
   (s_replication_entity_block), definition_index is the operation and index is the first handle.
   For events they are the event type and NONE, and
   event_references starts with up to two handles. Controls use index for the unit's control slot.
   The payload items share storage with the raw words used by the event channel. */
struct s_replication_receive_block
{
	long definition_index;
	long index;
	byte event_references[sizeof(s_replication_entity_block_info)];
	long count;  /* Item slots, including empty slots for absent control or motion. */
	union
	{
		void *data[k_replication_payload_capacity * sizeof(s_replication_payload_item) / sizeof(void *)];
		s_replication_payload_item items[k_replication_payload_capacity];
	};
};
CHECK_SIZE(s_replication_receive_block, 0x80);
CHECK_OFFSET(s_replication_receive_block, items, 0x40);

/* The event and control channels need only the stream position to write their end marker. */
struct s_replication_stream_cursor
{
	byte unknown00[offsetof(s_bitstream, bit_position)];
	long bit_position;
};
CHECK_OFFSET(s_replication_stream_cursor, bit_position, 0x10);

/* The packet client asks each channel for candidates, then tries them in priority order.
   The packet key is its sequence number. Each channel ends with a marker even when empty.
   Here and in the classes below, observers, payload, stream and buffer carry an address where they are a long. */
class c_view_replicator
{
public:
	virtual bool has_pending_work() { return false; }

	/* Returns the number of candidates written to entries, up to max_count. observers points
	   to the recipient's s_replication_observer_set. */
	virtual long list_candidates(long observers, long max_count, void *entries) { return 0; }

	/* Returns the number of bits needed to end this channel's part of the packet.
	   Events and controls end with one zero bit. The entity channel reserves a message type. */
	virtual long get_terminator_bits();

	/* Writes one candidate into the packet. The first argument carries an event node or a slot index.
	   Roll back a write that would leave fewer than reserved_bits for the rest of the packet. */
	virtual void write_item(s_replication_event_node *node, long entity_operation, long observers,
		long key, s_bitstream *stream, long reserved_bits) {}
	virtual void write_terminator(long key, s_replication_stream_cursor *stream);

	/* Reads this channel's part of the packet into blocks and returns an e_replication_read_error.
	   The output count includes completed blocks even on failure so the packet client can free them. */
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks,
		s_replication_receive_block *blocks, long *count_out) { return 0; }
	virtual void apply_block(s_replication_receive_block *block) {}

	/* Tells the channel that the packet arrived before its turn to retire.
	   The pointer value is the packet's sequence number. */
	virtual void packet_delivered(void *key) {}

	/* Reports delivery or loss. The channel can retry lost changes. */
	virtual void packet_retired(long key, bool is_delivered) {}
};

/* The packet client sorts these offers by priority. Only the entity channel sets entity_operation
   to an e_replication_entity_message. The other channels give NONE. */
struct s_replication_update_candidate
{
	long channel_index;
	real priority;
	long size;  /* Estimated bits in the packet. */
	long entity_operation;
	long index;  /* Entity or control slot. The event channel stores a node here. */
};

/* The relevance source (c_replication_relevance_source), as the control channel calls it. */
class c_control_relevance_source
{
public:
	virtual void collect_observers() {}
	virtual void get_update_interval(long control_index, long observer_set, real *relevance,
		long *update_interval) {}
};

/* Each view shares the same slots for incoming and outgoing controls. Players use slots 0 to 15
   and actors use 16 to 31. A slot can carry control, motion or both. */
class c_control_replicator : public c_view_replicator
{
public:
	c_control_replicator() : initialized(false) {}
	~c_control_replicator();

	virtual bool has_pending_work();

	/* Rates pending controls by age and relevance. Motion alone has a fixed priority. */
	virtual long list_candidates(long observers, long max_count, void *entries);

	/* Writes the pending control, motion or both for one slot. The candidate passes its slot number
	   in control_slot. A successful write clears both pending bits. */
	virtual void write_item(s_replication_event_node *control_slot, long entity_operation, long observers, long key,
		s_bitstream *stream, long reserved_bits);

	/* Reads one block each time a slot appears in the packet, which it can do more than once. A block with
	   neither control nor motion is invalid. */
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks,
		s_replication_receive_block *blocks, long *count_out);

	/* Saves each received part until the simulation takes it. */
	virtual void apply_block(s_replication_receive_block *block);

	/* Clears the pending and received masks and the send times for a new view. */
	void reset(c_control_relevance_source *new_source);

	/* Returns true if it copies the latest control for this slot and clears its received bit.
	   Returns false without touching packet if none is waiting. */
	bool take_received_control(long index, s_simulation_control_packet *packet);

	/* Copies the motion for this control slot, replacing any motion still waiting to be sent. */
	void set_pending_motion(long index, s_player_object_motion const *motion);

	long child_index;  /* e_packet_channel in the view's packet client. */
	bool initialized;
	byte unknown09[3];
	c_control_relevance_source *source;
	dword active_mask;  /* Controls waiting to be sent. */
	dword received_control_mask;
	s_simulation_control_packet controls[k_control_count];
	dword times[k_control_count];  /* Network time of the last send in milliseconds, initially zero. */
	dword pending_motion_mask;
	dword received_motion_mask;
	s_player_object_motion motion_states[k_control_count];
};

/* The dispatcher reads the start of the queue's s_replication_event_node through this view. */
struct s_simulation_event_header
{
	long has_started;
	long type;
	byte time_and_timeout[2 * sizeof(long)];  /* Start time and timeout in milliseconds. */
	long handles[k_event_entity_limit];  /* NONE for each absent entity. */
};

/* The dispatcher calls the event types defined in event_definitions.h through these slots.
   A definition names up to two entities. Payload sizes are decoded bytes and estimates are bits.
   In apply, entities holds the address of the array of entity handles, or zero if there are none.
   The definitions return a bool from apply. The dispatcher ignores it, so its view of apply returns void. */
class c_simulation_event_definition
{
public:
	virtual long event_type() { return 0; }
	virtual void event_name_slot() {}
	virtual long payload_size() { return 0; }
	virtual long entity_count() { return 0; }

	/* Returns true if the event can still be sent while its entities await deletion.
	   Such an event holds its entities until it leaves the queue. */
	virtual bool allows_pending_deletion() { return false; }
	virtual bool applies_to_recipient(s_simulation_event_header *event,
		s_replication_observer_set *observers) { return false; }
	virtual void estimate_bits(s_simulation_event_header *event,
		s_replication_observer_set *observers, long *estimated_bits) {}

	/* Returns the fraction the dispatcher uses to choose a priority between the configured
	   minimum and maximum. maximum_distance_bits holds the bits of a real value in world units. */
	virtual real relevance(s_simulation_event_header *event, s_replication_observer_set *observers,
		long maximum_distance_bits) { return 0.0f; }

	/* Writes a description for these observers into buffer_size bytes. */
	virtual void describe(s_simulation_event_header *event, long observers,
		long maximum_distance_bits, long buffer_size, long buffer) {}
	virtual void encode(long data_size, long payload, long stream) {}
	virtual bool decode(long data_size, void *payload, void *stream) { return false; }
	virtual void apply(long entity_count, long entities, long data_size, void *payload) {}
};

/* The event table follows the entity table in s_simulation_definition_registry.
   The dispatcher indexes handlers by event type up to count. */
struct s_simulation_event_definitions
{
	byte entity_definitions[0x84];  /* Count and entity definition pointers. */
	long count;
	c_simulation_event_definition *handlers[1];  /* First entry of the registry array. */
};

/* The world's event dispatcher links the shared queue to the game definitions and entity database.
   The queue calls these slots through c_replication_event_dispatch. In decode_event and apply_event,
   entity_references holds the address of an array of two entity handles. An absent handle is NONE. */
class c_simulation_event_dispatcher
{
public:
	/* Decodes the event payload and returns an e_replication_read_error.
	   Appends one item for a nonempty payload and none for an empty one.
	   The caller provides room for one item. maximum_count is not checked. */
	virtual long decode_event(long event_type, long entity_references, long maximum_count,
		long *count, s_replication_payload_item *items, void *stream);

	/* Passes the references and payload to the definition, then frees the payload. */
	virtual void apply_event(long event_type, long entity_references, long item_count,
		s_replication_payload_item *item);

	/* Writes the payload using the event definition. data_size counts decoded bytes. */
	virtual void encode_event(long event_type, long data_size, long payload, long stream);

	/* Lets deletion proceed when the last queued event releases an entity. */
	virtual void release_entity_holds(s_simulation_event_header *event);

	/* Reports priority and payload bits, both zero if the recipient fails the event's test or a handle
	   is stale. The recipient must know each locally owned entity unless the event permits delivery
	   during its deletion. A positive fixed priority overrides the range based on relevance. */
	virtual void rate_event(s_simulation_event_header *event, s_replication_observer_set *observers,
		real *priority, long *estimated_bits);

	/* Asks the definition to describe the event. It supplies the event type's maximum distance
	   so the definition can include the event's relevance to the observers. */
	virtual void describe_event(s_simulation_event_header *event, long observers, long buffer_size, long buffer);

	byte world_binding[0xc];  /* Initialization flag, world and queue in s_event_distribution. */
	s_simulation_event_definitions *handlers;
	c_simulation_entity_database *datums;
};

/* One event stays on the world's queue until every recipient has received it or dropped it.
   The dispatcher can hold its entities against deletion for that whole time. */
struct s_replication_event_node
{
	long has_started;
	long definition_index;  /* Event type, NONE until assigned. */
	long time;  /* Network time in milliseconds when sending began. */
	long timeout;  /* Maximum age in milliseconds, shared by all views. With NONE, one view that finds
	                  the event irrelevant after the configured expiry time sets this to zero for all. */
	long first_entity_handle;  /* Each handle is NONE if absent. */
	long second_entity_handle;
	void *data;
	long size;  /* Bytes in the copy of the payload. */
	dword active_mask;  /* Views still owed this event, including packets in flight. */
	dword in_flight_mask;    /* Views with a packet carrying this event in flight. */
	s_replication_event_node *next;
};

/* The event channel offers an s_replication_update_candidate with a node in place of the index. */
struct s_replication_event_candidate
{
	long channel_index;
	real priority;
	long size;  /* Estimated bits including type and references. */
	long entity_operation;  /* NONE */
	s_replication_event_node *node;
};

/* The queue calls c_simulation_event_dispatcher through these slots. The payload words hold
   an s_replication_payload_item and the references hold up to two entity handles. */
class c_replication_event_dispatch
{
public:
	virtual long decode_event(long event_type, dword *entity_references, long maximum_count,
		long *count, dword *items, s_bitstream *stream) { return 0; }
	virtual void apply_event(long event_type, dword *entity_references, long item_count, dword *item) {}
	virtual void encode_event(long event_type, long data_size, void const *payload, s_bitstream *stream) {}
	virtual void release_entity_holds(s_replication_event_node *node) {}
	virtual void rate_event(s_replication_event_node *node, long observers, real *priority, long *estimated_bits) {}
};

/* The world's views share one queue of events awaiting delivery. */
struct s_replication_event_queue
{
	struct s_replication_entity_table *entities;
	c_replication_event_dispatch *manager;
	dword sender_mask;  /* Registered event channels by view slot. */
	c_replication_event_channel *senders[k_event_channel_count];
	long count;
	s_replication_event_node *head;
};

/* One link from a packet to an event in the shared queue. */
struct s_replication_packet_event_link
{
	s_replication_event_node *node;
	s_replication_packet_event_link *next;
};

/* The event channel keeps these links until the packet is acknowledged or lost. */
struct s_replication_packet_events
{
	long key;  /* Packet sequence number. */
	s_replication_packet_event_link *links;
	s_replication_packet_events *next;
};

/* One channel per recipient draws events from the world's queue. view_index selects this
   machine's bit in each event's active and in-flight masks. */
class c_replication_event_channel : public c_view_replicator
{
public:
	c_replication_event_channel() : is_initialized(0) {}
	~c_replication_event_channel();

	/* Returns true if any event still waits to be sent to this machine.
	   Events already in flight do not count. */
	virtual bool has_pending_work();

	/* Drops expired events and offers those with positive priority that are not already in flight. */
	virtual long list_candidates(long observers, long max_count, void *entries);

	/* Writes one queued event into the packet and records it for acknowledgment.
	   If the event does not fit, it stays pending. Allocation failure stops further writes. */
	virtual void write_item(s_replication_event_node *node, long entity_operation, long observers, long key,
		s_bitstream *stream, long reserved_bits);

	/* Reads one block per event, including events without payloads. */
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks,
		s_replication_receive_block *blocks, long *count_out);
	virtual void apply_block(s_replication_receive_block *block);
	virtual void packet_delivered(void *key);
	virtual void packet_retired(long key, bool is_delivered);

	/* Requeues lost events. Delivery releases the event once no other view needs it. */
	void settle_packet_events(long key, bool is_delivered);

	long child_index;  /* e_packet_channel in the view's packet client. */
	byte is_initialized;
	byte has_allocation_error;
	byte unknown0a[2];
	long view_index;
	s_replication_packet_events *requests;
	long request_count;
	s_replication_event_queue *owner;
	long delivered_event_count;
	long pending;  /* Excludes events in flight. */
	long in_flight_event_count;
};

/* The connection's built-in client adds one bit to each packet to say whether all connection clients take part.
   A connection client is a part of the game that contributes data to the connection's packets.
   The functions below follow the order of c_connection_client in link_connection.cpp.
   The connection registers this client only for packets, so it is not told whether they arrive. */
class c_link_connection_own_client
{
public:
	virtual long unused_slot() { return 0; }
	virtual bool should_close(long reason_address) { return false; }
	virtual bool has_data(bool *is_reliable) { return false; }
	virtual long reserve_bits(long capacity, long available) { return 1; }

	/* Writes whether all connection clients take part. Always returns false. */
	virtual bool write_packet(long sequence, s_bitstream *stream, long client_bits, long reserved_bits);

	/* Returns 1 to stop reading on disagreement, zero on agreement. */
	virtual long read_packet(dword *sequence, s_bitstream *stream);
	virtual void message_delivered(void *packet_key) {}
	virtual void message_retired(long sequence, long was_delivered) {}
};

/* A distributed view's packet client sorts up to 2,000 candidates from all three channels
   and considers the top 256. Packets carry events first, then entities, then controls. */
class c_replication_packet_client : public c_link_connection_own_client
{
public:
	c_replication_packet_client() { is_initialized = false; }
	~c_replication_packet_client();

	/* Returns true and requests reliable delivery if any channel has work.
	   Otherwise returns false and leaves is_reliable alone. */
	virtual bool has_data(bool *is_reliable);

	/* Returns the combined terminator sizes regardless of available space. */
	virtual long reserve_bits(long capacity, long available);

	/* Writes the three channels into the packet and returns true if a candidate's estimated
	   size exceeds the remaining budget. Smaller items can still fit.
	   A sequence of NONE writes only the terminators. */
	virtual bool write_packet(long sequence, s_bitstream *out, long client_bits, long reserved_bits);

	/* Reads all channels and applies their changes only if the whole packet succeeds.
	   In skip mode it advances the stream without changing the simulation.
	   It releases remaining payloads even on failure and returns an e_replication_read_error. */
	virtual long read_packet(dword *sequence, s_bitstream *stream);
	virtual void message_delivered(void *packet_key);
	virtual void message_retired(long sequence, long was_delivered);

	bool is_initialized;
	byte unknown05[3];
	long view_index;
	c_view_replicator *children[k_packet_channel_count];
	long channel_reserved_bits[k_packet_channel_count];  /* End marker for each channel. */
	long total_reserved_bits;
	c_replication_relevance_source *source;
};

/* The relevance source copies positions and aim directions as three real components. */
struct s_relevance_vector
{
	real v[sizeof(vector3f) / sizeof(real)];
};

/* The relevance source takes a player's viewpoint from the current unit or, between lives,
   the previous unit. s_relevance_observer in simulation_relevance.cpp starts at replication_entity_index
   and reads the zoom byte as signed to test for NONE. */
struct s_replication_observer
{
	long player_index;
	long replication_entity_index;
	s_relevance_vector position;
	s_relevance_vector aim_goal;
	byte desired_zoom_level;  /* Read as a signed byte, NONE when unzoomed. */
	byte unknown21[3];
};

/* Fields of the unit copied into the observer for this player. */
struct s_relevance_object_view
{
	byte unknown00[0x64];
	s_relevance_vector position;
	byte unknown70[0xd4 - 0x70];
	long replication_entity_index;
	byte unknownd8[0x15c - 0xd8];
	s_relevance_vector aim_goal;
	byte unknown168[0x241 - 0x168];
	byte desired_zoom_level;  /* Read as a signed byte, NONE when unzoomed. */
};

/* The relevance source looks up both unit handles in g_player_records. */
struct s_relevance_player_view
{
	byte unknown00[0x1a];
	short machine_index;
	short machine_user_index;
	byte unknown1e[0x2c - 0x1e];
	long unit_index;  /* NONE between lives. */
	long previous_unit_index;  /* Skip this player if both are NONE. */
	byte unknown34[sizeof(s_player_datum) - 0x34];
};

/* One slot in g_object_headers, indexed by the low bits of the unit handle. */
struct s_relevance_object_header
{
	byte unknown00[8];
	s_relevance_object_view *object;
};

/* The part of c_simulation_view used to find the remote players and their entity channel. */
struct s_replication_relevance_view
{
	byte salt[sizeof(word)];
	byte kind;                      /* an e_simulation_view_type */
	byte unknown03[5];
	void *data;                     /* a c_replication_view_storage */
	void *world;
	byte world_index[sizeof(long)];
	s_machine_address address;
	byte unknown1a[0x78 - 0x1a];
	byte is_synchronized;
	byte unknown79[3];
	long player_mask;
};

/* A host collects up to four observers for each client. An authority view has no observers
   and a player mask of NONE. */
struct s_replication_observer_set
{
	c_replication_relevance_source *owner;
	byte is_unsynchronized;
	byte unknown05[3];
	long player_mask;  /* Players the client has acknowledged with matching keys, or NONE for an authority view. */
	long count;  /* Number of viewpoints found on that machine. */
	s_replication_observer entries[k_local_player_limit];
};

/* The view rates updates by distance and by where its players are looking. */
class c_replication_relevance_source
{
public:
	/* Rebuilds and returns the view's observer set. Only client views in a running game supply players. */
	virtual s_replication_observer_set *collect_observers();

	/* Writes relevance and milliseconds between updates, both zero without a controlled unit. */
	virtual void get_update_interval(long control_index, long observer_set, real *relevance, long *update_interval);

	s_replication_relevance_view *remote_view;
	s_replication_observer_set observers;
};

/* The first two fields of s_simulation_world_player identify the slot and its player datum. */
struct s_replication_world_player
{
	long player_index;
	long player_record_index;  /* Handle in g_player_records. */
};

/* The view pool stores these channels and their shared relevance source before the results baseline. */
class c_replication_view_storage
{
public:
	c_replication_view_storage();
	long slot_header;  /* Low word holds the salt shared with the view pool. */
	c_replication_packet_client packet_client;
	c_replication_entity_channel entity_channel;
	c_replication_event_channel event_channel;
	c_control_replicator control_channel;
	c_replication_relevance_source relevance_source;
};

/* Both c_simulation_view and s_replication_relevance_view point to the distributed view slot. */
#define VIEW_STORAGE(view) ((c_replication_view_storage *)(view)->data)

/* The channel tracks the entities known to the observers' machine. */
#define OBSERVERS_ENTITY_CHANNEL(observers) \
	(&VIEW_STORAGE(((s_replication_observer_set *)(observers))->owner->remote_view)->entity_channel)

/* Returns the entity if its full handle, including the salt, matches, or null otherwise.
   Callers skip NONE. */
inline s_simulation_entity *simulation_event_entity_try_get(c_simulation_entity_database *datums, long handle)
{
	return datums->entries[handle & k_entity_index_mask].identifier == handle ?
		&datums->entries[handle & k_entity_index_mask] : 0;
}

/* Returns the network time in milliseconds. It stays fixed while a frame sends its packets. */
inline long time_now()
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

/* Checks for a matching handle owned here and marked for deletion in the recipient's channel. */
bool replication_entity_is_being_deleted(c_replication_relevance_source *source, long handle);

/* Unlinks and frees a queued event. The caller releases any holds on its entities first. */
void replication_node_remove(s_replication_event_queue *owner, s_replication_event_node *node);

/* Frees the payload and, with bit 0 of flags, the node itself. Returns the original address
   even when the node has been freed. */
s_replication_event_node *replication_node_free(s_replication_event_node *node, long flags);

/* Returns the world slot for this machine and user slot (0 to 3), or NULL. The gamepad index is separate. */
s_replication_world_player *__stdcall simulation_world_find_player_by_user(
	void *world_address, s_machine_address *address, long user_index);

/* Returns the unit for a player or actor control slot, or NONE for an empty slot or missing unit. */
long simulation_world_get_controlled_unit(void *world, long index);

/* Writes relevance from 0 to 1 and the interval in milliseconds. The interval falls from the
   configured maximum to the minimum between the slow and fast relevance thresholds. */
void __stdcall simulation_object_get_update_interval(long object_index,
	struct s_relevance_observers const *observers, real *relevance, long *interval_milliseconds);

/* Writes an entity creation and returns true if the owner writes all requested fields allowed
   at creation and the message leaves reserved_bits free. The channel then tries to record
   the creation for acknowledgment. Failure to allocate that record sets has_allocation_error
   without changing the return value. All the entity writers below take a channel slot index.
   On failure they return false and rewind the whole message, preserving reserved_bits. */
bool replication_entity_write_creation(
	c_replication_entity_channel *self, s_bitstream *stream, long index, long observers, long reserved_bits);

/* Writes a deletion and returns true if the message fits while leaving the reserved bits free.
   Only the entity handle follows the message type. */
bool replication_entity_write_deletion(
	c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits);

/* Writes one creation message for a chain of linked entities and returns true if the owner writes every
   creation and its allowed pending fields and the message leaves the reserved bits free.
   The head slot identifies the first entity. All creations and their initial updates must fit together. */
bool replication_entity_write_chain_creation(
	c_replication_entity_channel *self, s_bitstream *stream, long index, long observers, long reserved_bits);

/* Writes a chain deletion and returns true if the message fits while leaving the reserved bits free.
   The receiver must match the handles in the order sent before deleting the chain. */
bool replication_entity_write_chain_deletion(
	c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits);

/* Writes an entity update and returns true if the entity definition successfully writes at least
   one field and the reserved bits remain free. Records only the pending fields actually written. */
bool replication_entity_write_update(
	c_replication_entity_channel *self, long index, s_bitstream *stream, long observers, long reserved_bits);

/* Returns true if it writes the actor's unit index and cached input younger than control_expiry_time seconds.
   It first takes any fresh control from the authority. Otherwise, if the cache is empty or expired,
   it returns false without changing the outputs. */
bool __stdcall simulation_world_actor_get_control(
	s_simulation_world_actor *actor, long *object_index, s_unit_control_input *output);

#endif
