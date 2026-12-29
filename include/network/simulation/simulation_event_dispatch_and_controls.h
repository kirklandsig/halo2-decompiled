/* How the machines of a distributed game share their packets. Such a game sends changes to single entities (things that
   the machines share, such as a unit) instead of whole ticks. A view is this machine's end of the connection to one other
   machine. Each view has a packet client with three channels: events, entities and the controls of units (characters
   and vehicles). The channels offer what they have to send, and the packet client takes the offers in the order of
   their priority. Most priorities depend on how near a thing is to the other machine's players and on where they look.
   Begin with c_replication_view_storage near the end, which holds all this for one view, and then read
   c_replication_packet_client and c_view_replicator, the interface of a channel. The entity channel has a header of its
   own, replication_entity_channel.h. The views share one queue of events (s_replication_event_queue), and
   c_simulation_event_dispatcher connects it to the definitions of the event types.
   The functions at the end belong to the relevance source, the event queue, the entity channel's messages
   (replication_entity_messages.cpp) and the controls of actors. */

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
	_payload_entity_creation = 12,
	_payload_entity_state = 13,
	_payload_event = 14
};

enum
{
	/* The slots of unit controls: the players' come first, then the actors' (characters that the AI plays). */
	k_player_control_count = k_variant_player_limit,
	k_actor_control_count = k_tick_actor_capacity,
	k_control_count = k_player_control_count + k_actor_control_count,
	/* Sets of e_simulation_view_type. An authority view stands for the host, a client view for one of its clients. */
	k_authority_view_mask = (1 << _view_synchronous_authority) | (1 << _view_distributed_authority),
	k_synchronous_client_view_mask = 1 << _view_synchronous_client,
	k_distributed_client_view_mask = 1 << _view_distributed_client,
	k_client_view_mask = k_synchronous_client_view_mask | k_distributed_client_view_mask,
	/* One event channel for each other machine. */
	k_event_channel_count = k_replication_entity_channel_count
};

enum
{
	k_event_entity_limit = 2        /* the entities that an event names */
};

/* The channels of a packet client, in the order of their parts in a packet. */
enum e_packet_channel
{
	_packet_channel_events,
	_packet_channel_entities,
	_packet_channel_controls,

	k_packet_channel_count
};

class c_replication_relevance_source;
struct s_replication_event_node;

/* One decoded payload of a packet. The packet client frees data when it is done with the packet, unless the channel has
   taken the payload over and cleared the pointer. */
struct s_replication_payload_item
{
	short size;  /* Bytes in memory. */
	short type;  /* One of the _payload_ values above. */
	void *data;
};
CHECK_SIZE(s_replication_payload_item, 8);
CHECK_OFFSET(s_replication_payload_item, data, 4);

/* One decoded message of a channel: an entity operation, an event or the controls of one slot.
   An event has its type in definition_index, NONE in index and the handles of its two entities at the start of
   event_references, NONE for each absent one. Controls have NONE in definition_index and their slot in index.
   The entity channel fills the same bytes as s_replication_entity_block, which begins with the operation and the first
   handle. */
struct s_replication_receive_block
{
	long definition_index;
	long index;
	byte event_references[sizeof(s_replication_entity_block_info)];
	long count;  /* Item slots, including empty slots for absent control or motion. */
	s_replication_payload_item items[k_replication_payload_capacity];
};
CHECK_SIZE(s_replication_receive_block, 0x80);
CHECK_OFFSET(s_replication_receive_block, items, 0x40);

/* The start of an s_bitstream up to its position, which is all that the end marker of the events or controls needs.
   Moving the position on by one bit makes that marker, a zero bit, because the packet client clears a channel's buffer
   before the channel writes and a write that is taken back clears its bits again. */
struct s_replication_stream_cursor
{
	byte unknown00[offsetof(s_bitstream, bit_position)];
	long bit_position;
};
CHECK_OFFSET(s_replication_stream_cursor, bit_position, 0x10);

