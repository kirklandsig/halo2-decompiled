/* Network startup connects the packet link, message gateway and observer to the party,
   joining and match sessions. c_lifecycle_network, at the end, holds them all, along with the
   simulation world, the watcher that follows session membership and the definitions of
   entities and events. The classes before it describe its members. */

#ifndef NETWORK_LIFECYCLE_H
#define NETWORK_LIFECYCLE_H

#include "base_definitions.h"
#include "packet_link.h"
#include "session_channel_observer.h"
#include "network_session_records.h"
#include "simulation_view_records.h"
#include "network_message_types.h"
#include <string.h>
#include "layout_checks.h"

enum { k_simulation_definition_capacity = 32 }; /* slots in each of the two tables */

class c_session_message_dispatcher;

/* The packet link, which sends and receives all packets of the game. When the program ends it drops its routes,
   closes the endpoints and detaches the gateway. */
class c_lifecycle_link : public c_packet_link
{
public:
	~c_lifecycle_link()
	{
		network_link_close_connections(this);
		network_link_close(this);
		m_out_of_band_consumer = 0;
		m_initialized = false;
	}
};

/* The message gateway exchanges messages with a machine before a connection exists. It collects the messages for
   one address in each outgoing packet. */
struct s_network_message_gateway
{
	/* Read the messages in a packet and return true if no error is detected. A packet that starts
	   with k_debug_marker (0x64656267, the bytes 'gbed' on the wire) or has a detected decoding
	   failure returns false.
	   Pass each decoded message and its sender's address to the dispatcher if present.
	   Earlier messages still take effect if a later message fails. */
	virtual bool read_packet(const s_network_address_and_port *address, s_bitstream *stream);

	byte is_initialized[4]; /* Startup sets the first byte when it attaches the link. */
	c_packet_link *link;
	c_network_message_type_table *codec_table;
	c_session_message_dispatcher *dispatcher;
	bool outgoing_packet_pending;
	/* The last three bytes align the following address and are outside the stream. */
	byte outgoing_packet_storage[k_packet_payload_buffer_bytes + 3];
	s_network_address_and_port outgoing_packet_address;
	s_bitstream outgoing_packet;
};

/* Start the gateway's stream idle on the full buffer. The first message sets the smaller
   k_maximum_packet_bytes limit for transmission. */
static __forceinline void network_gateway_initialize_bitstream(s_bitstream *stream, byte *packet_storage)
{
	stream->byte_alignment = k_link_byte_alignment;
	stream->size_in_bytes = k_packet_payload_buffer_bytes;
	stream->mode = _bitstream_mode_none;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	stream->data = packet_storage;
}

/* The gateway with its construction and destruction. The constructor prepares the outgoing stream before network
   startup, and the destructor detaches a gateway that is still in use. */
class c_lifecycle_gateway : public s_network_message_gateway
{
public:
	c_lifecycle_gateway()
	{
		network_gateway_initialize_bitstream(&outgoing_packet, outgoing_packet_storage);
		link = 0;
		codec_table = 0;
		dispatcher = 0;
		is_initialized[0] = false;
	}

	~c_lifecycle_gateway()
	{
		if (is_initialized[0])
		{
			if (link)
			{
				link->m_out_of_band_consumer = 0;
				link = 0;
			}
			dispatcher = 0;
			codec_table = 0;
			is_initialized[0] = false;
		}
	}
};

/* The session manager uses these pointers to reach the party, joining and match sessions.
   Each slot is NULL until its session registers. */
struct s_network_session_list
{
	c_network_game_session *sessions[k_network_session_count];
};

/* The message dispatcher, with the fields of c_session_message_dispatcher in session_message_dispatch.h.
   The constructor marks it inactive until the gateway and link are ready. */
struct s_network_dispatch_context
{
	s_network_dispatch_context() : initialized(false) {}

	bool initialized;
	byte unknown01[3];
	c_packet_link *packet_link;
	c_network_message_type_table *messages;
	s_network_message_gateway *gateway;
	s_network_observer *observer;
	s_network_session_list *session_list;
};

/* One of the three sessions. It starts without a session kind or key. Network startup assigns its role and sender. */
class c_lifecycle_session : public c_network_game_session
{
public:
	c_lifecycle_session()
	{
		session_kind = _network_session_kind_none;
		out_of_band_sender = 0;
		network_type = NONE;
		state = NONE;
		memset(&session_id_low, 0, sizeof(s_session_id));
		has_session_key = false;
	}
	~c_lifecycle_session() {}
};

