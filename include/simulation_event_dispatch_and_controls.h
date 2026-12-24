/* What the packets of a distributed network game carry between two machines. A packet client fills and
   reads the packets for a view of another machine, through three channels: the entities
   (replication_entity_channel.h), the events and the controls of units. The event dispatcher and the
   relevance source serve the channels. */

#ifndef SIMULATION_EVENT_DISPATCH_AND_CONTROLS_H
#define SIMULATION_EVENT_DISPATCH_AND_CONTROLS_H

#include <xtl.h>
#include "base_definitions.h"
#include "network_configuration_records.h"
#include "globals.h"
#include "bitstream.h"

/* What a channel read from a packet for one entity, event or control. index is the index of a control and
   NONE for an event, definition_index the type of an event. event_references starts with the two entities
   of an event. data holds count entries of s_replication_payload_item. */
struct s_replication_receive_block
{
	long definition_index;
	long index;
	byte event_references[0x34];
	long count;
	void *data[16];
};

/* An s_bitstream, of which only the bit position is used. */
struct s_replication_stream_cursor
{
	byte unknown00[0x10];
	long count;
};

/* A block of data that was read from a packet, with its size in bytes. The types are 9 a control, 10 a
   motion, 0xc and 0xd the creation data and the state of an entity, and 0xe the data of an event. */
struct s_replication_payload_item
{
	short size;
	short type;
	void *data;
};

struct s_replication_event_node;

/* A channel of the packet client: v0 whether it has anything to send; v1 lists what it has to send, with a
   priority and a size in bits for each; v2 the number of bits that end its part of a packet; v3 writes one
   of the listed items, or nothing if fewer than reserved_bits would be left; v4 ends its part of a packet;
   v5 reads its part of a packet into blocks (0, 2 for no memory, 3 for data that is not valid); v6 applies
   a block; v7 is told that a packet arrived; v8 the same, or that the packet was lost. A packet is known by
   its key, the sequence number. */
class c_view_replicator
{
public:
	virtual bool v0() { return false; }
	virtual long v1(long observers, long max_count, void *entries) { return 0; }
	virtual long v2();
	virtual void v3(s_replication_event_node *node, long entity_operation, long observers, long key, s_bitstream *stream, long reserved_bits) {}
	virtual void v4(long key, s_replication_stream_cursor *stream);
	virtual long v5(dword key, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count) { return 0; }
	virtual void v6(s_replication_receive_block *block) {}
	virtual void v7(void *key) {}
	virtual void v8(long key, bool is_delivered) {}
};

/* An item that a channel offers for the next packet. size is in bits. entity_operation is only used by the
   entity channel: 1 creation, 2 deletion, 3 creation of a chain, 4 deletion of a chain, 5 update; the
   others give NONE. */
struct s_replication_update_candidate
{
	long channel_index;
	real priority;
	long size;
	long entity_operation;
	long index;
};

/* Rates the unit of a control index for the observers on the other machine: v1 gives its relevance and the
   time in milliseconds that may pass between two updates. c_replication_relevance_source is the class that
   does it. */
class c_control_relevance_source
{
public:
	virtual void v0() {}
	virtual void v1(long control_index, long observers, real *relevance, long *update_interval) {}
};

/* A control, laid out as s_weapon_activity_result: aim, movement, buttons, weapons and aim target. */
struct s_dword34
{
	dword v[13];
};

/* The motion of a unit, laid out as s_player_object_motion: position, facing and velocities. */
struct s_dword40
{
	dword v[16];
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
	virtual bool v0();
	virtual long v1(long observers, long max_count, void *entries);
	virtual void v3(s_replication_event_node *node, long entity_operation, long observers, long key, s_bitstream *stream, long reserved_bits);
	virtual long v5(dword key, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count);
	virtual void v6(s_replication_receive_block *block);

	void reset(c_control_relevance_source *new_source);
	bool take_data18(long index, s_dword34 *data);
	void set_data720(long index, s_dword40 const *data);

