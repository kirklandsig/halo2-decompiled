/* The network and simulation share one set of objects in g_network_runtime_objects.
   Network startup connects the link, message gateway and observer to three sessions.
   The simulation takes its world, watcher and definition registry from this object. */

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
#include <stddef.h>

struct s_link_route
{
	long connection_index;
	long kind;
	bool pending;
	byte unknown09[3];
	s_network_address_and_port address;
};

struct s_link_packet;
struct s_transport_endpoint;
class c_out_of_band_packet_consumer;

class c_packet_link
{
public:
	c_packet_link();
	void flatten_link_packet(s_link_packet const *packet, long *size, byte *buffer, long buffer_size) const;
	bool split_link_packet(long size, byte const *buffer, s_link_packet *packet) const;
	bool m_initialized;
	long m_sequence;
	bool m_open;
	s_transport_endpoint *m_endpoints[4];
	c_out_of_band_packet_consumer *m_out_of_band_consumer;
	long m_route_count;
	s_link_route m_routes[16];
	long m_unknown224;
	s_network_statistics m_payload_sent;
	s_network_statistics m_payload_received;
	s_network_statistics m_wire_sent;
	s_network_statistics m_wire_received;
};

void network_link_close_connections(c_packet_link *link);
void network_link_close(c_packet_link *link);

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

class c_session_message_dispatcher;
struct s_network_message_gateway
{
	virtual bool read_packet(const s_network_address_and_port *address, s_bitstream *stream);
	byte is_initialized[4];
	c_packet_link *link;
	c_network_message_type_table *codec_table;
	c_session_message_dispatcher *handler;
	bool outgoing_packet_pending;
	byte outgoing_packet_storage[0x603];
	s_network_address_and_port outgoing_packet_address;
	s_bitstream outgoing_packet;
};

// The outgoing stream starts idle with byte alignment. The gateway sets the packet limit when it writes.
static __forceinline void network_gateway_initialize_bitstream(s_bitstream *stream, byte *packet_storage)
{
	stream->byte_alignment = 1;
	stream->size_in_bytes = 0x600;
	stream->mode = 0;
	stream->bit_position = 0;
	stream->checkpoint_count = 0;
	stream->error = false;
	stream->data = packet_storage;
}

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

/* The session manager reaches all three sessions through g_network_session_list. */
struct s_network_session_list
{
	c_network_game_session *sessions[3];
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

class c_lifecycle_session : public c_network_game_session
{
public:
	c_lifecycle_session()
	{
		session_kind = 0;
		out_of_band_sender = 0;
		network_type = NONE;
		state = NONE;
		memset(&session_id_low, 0, 8);
		has_session_key = false;
	}
	~c_lifecycle_session() {}
};

/* The simulation reads the watcher as s_simulation_world_owner to track players and machines
   in the session. The watcher's virtual table starts at 0x450da0. */
class c_lifecycle_watcher
{
public:
	// The first two slots share the original code for message_of_the_day_skip_retry.
	virtual bool slot0(long) { return true; }
	virtual bool slot1(long) { return true; }
	// The third slot always returns false.
	virtual bool slot2(long a, long b);
	virtual void slot3(long, long, long) {}
	virtual void slot4(long) {}
	virtual long slot5(long) { return NONE; }

	c_lifecycle_watcher()
	{
		world = 0;
		session = 0;
		link = 0;
	}
	~c_lifecycle_watcher() {}
	c_simulation_world_state *world;
	void *link;
	c_network_game_session *session;
	byte unknown10[0xc34 - 0x10];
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
	void *entities[32];
	long event_count;
	void *events[32];
};

/* The members occupy 0x1ea7c bytes. New connections share the link, message types, gateway
   for out-of-band traffic and message handler at the start of this object. */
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
	byte unknown60e0[8];
	s_network_session_list session_list;
	byte unknown60f4[4];
	c_lifecycle_session sessions[3];
	c_simulation_world_state world;
	c_lifecycle_watcher watcher;
	s_simulation_definition_registry registry;
};

typedef char lifecycle_link_size[(sizeof(c_lifecycle_link) == 0x588) ? 1 : -1];
typedef char lifecycle_collection_size[(sizeof(c_network_message_type_table) == 0x5a0) ? 1 : -1];
typedef char lifecycle_gateway_size[(sizeof(c_lifecycle_gateway) == 0x660) ? 1 : -1];
typedef char lifecycle_handler_size[(sizeof(s_network_dispatch_context) == 0x18) ? 1 : -1];
typedef char lifecycle_gateway_offset[(offsetof(c_lifecycle_network, gateway) == 0xb28) ? 1 : -1];
typedef char lifecycle_handler_offset[(offsetof(c_lifecycle_network, handler) == 0x1188) ? 1 : -1];
typedef char lifecycle_observer_offset[(offsetof(c_lifecycle_network, observer) == 0x11a0) ? 1 : -1];
typedef char lifecycle_session_list_offset[(offsetof(c_lifecycle_network, session_list) == 0x60e8) ? 1 : -1];
typedef char lifecycle_sessions_offset[(offsetof(c_lifecycle_network, sessions) == 0x60f8) ? 1 : -1];
typedef char lifecycle_world_offset[(offsetof(c_lifecycle_network, world) == 0x1cb20) ? 1 : -1];
typedef char lifecycle_watcher_offset[(offsetof(c_lifecycle_network, watcher) == 0x1dd40) ? 1 : -1];
typedef char lifecycle_registry_offset[(offsetof(c_lifecycle_network, registry) == 0x1e974) ? 1 : -1];

extern c_lifecycle_network g_network_runtime_objects;

#endif
