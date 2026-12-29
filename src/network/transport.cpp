// @flags /O2 /Gr
/* Starts and stops the transport layer (the console's network libraries and the online service) as the Ethernet
   link comes and goes, and tells the network modules. Start at transport_update.
   link_up records the Ethernet link seen by transport_update. started records whether the network
   libraries and online service all started successfully. */

#include "transport_and_bandwidth.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "data_array.h"
#include "globals.h"
#include "transport.h"
#include "network_session_codecs.h"
#include "layout_checks.h"
#include "transport_title_address_forget.h"
#include "xnet_key_registry.h"

enum
{
	k_transport_pool_pages = 12,
	k_ethernet_receive_queue_length = 8,
	k_ip_fragment_packet_limit = 4,
	k_ip_fragment_size_in_256_bytes = 8,
	k_socket_limit = 24,
	k_socket_buffer_kilobytes = 8,
	k_security_registration_limit = 40,
	k_qos_data_limit_in_dwords = 0xff
};

s_transport_globals g_transport_globals;

DWORD g_transport_ethernet_link_status;

void transport_address_cache_initialize(void);
void transport_start_network_libraries(void);
void transport_shutdown(void);

/* Opens the pool of quality of service probes (they measure the connection to another console) and frees all its
   records. This is record_pool_activate, written out to match the original's code. */
static inline void transport_data_make_valid(s_record_pool *pool)
{
	pool->valid = true;
	record_pool_release_all(pool);
}

// Reads the state of the Ethernet link, keeps it and tells whether the link is active.
static inline bool transport_link_up(void)
{
	DWORD status = XNetGetEthernetLinkStatus();
	if (g_transport_ethernet_link_status != status)
		g_transport_ethernet_link_status = status;
	return (status & XNET_ETHERNET_LINK_ACTIVE) != 0;
}

// Sets up the transport layer, and starts it at once when the Ethernet link is up.
// @retail 0x8d690
void transport_layer_create(void)
{
	memset(&g_transport_globals, 0, sizeof(g_transport_globals));
	transport_address_cache_initialize();
	qos_attempts_initialize();
	g_transport_globals.initialized = true;
	if (transport_link_up())
		transport_start_network_libraries();
}

// Shuts the transport layer down, frees the pool of quality of service probes and forgets all registered
// functions.
// @retail 0x8d6d0
void transport_dispose(void)
{
	if (g_transport_globals.initialized)
	{
		transport_shutdown();
		qos_attempts_release_all();
		if (g_transport_and_bandwidth_globals.qos_attempts)
		{
			data_dispose(g_transport_and_bandwidth_globals.qos_attempts);
			g_transport_and_bandwidth_globals.qos_attempts = 0;
		}
		g_transport_globals.transition_function_count = 0;
		g_transport_globals.initialized = false;
	}
}

// Calls the reset functions of the network modules. The online logon task does this before it calls
// online_logon_finish.
// @retail 0x8d730
void transport_reset(void)
{
	for (long i = 0; i < g_transport_globals.transition_function_count; i++)
	{
		if (g_transport_globals.reset_functions[i])
			g_transport_globals.reset_functions[i](g_transport_globals.contexts[i]);
	}
}

// Stores a network module's functions for startup, shutdown and reset. The transport calls them later with
// context, and a NULL is skipped. There is room for eight modules, and nothing checks that limit.
// @retail 0x8d770
void transport_register_transition_functions(transport_transition_function startup, transport_transition_function shutdown,
	transport_transition_function reset, void *context)
{
	g_transport_globals.initialization_callbacks[g_transport_globals.transition_function_count] = startup;
	g_transport_globals.shutdown_functions[g_transport_globals.transition_function_count] = shutdown;
	g_transport_globals.reset_functions[g_transport_globals.transition_function_count] = reset;
	g_transport_globals.contexts[g_transport_globals.transition_function_count] = context;
	g_transport_globals.transition_function_count++;
}

// Starts the network libraries when the Ethernet link comes up and shuts them down when it goes down. While
// the link is up, it also asks for the console's own address until there is one.
// @retail 0x8d7e0
void transport_update(void)
{
	bool link_up = g_transport_globals.initialized;
	if (link_up)
	{
		if (!transport_link_up())
			link_up = false;
		if (g_transport_globals.link_up != link_up)
		{
			g_transport_globals.link_up = link_up;
			if (link_up)
				transport_start_network_libraries();
			else
				transport_shutdown();
		}
		if (g_transport_globals.link_up && !g_transport_and_bandwidth_globals.is_title_address_resolved)
			transport_title_address_update();
	}
}