/* One channel of a view, as the packet client calls it. The packet client asks each channel for candidates, then has them
   written in the order of their priority. A channel's part of the packet ends with a marker even if it has nothing to
   send. The key of a packet is its sequence number.
   Here and in the classes below, observers, payload, stream and buffer carry an address where they are a long. */
class c_view_replicator
{
public:
	/* Returns true if the channel has something to send. */
	virtual bool has_pending_work() { return false; }

	/* Lists what the channel offers for the next packet as s_replication_update_candidate in entries. Returns their
	   number, at most max_count. observers points to the recipient's s_replication_observer_set. */
	virtual long list_candidates(long observers, long max_count, void *entries) { return 0; }

	/* Returns the number of bits needed to end this channel's part of the packet.
	   Events and controls end with one zero bit. The entity channel reserves a message type. */
	virtual long get_terminator_bits();

	/* Writes one candidate into stream, the channel's own buffer, which write_packet later appends to the packet. The
	   first argument is an event's node or, as a number, the slot of an entity or control. A write that leaves fewer
	   than reserved_bits free in the buffer is taken back, because the packet has no room for it. */
	virtual void write_item(s_replication_event_node *node, long entity_operation, long observers,
		long key, s_bitstream *stream, long reserved_bits) {}

	/* Ends this channel's part of the packet with one zero bit. The entity channel writes a message type instead. */
	virtual void write_terminator(long key, s_replication_stream_cursor *stream);

	/* Reads this channel's part of the packet into blocks and returns an e_replication_read_error.
	   The output count includes completed blocks even on failure so the packet client can free them. */
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks,
		s_replication_receive_block *blocks, long *count_out) { return 0; }

	/* Carries out one received block. A channel that takes a payload over clears the payload's pointer in the block. */
	virtual void apply_block(s_replication_receive_block *block) {}

	/* Reports that a packet has arrived while an older one is still open. The packet retires later, when its turn comes
	   in the order of sending, and packet_retired reports that. The game never makes this early report to a channel:
	   a view registers its packet client only for the final one (k_view_handler_flags in
	   simulation_remote_machine_view.cpp). key holds the packet's sequence number and is no address. */
	virtual void packet_delivered(void *key) {}

	/* Reports that a packet has retired, delivered or lost. Packets retire in the order of sending. The channel can send
	   lost changes again. */
	virtual void packet_retired(long key, bool is_delivered) {}
};

/* What a channel offers for the next packet. The packet client sorts the offers of all channels by priority. Only the
   entity channel sets entity_operation to an e_replication_entity_message. The other channels give NONE. */
struct s_replication_update_candidate
{
	long channel_index;
	real priority;
	long size;  /* Estimated bits in the packet. */
	long entity_operation;
	long index;  /* Entity or control slot. The event channel stores a node here (s_replication_event_candidate). */
};

/* The relevance source (c_replication_relevance_source), as the control channel calls it. */
class c_control_relevance_source
{
public:
	virtual void collect_observers() {}
	virtual void get_update_interval(long control_index, long observer_set, real *relevance,
		long *update_interval) {}
};

/* The control channel of one view, which sends and receives the controls and motion of units. Players use slots 0 to 15
   and actors 16 to 31. A slot can carry control, motion or both, and incoming and outgoing ones share its storage.
   The channel does not remember what a packet carried, so it does not send lost controls again. */
class c_control_replicator : public c_view_replicator
{
public:
	c_control_replicator() : initialized(false) {}
	~c_control_replicator();

	virtual bool has_pending_work();

	/* Lists the slots with something to send and returns their count. The priority of a control depends on the unit's
	   relevance and on whether its update interval has passed since the slot last sent anything. Motion alone has a
	   fixed priority, and so does the control of a slot that has sent nothing for control_staleness_time. */
	virtual long list_candidates(long observers, long max_count, void *entries);

	/* Writes the pending control, motion or both for one slot. The candidate passes its slot number
	   in control_slot. A successful write clears both pending bits. */
	virtual void write_item(s_replication_event_node *control_slot, long entity_operation, long observers, long key,
		s_bitstream *stream, long reserved_bits);