	long child_index;
	bool initialized;
	byte unknown09[3];
	c_control_relevance_source *source;
	dword active_mask;
	dword received_control_mask;
	s_dword34 controls[32];
	dword times[32];
	dword pending_motion_mask;
	dword received_motion_mask;
	s_dword40 motion_states[32];
};

/* An event as the dispatcher reads it, which is the start of an s_replication_event_node. handles has its
   entities. */
struct s_simulation_event_header
{
	long unknown00;
	long type;
	byte unknown08[8];
	long handles[2];
};

/* An entity as the entity channel of a view keeps it (s_handle_entry). state is 0 for none, 1 to be
   created, 2 creation sent, 3 known to the other machine, 4 deletion sent. */
struct s_replication_entity_state_slot
{
	long handle;
	long unknown04;
	short state;
	byte unknown0a[10];
};

/* flags: 1 in use, 2 marked for deletion, 4 created by this machine, 8 and 0x10 part of a chain. */
struct s_replication_entity_flag_entry
{
	byte flags;
	byte unknown01[7];
};

struct s_replication_entity_flag_table
{
	byte unknown00[0x44];
	s_replication_entity_flag_entry entries[0x400];
};

/* A c_replication_entity_channel, as the event code reads it. */
struct s_replication_entity_channel_view
{
	byte unknown00[0x14];
	s_replication_entity_flag_table *flags;
	byte unknown18[0xc];
	s_replication_entity_state_slot slots[0x400];
};

/* The replication data of a view (c_replication_view_storage), as the event code reads it. */
struct s_event_replication_storage
{
	byte unknown00[0x30];
	s_replication_entity_channel_view table;
};

/* The view of the machine that an event may go to. */
struct s_event_recipient_view
{
	byte unknown00[8];
	s_event_replication_storage *block;
};

/* The c_replication_relevance_source of that view. */
struct s_event_relevance_source
{
	byte unknown00[4];
	s_event_recipient_view *a;
};

/* The observers on that machine (s_replication_observer_set), of which the events use the owner. */
struct s_simulation_event_context
{
	s_event_relevance_source *world;
};

bool replication_entity_is_being_deleted(s_event_relevance_source *world, long handle);

/* The definition of an event type. c_event_definition in event_definitions.h explains its functions. */
class c_simulation_event_definition
{
public:
	virtual long v0() { return 0; }
	virtual void v1() {}
	virtual long v2() { return 0; }
	virtual long v3() { return 0; }
	virtual bool v4() { return false; }
	virtual bool v5(s_simulation_event_header *event, s_simulation_event_context *context) { return false; }
	virtual void v6(s_simulation_event_header *event, s_simulation_event_context *context, long *size) {}
	virtual real v7(s_simulation_event_header *event, s_simulation_event_context *context, long maximum_distance) { return 0.0f; }
	virtual void v8(s_simulation_event_header *event, long context, long maximum_distance, long buffer_size, long buffer) {}
	virtual void v9(long data_size, long data, long stream) {}
	virtual bool v10(long data_size, void *data, void *stream) { return false; }
	virtual void v11(long entity_count, long entities, long data_size, void *data) {}
};

/* The registry of definitions (s_simulation_definition_registry), of which this code uses the events. */
struct s_simulation_event_definitions
{
	byte unknown00[0x84];
	long count;
	c_simulation_event_definition *handlers[1];
};

/* An entry of the entity table (s_entry). counter counts the events still to be sent that need the entity;
   the entity is not deleted on the other machines before it is 0. */
struct s_simulation_event_entity
{
	long handle;
	byte unknown04[3];
	byte counter;
	byte unknown08[0x18];
};

struct s_simulation_event_entity_table
{
	byte unknown00[0x14];
	s_simulation_event_entity data[0x400];
};

// Gets the entry of an entity, or null if the entity does not exist any more.
inline s_simulation_event_entity *simulation_event_entity_try_get(s_simulation_event_entity_table *datums, long handle)
{
	return datums->data[handle & 0x3ff].handle == handle ? &datums->data[handle & 0x3ff] : 0;
}

