/* Network startup connects the packet link, message gateway and observer to the party,
   joining and match sessions. The same object holds the simulation world, the watcher
   that follows session membership and the definitions of entities and events. */

#ifndef NETWORK_LIFECYCLE_H
#define NETWORK_LIFECYCLE_H

#include "base_definitions.h"
#include "link_endpoints_and_routes.h"
#include "network_traffic_samples.h"
#include "session_channel_observer.h"
#include "network_session_records.h"
#include "simulation_view_records.h"
#include "network_message_types.h"
#include <string.h>
#include "layout_checks.h"

enum
{
	k_link_endpoint_capacity = 4, /* game, two loopback ends and the message gateway */
	k_link_route_capacity = 16,
	k_simulation_definition_capacity = 32 /* slots in each of the two tables */
};

struct s_link_packet;
struct s_transport_endpoint;
class c_out_of_band_packet_consumer;
class c_session_message_dispatcher;

/* The link matches the sender's address without the port. The receiving endpoint tells the two
   ends of a loopback connection apart. */
struct s_link_route
{
	long connection_index; /* slot in g_link_connections */
	long local_sequence;   /* handshake number when the link added this route */
	bool host_unreachable; /* A failed send can set this for the next connection update. */
	byte unknown09[3];
	s_network_address_and_port address;
};

/* The sessions share this link. It keeps routes, opens the endpoints and counts traffic. */
class c_packet_link
{
public:
	/* Start with no routes or open endpoints and the next handshake number at zero. */
	c_packet_link();

	/* Write a connection packet as a two-byte payload length, payload and voice. Out-of-band
	   packets contain only the payload. Return the byte count in *size. The caller must provide
	   enough space because the writer ignores buffer_size. */
	void flatten_link_packet(s_link_packet const *packet, long *size, byte *buffer, long buffer_size) const;

	/* Read size bytes in the format selected by packet->endpoint_index. Return false for a
	   missing length, a truncated payload or a part too large for its destination. */
	bool split_link_packet(long size, byte const *buffer, s_link_packet *packet) const;

	bool m_initialized; /* true after initialization even if the endpoints failed to open */
	long m_sequence;    /* next local handshake number, skipping NONE */
	bool m_open;        /* all endpoints opened together */
	s_transport_endpoint *m_endpoints[k_link_endpoint_capacity];
	c_out_of_band_packet_consumer *m_out_of_band_consumer;
	long m_route_count;
	s_link_route m_routes[k_link_route_capacity];
	long m_unknown224;

	/* Traffic counts exclude loopback. Wire bytes include voice, alignment and protocol overhead. */
	s_network_statistics m_payload_sent;
	s_network_statistics m_payload_received;
	s_network_statistics m_wire_sent;
	s_network_statistics m_wire_received;
};

/* At shutdown the shared link drops its routes, closes the endpoints and detaches the gateway. */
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

/* The link's gateway collects messages for one address in each outgoing packet.
   It can exchange messages with a machine before a connection exists. */
struct s_network_message_gateway
{
	/* Dispatch each decoded message with its sender's address if a handler is present.
	   Return false for a debug marker or decoding failure. Earlier messages still take effect. */
	virtual bool read_packet(const s_network_address_and_port *address, s_bitstream *stream);