	/* Reads one block each time a slot appears in the packet, which it can do more than once. A block with
	   neither control nor motion is invalid. */
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks,
		s_replication_receive_block *blocks, long *count_out);

	/* Keeps the received control and motion for the simulation to take. A later block replaces either part, even if the
	   simulation has not taken the earlier one. */
	virtual void apply_block(s_replication_receive_block *block);

	/* Makes the channel ready for a new view. Sets the relevance source and clears the pending and received masks and the
	   send times. */
	void reset(c_control_relevance_source *new_source);

	/* Returns true if it copies the latest control for this slot and clears its received bit.
	   Returns false without touching packet if none is waiting. */
	bool take_received_control(long index, s_simulation_control_packet *packet);

	/* Queues the motion of this control slot, replacing any motion still waiting to be sent. */
	void set_pending_motion(long index, s_player_object_motion const *motion);

	long child_index;  /* e_packet_channel in the view's packet client. */
	bool initialized;
	byte unknown09[3];
	c_control_relevance_source *source;
	/* Each mask has one bit per slot. A received part waits until the simulation takes it. */
	dword pending_control_mask;  /* Controls waiting to be sent. */
	dword received_control_mask;
	s_simulation_control_packet controls[k_control_count];
	dword last_send_times[k_control_count];  /* Network time in milliseconds when the slot last sent anything, or zero. */
	dword pending_motion_mask;  /* Motion waiting to be sent. */
	dword received_motion_mask;
	s_player_object_motion motion_states[k_control_count];
};

/* The start of an s_replication_event_node, as the dispatcher and the event definitions read it. */
struct s_simulation_event_header
{
	long has_started;
	long type;  /* e_simulation_event */
	byte time_and_timeout[2 * sizeof(long)];  /* Start time and timeout in milliseconds. */
	long handles[k_event_entity_limit];  /* NONE for each absent entity. */
};

/* The definition of one type of event, as the dispatcher calls it: what the event sends and what it does on the machine
   that receives it. The definitions stand in event_definitions.h and derive from c_event_definition there, with two
   exceptions. c_device_touch_event is in simulation_item_events.cpp, and c_game_engine_event has the same methods
   without deriving. event always points to the header of a whole s_replication_event_node, because some definitions read
   the payload pointer behind the header. Payload sizes are decoded bytes and estimates are bits. */
class c_simulation_event_definition
{
public:
	virtual long event_type() { return 0; }
	virtual void event_name_slot() {}  /* c_event_definition::get_event_name, which the dispatcher never calls. */
	virtual long payload_size() { return 0; }
	virtual long entity_count() { return 0; }

	/* Returns true if the event can still be sent while its entities await deletion.
	   Such an event holds its entities until it leaves the queue. */
	virtual bool allows_pending_deletion() { return false; }

	/* Returns true if the event concerns this recipient. While it returns false, the event is not offered to it. */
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

	/* Reads the payload and returns true if the definition accepts it. On false the dispatcher returns
	   _replication_read_bad_data, and the packet client then applies nothing from that packet. */
	virtual bool decode(long data_size, void *payload, void *stream) { return false; }

	/* Applies a received event. entities is zero if entity_count returns zero. Otherwise it is the address of two
	   handles, each NONE if absent. The definitions return a bool that the dispatcher ignores, so there is none here. */
	virtual void apply(long entity_count, long entities, long data_size, void *payload) {}
};

/* The definitions of the event types in s_simulation_definition_registry (network_lifecycle.h), which come after those of
   the entity types. Valid event types run from zero through count - 1. */
struct s_simulation_event_definitions
{
	byte entity_definitions[sizeof(long) + 32 * sizeof(void *)];  /* The count of the entity types and their table. */
	long count;
	c_simulation_event_definition *definitions[1];  /* Stands for the start of the array, indexed by e_simulation_event. */
};