/* Passes each event on to the definition of its type: v0 reads the data of an event into a new block; v1
   applies a received event and frees its data; v2 writes the data of an event; v3 is told that nobody waits
   for an event any more; v4 gives the priority and size of sending an event; v5 writes a text about an
   event. */
class c_simulation_event_dispatcher
{
public:
	virtual long v0(long index, long entity_references, long maximum_count, long *count, s_replication_payload_item *items, void *stream);
	virtual void v1(long index, long entity_references, long item_count, s_replication_payload_item *item);
	virtual void v2(long index, long data_size, long data, long stream);
	virtual void v3(s_simulation_event_header *event);
	virtual void v4(s_simulation_event_header *event, s_simulation_event_context *context, real *priority, long *size);
	virtual void v5(s_simulation_event_header *event, long context, long buffer_size, long buffer);

	byte world_binding[0xc];
	s_simulation_event_definitions *handlers;
	s_simulation_event_entity_table *datums;
};

/* The time in seconds after which a stored control or action is no longer applied. */


/* The network time in milliseconds. It stands still while a frame sends its packets. */
inline long time_now()
{
	if (g_network_time_is_fixed)
		return g_network_time_fixed_value;
	return GetTickCount();
}

void *network_heap_allocate(long size);

struct s_replication_event_candidate;

/* An event in the queue. definition_index is the type of the event, time when it was queued and timeout the
   milliseconds after which it is dropped, or NONE. active_mask has the views that still have to get it, and
   done_mask those to which it is on its way in a packet. */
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
	virtual long v0(long type, dword *items, long count, long *produced, dword *data, s_bitstream *stream) { return 0; }
	virtual void v1(long type, dword *items, long count, dword *data) {}
	virtual void v2(long type, long size, void const *data, s_bitstream *stream) {}
	virtual void v3(s_replication_event_node *node) {}
	virtual void v4(s_replication_event_node *node, long observers, real *priority, long *size) {}
};

/* The queue of the events that wait to be sent, shared by the views of all machines. */
struct s_replication_event_queue
{
	byte unknown00[4];
	c_replication_event_dispatch *manager;
	byte unknown08[0x40];
	long count;
	s_replication_event_node *head;
};

void replication_node_remove(s_replication_event_queue *owner, s_replication_event_node *node);
s_replication_event_node *replication_node_free(s_replication_event_node *node, long flags);
class c_replication_event_channel;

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

/* The channel of the events. It sends events from the shared queue to one machine; player is the number of
   its view, the bit in the masks of the events. pending counts the events to be sent, in_flight_event_count
   those under way in a packet. */
class c_replication_event_channel : public c_view_replicator
{
public:
	c_replication_event_channel() : is_initialized(0) {}
	~c_replication_event_channel();
	virtual bool v0();
	virtual long v1(long observers, long max_count, void *entries);
	virtual void v3(s_replication_event_node *node, long entity_operation, long observers, long key, s_bitstream *stream, long reserved_bits);
	virtual long v5(dword key, s_bitstream *stream, long max_blocks, s_replication_receive_block *blocks, long *count);
	virtual void v6(s_replication_receive_block *block);
	virtual void v7(void *key);
	virtual void v8(long key, bool is_delivered);

	void settle_packet_events(long key, bool flag);

	long child_index;
	byte is_initialized;
	byte has_allocation_error;
	byte unknown0a[2];
	long player;
	s_replication_packet_events *requests;
	long request_count;
	s_replication_event_queue *owner;
	long delivered_event_count;
	long pending;
	long in_flight_event_count;
};

struct s_request;

/* The own client of a link connection, which adds one bit to each packet (s_link_connection). It has the
   functions of c_connection_client in link_connection.cpp: v2 whether it has data to send, v3 the bits it
   reserves in a packet, v4 and v5 write and read its part, v6 and v7 are told that a packet arrived or was
   lost. v6 and v7 are never called on the own client, which only takes part in packets. */