// Starts the network libraries and the online service, then calls the startup functions of the network
// modules. If a library or the service fails to start, those before it are shut down again. The settings
// allow 24 sockets with default buffers of 8 KB each way.
// @retail 0x8d840
void transport_start_network_libraries(void)
{
	if (!g_transport_globals.started)
	{
		WSADATA wsa_data = { 0 };
		XNetStartupParams parameters = { 0 };
		parameters.cfgSizeOfStruct = sizeof(parameters);
		parameters.cfgFlags = 0;
		parameters.cfgPrivatePoolSizeInPages = k_transport_pool_pages;
		parameters.cfgEnetReceiveQueueLength = k_ethernet_receive_queue_length;
		parameters.cfgIpFragMaxSimultaneous = k_ip_fragment_packet_limit;
		parameters.cfgIpFragMaxPacketDiv256 = k_ip_fragment_size_in_256_bytes;
		parameters.cfgSockMaxSockets = k_socket_limit;
		parameters.cfgSockDefaultRecvBufsizeInK = k_socket_buffer_kilobytes;
		parameters.cfgSockDefaultSendBufsizeInK = k_socket_buffer_kilobytes;
		parameters.cfgKeyRegMax = k_session_key_count;
		parameters.cfgSecRegMax = k_security_registration_limit;
		parameters.cfgQosDataLimitDiv4 = k_qos_data_limit_in_dwords;

		// Start the services in dependency order so a failure can unwind each earlier startup.
		XNetGetEthernetLinkStatus();
		if (XNetStartup(&parameters) == 0)
		{
			if (WSAStartup(MAKEWORD(2, 0), &wsa_data) == 0)
			{
				/* XOnlineStartup gets the address of one zeroed DWORD to match the original's code. */
				DWORD online_parameters = 0;
				if (XOnlineStartup((XONLINE_STARTUP_PARAMS *)&online_parameters) == 0)
				{
					g_transport_globals.started = true;
					transport_store_hardware_address();
					transport_title_address_update();
					if (!g_transport_and_bandwidth_globals.are_qos_attempts_available)
					{
						transport_data_make_valid(g_transport_and_bandwidth_globals.qos_attempts);
						g_transport_and_bandwidth_globals.are_qos_attempts_available = true;
					}

					// The probe pool is ready. The title address lookup may still be pending.
					for (long i = 0; i < g_transport_globals.transition_function_count; i++)
					{
						if (g_transport_globals.initialization_callbacks[i])
							g_transport_globals.initialization_callbacks[i](g_transport_globals.contexts[i]);
					}
				}
				else
				{
					WSACleanup();
					XNetCleanup();
				}
			}
			else
			{
				XNetCleanup();
			}
		}
	}
}

// Calls the shutdown functions of the network modules, releases the probes and clears the session key registry,
// then shuts down the online service and the network libraries.
// @retail 0x8d970
void transport_shutdown(void)
{
	if (g_transport_globals.started)
	{
		for (long i = 0; i < g_transport_globals.transition_function_count; i++)
		{
			if (g_transport_globals.shutdown_functions[i])
				g_transport_globals.shutdown_functions[i](g_transport_globals.contexts[i]);
		}
		qos_attempts_release_all();
		for (long key = 0; key < k_session_key_count; key++)
		{
			s_xnet_registry_entry *entry = SESSION_KEY_ENTRY(key);
			if (entry->valid)
			{
				XNetUnregisterKey(&entry->kid);
				entry->valid = false;
			}
		}
		g_transport_globals.started = false;
		XOnlineCleanup();
		WSACleanup();
		XNetCleanup();
	}
}

// Clears the cached addresses and key slots, leaving the probe pool and bandwidth estimate alone. Registers a
// function that makes the console's own address (the title address) unknown again at shutdown and reset.
// @retail 0x7a840
void transport_address_cache_initialize(void)
{
	memset(&g_transport_and_bandwidth_globals.is_address_cache_ready, 0,
		offsetof(s_transport_and_bandwidth_globals, are_qos_attempts_available));
	transport_register_transition_functions(0,
		(transport_transition_function)transport_title_address_forget,
		(transport_transition_function)transport_title_address_forget, 0);
	g_transport_and_bandwidth_globals.is_address_cache_ready = 1;
}