/* The world's event dispatcher, which passes each event of the shared queue to the definition of its type.
   The event channels call these methods through c_replication_event_dispatch. In decode_event and apply_event,
   entity_references holds the address of an array of two entity handles. An absent handle is NONE. */
class c_simulation_event_dispatcher
{
public:
	/* Decodes the payload and returns an e_replication_read_error. A payload that the definition accepts becomes one new
	   item in items and adds one to count. An empty payload, a refused one and a failed allocation add none.
	   The caller provides room for the item. maximum_count is not checked. */
	virtual long decode_event(long event_type, long entity_references, long maximum_count,
		long *count, s_replication_payload_item *items, void *stream);

	/* Passes the references and payload to the definition, then frees the payload. */
	virtual void apply_event(long event_type, long entity_references, long item_count,
		s_replication_payload_item *item);

	/* Writes the payload using the event definition. data_size counts decoded bytes. */
	virtual void encode_event(long event_type, long data_size, long payload, long stream);

	/* Releases the event's hold on its entities when the event leaves the queue. An entity can be deleted once the last
	   event that holds it has released it. */
	virtual void release_entity_holds(s_simulation_event_header *event);

	/* Gives the event's priority for one recipient and the estimated bits of its payload. Both are zero if the event does
	   not apply to the recipient or if one of its entities rules it out.
	   An entity passes if the recipient's channel holds the same handle and another machine owns the entity. An entity of
	   this machine must also be known to the recipient and not be marked for deletion. One that fails this still passes
	   if it is marked for deletion and the definition allows pending deletion.
	   A positive fixed priority overrides the range based on relevance. */
	virtual void rate_event(s_simulation_event_header *event, s_replication_observer_set *observers,
		real *priority, long *estimated_bits);

	/* Asks the definition to describe the event. It supplies the event type's maximum distance
	   so the definition can include the event's relevance to the observers. */
	virtual void describe_event(s_simulation_event_header *event, long observers, long buffer_size, long buffer);

	/* The initialization flag, world and queue of s_event_distribution. */
	byte world_binding[offsetof(s_event_distribution, definitions) - offsetof(s_event_distribution, initialized)];
	s_simulation_event_definitions *definitions;
	c_simulation_entity_database *entities;
};

/* One event in the world's queue, where it stays until every recipient has received it or dropped it.
   The dispatcher can hold its entities against deletion for that whole time.
   A view drops the event once its age reaches timeout. The view checks the age only when it lists candidates, and only
   while the event waits to be sent, so an event in a packet in flight can outlive its timeout.
   With a timeout of NONE the event has no limit until a view finds no positive priority for it at an age of at least
   irrelevant_event_expiry_time (s_network_configuration). That view sets the timeout to zero for all views. */
struct s_replication_event_node
{
	long has_started;  /* 1 once the event has been given to its recipients. */
	long definition_index;  /* e_simulation_event, NONE until assigned. */
	long time;  /* Network time in milliseconds when the event was given to its recipients. */
	long timeout;  /* Milliseconds, or NONE. */
	long first_entity_handle;  /* Each handle is NONE if absent. */
	long second_entity_handle;
	void *data;
	long size;  /* Bytes in the copy of the payload. */
	dword active_mask;  /* Views still owed this event, including packets in flight. */
	dword in_flight_mask;    /* Views with a packet carrying this event in flight. */
	s_replication_event_node *next;
};

/* An s_replication_update_candidate of the event channel, with a node in place of the index. */
struct s_replication_event_candidate
{
	long channel_index;
	real priority;
	long size;  /* Estimated bits including type and references. */
	long entity_operation;  /* NONE */
	s_replication_event_node *node;
};

/* The methods of c_simulation_event_dispatcher that the event channels and the queue call. items and item point to an
   s_replication_payload_item, and entity_references to two entity handles, NONE if absent. */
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

/* The world's queue of events awaiting delivery, which all views share. */
struct s_replication_event_queue
{
	struct s_replication_entity_table *entities;
	c_replication_event_dispatch *dispatcher;  /* The world's c_simulation_event_dispatcher. */
	dword sender_mask;  /* One bit for each event channel in senders. */
	c_replication_event_channel *senders[k_event_channel_count];  /* The views' event channels, by the view's slot. */
	long count;  /* Events in the list that begins at head. */
	s_replication_event_node *head;
};

