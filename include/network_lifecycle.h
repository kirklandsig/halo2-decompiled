/* NETWORK_LIFECYCLE.H: the network lifecycle object at 0x528000 (0x1ea7c
   bytes in the image, one global). Its constructor (0x815e0, src/unknown_0815e0.cpp)
   builds the link, the message gateway, the observer, the three sessions, the
   simulation world, the world's watcher and the definition registry in place,
   and its destructor (0x816f0) takes them apart; every other file reaches
   them as members of g_528000. */

#ifndef NETWORK_LIFECYCLE_H
#define NETWORK_LIFECYCLE_H

#include "unknown_11c920.h"

#include "unknown_092870.h"
#include "unknown_092870_2.h"
#include "unknown_075870.h"
#include "unknown_059ad0.h"
#include "unknown_067e10.h"
#include "network_message_types.h"
#include <string.h>
#include <stddef.h>

struct s_link_route
{
	long connection_index;
	long kind;
	bool pending;
	byte unknown09[3];
	s_type_99af70 address;
};

struct s_link_packet;
struct s_transport_endpoint;
class c_type_96c0b1;

class c_class_93590
{
public:
	c_class_93590();
	void function_93590(s_link_packet const *packet, long *size, byte *buffer, long buffer_size) const;
	bool function_93610(long size, byte const *buffer, s_link_packet *packet) const;
	bool m_initialized;
	long m_sequence;
	bool m_open;
	s_transport_endpoint *m_endpoints[4];
	c_type_96c0b1 *m_out_of_band_consumer;
	long m_route_count;
	s_link_route m_routes[16];
	long m_unknown224;
	s_network_statistics m_payload_sent;
	s_network_statistics m_payload_received;
	s_network_statistics m_wire_sent;
	s_network_statistics m_wire_received;
};

void network_link_close_connections(c_class_93590 *link);
void network_link_close(c_class_93590 *link);

class c_lifecycle_link : public c_class_93590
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

class c_class_938e0;
struct s_network_message_gateway
{
	virtual bool read_packet(const s_type_99af70 *address, s_bitstream *stream);
	byte unknown04[4];
	c_class_93590 *link;
	c_type_659ceb *field_c_7;
	c_class_938e0 *handler;
	bool outgoing_packet_pending;
	byte outgoing_packet_storage[0x603];
	s_type_99af70 outgoing_packet_address;
	s_bitstream outgoing_packet;
};

static __forceinline void function_815ec(s_bitstream *arg_0, byte *arg_1)
{
	arg_0->unknown08 = 1;
	arg_0->size_in_bytes = 0x600;
	arg_0->mode = 0;
	arg_0->bit_position = 0;
	arg_0->checkpoint_count = 0;
	arg_0->error = false;
	arg_0->data = arg_1;
}

class c_lifecycle_gateway : public s_network_message_gateway
{
public:
	c_lifecycle_gateway()
	{
		function_815ec(&outgoing_packet, outgoing_packet_storage);
		link = 0;
		field_c_7 = 0;
		handler = 0;
		unknown04[0] = false;
	}
	~c_lifecycle_gateway()
	{
		if (unknown04[0])
		{
			if (link)
			{
				link->m_out_of_band_consumer = 0;
				link = 0;
			}
			handler = 0;
			field_c_7 = 0;
			unknown04[0] = false;
		}
	}
};

/* the three sessions' pointers (g_510578) */
struct s_network_session_list
{
	c_class_58d20 *sessions[3];
};

/* what the link, the message table, the gateway, the observer and the
   sessions are called by (read through g_51056c, src/unknown_08d9f0.cpp) */
struct s_08d9f0_handler
{
	s_08d9f0_handler() : initialized(false) {}
	bool initialized;
	byte unknown01[3];
	c_class_93590 *link;
	c_type_659ceb *messages;
	s_network_message_gateway *gateway;
	s_network_observer *observer;
	s_network_session_list *sessions;
};

class c_lifecycle_session : public c_class_58d20
{
public:
	c_lifecycle_session()
	{
		value14 = 0;
		unknown04 = 0;
		value18 = NONE;
		state = NONE;
		memset(&unknown1c, 0, 8);
		flag24 = false;
	}
	~c_lifecycle_session() {}
};

/* the world's watcher (vtable 0x450da0, src/unknown_08ad30.cpp), as the
   world owner (s_simulation_world_owner) the simulation reaches it through */
class c_lifecycle_watcher
{
public:
	// 0x450da0 and 0x450da4: 0xa45d0, folded (`mov al, 1; ret 4`)
	virtual bool slot0(long) { return true; }
	virtual bool slot1(long) { return true; }
	// 0x450da8: 0x843e0 (src/unknown_08ad30.cpp)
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
	c_class_6a600 *world;
	void *link;
	c_class_58d20 *session;
	byte unknown10[0xc34 - 0x10];
};

/* the simulation definition registry's two tables (filled by 0x67e30
   through 0x82240) */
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

class c_lifecycle_network
{
public:
	c_lifecycle_network();
	~c_lifecycle_network();
	c_lifecycle_link link;                       /* +0x0: the link new connections join */
	c_type_659ceb collection;                    /* +0x588: the message types */
	c_lifecycle_gateway gateway;                 /* +0xb28: what new connections send out-of-band messages through */
	s_08d9f0_handler handler;                    /* +0x1188: the message handler new connections get */
	s_network_observer observer;                 /* +0x11a0 */
	byte unknown60e0[8];
	s_network_session_list session_list;         /* +0x60e8 */
	byte unknown60f4[4];
	c_lifecycle_session sessions[3];             /* +0x60f8 */
	c_class_6a600 world;                         /* +0x1cb20 */
	c_lifecycle_watcher watcher;                 /* +0x1dd40 */
	s_simulation_definition_registry registry;   /* +0x1e974 */
};

typedef char lifecycle_link_size[(sizeof(c_lifecycle_link) == 0x588) ? 1 : -1];
typedef char lifecycle_collection_size[(sizeof(c_type_659ceb) == 0x5a0) ? 1 : -1];
typedef char lifecycle_gateway_size[(sizeof(c_lifecycle_gateway) == 0x660) ? 1 : -1];
typedef char lifecycle_handler_size[(sizeof(s_08d9f0_handler) == 0x18) ? 1 : -1];
typedef char lifecycle_gateway_offset[(offsetof(c_lifecycle_network, gateway) == 0xb28) ? 1 : -1];
typedef char lifecycle_handler_offset[(offsetof(c_lifecycle_network, handler) == 0x1188) ? 1 : -1];
typedef char lifecycle_observer_offset[(offsetof(c_lifecycle_network, observer) == 0x11a0) ? 1 : -1];
typedef char lifecycle_session_list_offset[(offsetof(c_lifecycle_network, session_list) == 0x60e8) ? 1 : -1];
typedef char lifecycle_sessions_offset[(offsetof(c_lifecycle_network, sessions) == 0x60f8) ? 1 : -1];
typedef char lifecycle_world_offset[(offsetof(c_lifecycle_network, world) == 0x1cb20) ? 1 : -1];
typedef char lifecycle_watcher_offset[(offsetof(c_lifecycle_network, watcher) == 0x1dd40) ? 1 : -1];
typedef char lifecycle_registry_offset[(offsetof(c_lifecycle_network, registry) == 0x1e974) ? 1 : -1];

extern c_lifecycle_network g_528000;

#endif