/* The watcher follows the machines and players of a session for the simulation, which reads it as
   s_simulation_world_owner.
   The simulation registers the watcher with the observer as a c_network_channel_owner.
   The watcher therefore declares its virtual functions in the same order as that class. */
class c_lifecycle_watcher
{
public:
	/* Return true for every channel the watcher owns. accepts_channel keeps an idle
	   connection open. channel_is_trusted lets the observer set a target packet rate
	   and send extra traffic during a bandwidth probe. In the original these functions share
	   their code with message_of_the_day_skip_retry, another function that only returns true. */
	virtual bool accepts_channel(long channel_index) { return true; }
	virtual bool channel_is_trusted(long channel_index) { return true; }

	/* Always return false. Another owner must allow the retry.
	   The observer sets was_connected when reconnecting. */
	virtual bool channel_may_retry_connection(long channel_index, long was_connected);

	/* Ignore connection changes and closures. The watcher supplies no member index. */
	virtual void channel_connection_changed(long channel_index, long local_sequence, long connected) {}
	virtual void channel_closed(long channel_index) {}
	virtual long find_member_by_channel(long channel_index) { return NONE; }

	c_lifecycle_watcher()
	{
		world = 0;
		session = 0;
		observer = 0;
	}
	~c_lifecycle_watcher() {}

	c_simulation_world_state *world;
	s_network_observer *observer; /* set when the watcher starts to follow a session */
	c_network_game_session *session;
	byte machine_and_player_state[sizeof(s_simulation_world_owner) -
		offsetof(s_simulation_world_owner, machine_update_number)];
};

/* The code for each type of entity and event that the simulation sends to other machines, a definition for each.
   simulation_initialize calls simulation_definitions_register to fill both tables.
   The counts stay at NONE until registration finishes. */
struct s_simulation_definition_registry
{
	s_simulation_definition_registry()
	{
		entity_count = NONE;
		memset(entities, 0, sizeof(entities));
		event_count = NONE;
		memset(events, 0, sizeof(events));
	}

	long entity_count;
	void *entities[k_simulation_definition_capacity]; /* indexed by e_simulation_entity_type */
	long event_count;
	void *events[k_simulation_definition_capacity];   /* indexed by e_simulation_event */
};

/* The shared network and simulation objects that outlast memory stages. The game constructs one,
   g_network_runtime_objects. Network and simulation startup give the subsystems pointers to its members. */
class c_lifecycle_network
{
public:
	c_lifecycle_network();
	~c_lifecycle_network();

	c_lifecycle_link link;
	c_network_message_type_table known_message_types; /* how to write and read every kind of network message */
	c_lifecycle_gateway gateway;
	s_network_dispatch_context dispatcher;  /* passes incoming messages on, see session_message_dispatch.h */
	s_network_observer observer;
	s_network_session_list session_list;
	byte unknown60f4[4];
	c_lifecycle_session sessions[k_network_session_count];
	c_simulation_world_state world;
	c_lifecycle_watcher watcher;
	s_simulation_definition_registry registry;
};

CHECK_SIZE(c_lifecycle_watcher, sizeof(s_simulation_world_owner));
CHECK_OFFSET(c_lifecycle_watcher, observer, offsetof(s_simulation_world_owner, observer));
CHECK_SIZE(c_lifecycle_link, 0x588);
CHECK_SIZE(c_network_message_type_table, 0x5a0);
CHECK_SIZE(c_lifecycle_gateway, 0x660);
CHECK_SIZE(s_network_dispatch_context, 0x18);
CHECK_OFFSET(c_lifecycle_network, gateway, 0xb28);
CHECK_OFFSET(c_lifecycle_network, dispatcher, 0x1188);
CHECK_OFFSET(c_lifecycle_network, observer, 0x11a0);
CHECK_OFFSET(c_lifecycle_network, session_list, 0x60e8);
CHECK_OFFSET(c_lifecycle_network, sessions, 0x60f8);
CHECK_OFFSET(c_lifecycle_network, world, 0x1cb20);
CHECK_OFFSET(c_lifecycle_network, watcher, 0x1dd40);
CHECK_OFFSET(c_lifecycle_network, registry, 0x1e974);

extern c_lifecycle_network g_network_runtime_objects;

#endif