/* One link from a packet to an event in the shared queue. */
struct s_replication_packet_event_link
{
	s_replication_event_node *node;
	s_replication_packet_event_link *next;
};

/* The events that one packet carried. The event channel frees the record and its links once the packet is delivered or
   lost, or when replication_event_channel_clear empties the channel. */
struct s_replication_packet_events
{
	long key;  /* Packet sequence number. */
	s_replication_packet_event_link *links;
	s_replication_packet_events *next;
};

/* The event channel of one view, which sends the recipient the events of the world's queue that it still needs.
   view_index selects the recipient's bit in each event's active and in-flight masks. */
class c_replication_event_channel : public c_view_replicator
{
public:
	c_replication_event_channel() : is_initialized(0) {}
	~c_replication_event_channel();

	/* Returns true if any event still waits to be sent to the recipient.
	   Events already in flight do not count. */
	virtual bool has_pending_work();

	/* Lists the events that wait to be sent and have a positive priority. Returns their count, at most max_count.
	   Events in flight are skipped. An expired event is dropped for this view when the scan reaches it. The scan stops at
	   max_count, so expired events behind that point stay. */
	virtual long list_candidates(long observers, long max_count, void *entries);

	/* Writes one queued event into the packet and records it for acknowledgment.
	   If the event does not fit, it stays pending. Allocation failure stops further writes. */
	virtual void write_item(s_replication_event_node *node, long entity_operation, long observers, long key,
		s_bitstream *stream, long reserved_bits);

	/* Reads one block per event, including events without payloads. */
	virtual long read_blocks(dword key, s_bitstream *stream, long max_blocks,
		s_replication_receive_block *blocks, long *count_out);

	/* Has the definition of the event's type apply one received event. */
	virtual void apply_block(s_replication_receive_block *block);

	/* Both reports on a packet settle its events. */
	virtual void packet_delivered(void *key);
	virtual void packet_retired(long key, bool is_delivered);

	/* Handles the delivery or loss of the packet with this key and frees its record. Lost events wait to be sent to the
	   recipient again. A delivered event leaves the queue once no other view needs it. A second report for the same key
	   finds no record and does nothing. */
	void settle_packet_events(long key, bool is_delivered);

	long child_index;  /* e_packet_channel in the view's packet client. */
	byte is_initialized;
	byte has_allocation_error;  /* Stops further writes and makes reads fail. */
	byte unknown0a[2];
	long view_index;
	s_replication_packet_events *sent_packets;  /* Newest first. */
	long sent_packet_count;  /* Counts a record even if none of its events fitted. A cleared channel keeps the count. */
	s_replication_event_queue *queue;  /* the world's queue, which all views share */
	long delivered_event_count;
	long pending;  /* Events waiting to be sent, without those in flight. */
	long in_flight_event_count;
};

/* The connection's built-in client adds one bit to each packet to say whether all connection clients take part.
   A connection client is a part of the game that contributes data to the connection's packets.
   The functions below follow the order of c_connection_client in link_connection.cpp. The packet client derives from
   this class for that order and has its own version of all but the first two.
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

	/* Reads that bit and compares it with whether all connection clients take part here. Returns _packet_read_done if
	   they agree. Otherwise returns _packet_read_discard_rest, and the connection skips the rest of the packet. */
	virtual long read_packet(dword *sequence, s_bitstream *stream);
	virtual void packet_delivered(void *packet_key) {}
	virtual void packet_retired(long sequence, long was_delivered) {}
};