class c_link_connection_own_client
{
public:
	virtual long v0() { return 0; }
	virtual bool v1(long) { return false; }
	virtual bool v2(bool *is_reliable) { return false; }
	virtual long v3(long capacity, long available) { return 1; }
	virtual bool v4(long sequence, s_bitstream *out, long client_bits, long reserved_bits);
	virtual long v5(dword *source, s_request *request);
	virtual void v6(void *a) {}
	virtual void v7(long a, long b) {}
};

class c_replication_relevance_source;

/* The packet client of a view. It shares the space of a packet among its three channels: it sorts what they
   offer by priority and lets them write it from the most important down. source rates the items for the
   observers of the other machine. */
class c_replication_packet_client : public c_link_connection_own_client
{
public:
	c_replication_packet_client() { view_state[0] = 0; }
	~c_replication_packet_client();
	virtual bool v2(bool *is_reliable);
	virtual long v3(long capacity, long available);
	virtual bool v4(long sequence, s_bitstream *out, long client_bits, long reserved_bits);
	virtual long v5(dword *source, s_request *request);
	virtual void v6(void *a);
	virtual void v7(long a, long b);

	byte view_state[8];
	c_view_replicator *children[3];
	byte channel_reserved_bits[0xc];
	long total_reserved_bits;
	c_replication_relevance_source *source;
};

struct s_relevance_vector
{
	real v[3];
};

/* A player on the other machine: the entity of the unit, where the unit is and where it aims. */
struct s_replication_observer
{
	long player_index;
	long replicated_object_index;
	s_relevance_vector position;
	s_relevance_vector aim_goal;
	byte desired_zoom_level;
	byte unknown21[3];
};

struct s_replication_machine_address
{
	word v[3];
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
	byte kind;
	byte unknown03[9];
	void *world;
	byte unknown10[4];
	s_replication_machine_address key;
	byte unknown1a[0x78 - 0x1a];
	byte is_synchronized;
	byte unknown79[3];
	long player_mask;
};

class c_replication_relevance_source;

/* The up to four players of the other machine. flag is true while the view is not synchronized, and value
   has the mask of the players that the view carries. */
struct s_replication_observer_set
{
	c_replication_relevance_source *owner;
	byte flag;
	byte unknown05[3];
	long value;
	long count;
	s_replication_observer entries[4];
};

/* Rates what is sent to a machine by how much its players see of it. v0 collects these players; v1 gives
   the relevance of the unit of a control index and the time in milliseconds that may pass between two
   updates. */
class c_replication_relevance_source
{
public:
	virtual s_replication_observer_set *v0();
	virtual void v1(long control_index, long observers, real *relevance, long *update_interval);

	s_replication_relevance_view *world;
	s_replication_observer_set sub;
};

struct s_replication_world_player
{
	long unknown00;
	long player_record_index;
};

s_replication_world_player *__stdcall simulation_world_find_player_by_controller(void *table, s_replication_machine_address *key, long index);
long simulation_world_get_controlled_unit(void *table, long index);
void __stdcall simulation_object_get_update_interval(long object_index, struct s_relevance_observers const *observers, real *relevance, long *value);

class c_replication_entity_channel;
struct s_bitstream;
bool replication_entity_write_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long observers, long reserved_bits);
bool replication_entity_write_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits);
bool replication_entity_write_chain_creation(c_replication_entity_channel *self, s_bitstream *stream, long index, long observers, long reserved_bits);
bool replication_entity_write_chain_deletion(c_replication_entity_channel *self, long index, s_bitstream *stream, long reserved_bits);
bool replication_entity_write_update(c_replication_entity_channel *self, s_bitstream *stream, long index, long observers, long reserved_bits);

#include "replication_entity_channel.h"

/* The replication data of a view of a distributed game: the packet client (aggregate), its three channels
   and the relevance source. */
class c_replication_view_storage
{
public:
	c_replication_view_storage();
	long unknown00;
	c_replication_packet_client aggregate;
	c_replication_entity_channel handles;
	c_replication_event_channel sender;
	c_control_replicator updates;
	c_replication_relevance_source source;
};

#endif