	byte is_initialized[4]; /* Startup sets the first byte when it attaches the link. */
	c_packet_link *link;
	c_network_message_type_table *codec_table;
	c_session_message_dispatcher *handler;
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

/* Prepare the outgoing stream before startup. Detach an initialized gateway on shutdown. */
class c_lifecycle_gateway : public s_network_message_gateway
{
public:
	c_lifecycle_gateway()
	{
		network_gateway_initialize_bitstream(&outgoing_packet, outgoing_packet_storage);
		link = 0;
		codec_table = 0;
		handler = 0;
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
			handler = 0;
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

/* Network startup points g_session_message_dispatcher at this context so the handler
   can route messages from the gateway and connections to the sessions. */
struct s_network_dispatch_context
{
	s_network_dispatch_context() : initialized(false) {}

	bool initialized;
	byte unknown01[3];
	c_packet_link *link;
	c_network_message_type_table *messages;
	s_network_message_gateway *gateway;
	s_network_observer *observer;
	s_network_session_list *sessions;
};

/* Each slot starts without a session kind or key. Network startup assigns its role and sender. */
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

/* The simulation reads the watcher as s_simulation_world_owner to track players and machines.
   It registers the watcher with the observer as a c_network_channel_owner. */
class c_lifecycle_watcher
{
public:
	/* The host and trust checks always pass. The first two slots share the original code
	   for message_of_the_day_skip_retry. */
	virtual bool slot0(long channel_index) { return true; }
	virtual bool slot1(long channel_index) { return true; }

	/* The watcher always leaves retries to the other owners. The observer sets force when reconnecting. */
	virtual bool channel_may_send(long channel_index, long force);

	/* Ignore connection changes and closures. The watcher supplies no member index. */
	virtual void slot3(long channel_index, long local_sequence, long connected) {}
	virtual void slot4(long channel_index) {}
	virtual long slot5(long channel_index) { return NONE; }

	c_lifecycle_watcher()
	{
		world = 0;
		session = 0;
		channel_monitor = 0;
	}
	~c_lifecycle_watcher() {}

	c_simulation_world_state *world;
	void *channel_monitor; /* The watcher takes the session's observer when it sets up machines. */
	c_network_game_session *session;
	byte machine_and_player_state[sizeof(s_simulation_world_owner) -
		offsetof(s_simulation_world_owner, machine_update_number)];
};

/* simulation_initialize calls simulation_definitions_register to fill both tables.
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

/* The game constructs g_network_runtime_objects once. Network and simulation startup give
   the subsystems pointers to its members. */
class c_lifecycle_network
{
public:
	c_lifecycle_network();
	~c_lifecycle_network();

	c_lifecycle_link link;
	c_network_message_type_table collection;
	c_lifecycle_gateway gateway;
	s_network_dispatch_context handler;
	s_network_observer observer;
	s_network_session_list session_list;
	byte unknown60f4[4];
	c_lifecycle_session sessions[k_network_session_count];
	c_simulation_world_state world;
	c_lifecycle_watcher watcher;
	s_simulation_definition_registry registry;
};

CHECK_SIZE(s_link_route, sizeof(s_link_entry));
CHECK_OFFSET(c_packet_link, m_sequence, offsetof(s_link, sequence));
CHECK_OFFSET(c_packet_link, m_route_count, offsetof(s_link, entry_count));
CHECK_OFFSET(c_packet_link, m_routes, offsetof(s_link, entries));
CHECK_SIZE(c_lifecycle_watcher, sizeof(s_simulation_world_owner));
CHECK_OFFSET(c_lifecycle_watcher, channel_monitor, offsetof(s_simulation_world_owner, channel_monitor));
CHECK_SIZE(c_lifecycle_link, 0x588);
CHECK_SIZE(c_network_message_type_table, 0x5a0);
CHECK_SIZE(c_lifecycle_gateway, 0x660);
CHECK_SIZE(s_network_dispatch_context, 0x18);
CHECK_OFFSET(c_lifecycle_network, gateway, 0xb28);
CHECK_OFFSET(c_lifecycle_network, handler, 0x1188);
CHECK_OFFSET(c_lifecycle_network, observer, 0x11a0);
CHECK_OFFSET(c_lifecycle_network, session_list, 0x60e8);
CHECK_OFFSET(c_lifecycle_network, sessions, 0x60f8);
CHECK_OFFSET(c_lifecycle_network, world, 0x1cb20);
CHECK_OFFSET(c_lifecycle_network, watcher, 0x1dd40);
CHECK_OFFSET(c_lifecycle_network, registry, 0x1e974);

extern c_lifecycle_network g_network_runtime_objects;

#endif