/* The packet client of one distributed view, which fills and reads the view's packets. It sorts up to 2,000 candidates
   from the three channels and considers at most the first 256. Packets carry events first, then entities, then
   controls. */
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

	/* Writes the three channels. Returns true if it skipped a candidate because its estimated size exceeds the bits that
	   remain. Smaller candidates can still fit after that. The result does not tell of candidates that were never tried
	   because no bits remained, or that turned out too long when written. A sequence of NONE writes only the
	   terminators. */
	virtual bool write_packet(long sequence, s_bitstream *out, long client_bits, long reserved_bits);

	/* Reads the three channels and applies their changes if all three could be read. Returns an e_replication_read_error.
	   The connection reads on after this and can still reject the packet, but the changes stay.
	   Skip mode advances the stream without changing the simulation.
	   Payloads that no channel took over are released even on failure. */
	virtual long read_packet(dword *sequence, s_bitstream *stream);

	/* Pass a report on a packet to every channel. */
	virtual void packet_delivered(void *packet_key);
	virtual void packet_retired(long sequence, long was_delivered);

	bool is_initialized;
	byte unknown05[3];
	long view_index;
	c_view_replicator *children[k_packet_channel_count];
	long channel_reserved_bits[k_packet_channel_count];  /* End marker sizes in bits. */
	long total_reserved_bits;
	c_replication_relevance_source *source;  /* Supplies the observers that the candidates are rated for. */
};

/* The relevance source copies positions and aim directions as three real components. */
struct s_relevance_vector
{
	real v[sizeof(vector3f) / sizeof(real)];
};

/* The viewpoint of one player on the recipient's machine. It comes from the player's unit or, without one, from the
   object in previous_unit_index of s_player_datum: the last unit or a relocation target. A player with neither has no
   entry. simulation_relevance.cpp reads the entries as s_relevance_observer, which starts at replication_entity_index. */
struct s_replication_observer
{
	long player_index;
	long replication_entity_index;
	s_relevance_vector position;
	s_relevance_vector aim_goal;
	byte desired_zoom_level;  /* Zoom the player asks for, or NONE. The unit's own can differ. Read as signed. */
	byte unknown21[3];
};

/* The fields of s_unit_record that a viewpoint copies. */
struct s_relevance_object_view
{
	byte unknown00[0x64];
	s_relevance_vector position;
	byte unknown70[0xd4 - 0x70];
	long replication_entity_index;
	byte unknownd8[0x15c - 0xd8];
	s_relevance_vector aim_goal;
	byte unknown168[0x241 - 0x168];
	byte desired_zoom_level;
};

/* The part of s_object_header_datum that leads to the object. The low bits of an object's handle give its header's place
   in g_object_headers. */
struct s_relevance_object_header
{
	byte unknown00[8];
	s_relevance_object_view *object;
};

/* The part of c_simulation_view that the relevance source uses to find the remote players and the entity channel. */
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

/* The players whose viewpoints decide what matters to one view's machine. A host finds up to four for each client.
   An authority view has no observers and a player mask of NONE. */
struct s_replication_observer_set
{
	c_replication_relevance_source *owner;
	byte is_unsynchronized;  /* The client is still joining. Never set in an authority view. */
	byte unknown05[3];
	/* The players of the game that the client has confirmed. The client reports such a slot as occupied and active, and
	   the key it gives matches the world and the session, where the player has not left. NONE for an authority view. */
	long player_mask;
	long count;  /* Number of viewpoints found on that machine. */
	s_replication_observer entries[k_local_player_limit];
};

/* The relevance source of one view. It finds the viewpoints of the players on the view's machine and rates control
   updates by how near a unit is to them and whether they look at it. */
class c_replication_relevance_source
{
public:
	/* Rebuilds and returns the view's observer set. Only a client view in a running game has players in it. */
	virtual s_replication_observer_set *collect_observers();

	/* Gives the relevance of the unit in a control slot and the milliseconds between its updates. Both are zero without a
	   unit. */
	virtual void get_update_interval(long control_index, long observer_set, real *relevance, long *update_interval);

	s_replication_relevance_view *remote_view;
	s_replication_observer_set observers;
};

/* The first two fields of s_simulation_world_player: the slot and the player's record. */
struct s_replication_world_player
{
	long player_index;
	long player_record_index;  /* Handle in g_player_records. */
};

/* What one view of a distributed game needs to exchange packets. The slot lies in g_simulation_distributed_views, a pool
   apart from that of the c_simulation_view records (g_simulation_views). Both slots have the same handle.
   After these members the slot holds the baseline for game results (s_simulation_view_data). */
class c_replication_view_storage
{
public:
	c_replication_view_storage();
	long slot_header;  /* The low word is the salt, which the slot of the c_simulation_view shares. */
	c_replication_packet_client packet_client;
	c_replication_entity_channel entity_channel;
	c_replication_event_channel event_channel;
	c_control_replicator control_channel;
	c_replication_relevance_source relevance_source;
};

/* The packet client and channels of a view. view is a c_simulation_view, or the same record as an
   s_replication_relevance_view. Its data is null if network memory was set up without distributed games. */
#define VIEW_STORAGE(view) ((c_replication_view_storage *)(view)->data)

/* The entity channel of the view that an observer set belongs to. It tracks the entities known to the view's machine. */
#define OBSERVERS_ENTITY_CHANNEL(observers) \
	(&VIEW_STORAGE(((s_replication_observer_set *)(observers))->owner->remote_view)->entity_channel)

/* Returns the entity if its full handle, including the salt, matches, or null otherwise.
   Callers skip NONE. */
inline s_simulation_entity *simulation_event_entity_try_get(c_simulation_entity_database *database, long handle)
{
	return database->entries[handle & k_entity_index_mask].identifier == handle ?
		&database->entries[handle & k_entity_index_mask] : 0;
}

/* Returns the network time in milliseconds. It stays fixed while a frame sends its packets. */
inline long time_now()
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

/* Returns true if the handle matches the recipient's channel entry and the shared
   entity table marks the entity as locally owned and awaiting deletion. */
bool replication_entity_is_being_deleted(c_replication_relevance_source *source, long handle);

/* Unlinks and frees a queued event. The caller releases any holds on its entities first. */
void replication_node_remove(s_replication_event_queue *queue, s_replication_event_node *node);

/* Frees the event's payload and, with bit 0 of flags (k_free_event_node in simulation_event_queue.cpp), the node itself.
   Returns the original address even when the node has been freed. */
s_replication_event_node *replication_node_free(s_replication_event_node *node, long flags);

/* Returns the world slot for this machine and user slot (0 to 3), or NULL. The gamepad index is separate. */
s_replication_world_player *__stdcall simulation_world_find_player_by_user(
	void *world_address, s_machine_address *address, long user_index);

/* Returns the unit for a player or actor control slot, or NONE for an empty slot or missing unit. */
long simulation_world_get_controlled_unit(void *world, long index);

/* Gives a unit's relevance to the observers, from 0 to 1, and the milliseconds between its control updates. The interval
   falls from the configured maximum to the minimum between the slow and fast relevance thresholds. */
void __stdcall simulation_object_get_update_interval(long object_index,
	struct s_relevance_observers const *observers, real *relevance, long *interval_milliseconds);

/* Writes an entity creation and returns true if the owner writes all requested fields allowed
   at creation and the message leaves reserved_bits free. Here and below, the owner is the simulation's
   entity database (c_replication_entity_owner in replication_entity_channel.h), which the channel's
   entity table points to. The channel then tries to record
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

/* Writes an update and returns true if at least one field succeeds with the reserved bits free.
   Written fields leave the pending mask even if delivery record allocation fails.
   That failure sets has_allocation_error without changing the result. */
bool replication_entity_write_update(
	c_replication_entity_channel *self, long index, s_bitstream *stream, long observers, long reserved_bits);

/* Returns true if it writes the actor's unit index and cached input younger than control_expiry_time seconds.
   It first puts any new control from the host into the cache. If the cache is empty or expired after that,
   it returns false without changing the outputs. */
bool __stdcall simulation_world_actor_get_control(
	s_simulation_world_actor *actor, long *object_index, s_unit_control_input *output);

#endif
