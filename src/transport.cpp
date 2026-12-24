#include "transport_and_player_cache.h"
// @flags /O2 /Gr
/* TRANSPORT.CPP: the transport layer's startup and shutdown: XNet, Winsock and
   Xbox Live start when the Ethernet link comes up, and the network modules'
   registered transition functions follow them */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "data_array.h"
#include "globals.h"

s_transport_globals g_transport_globals;

/* the last Ethernet link status seen */
DWORD g_transport_ethernet_link_status;

/* the XNet key registry (network_session_codecs.cpp) */
struct s_xnet_registry_entry
{
	bool valid;
	byte unknown1[7];
	XNKID kid;
	XNKEY key;
};



/* the QoS pool (globals.cpp) */



/* the transport address cache and the security keys (network_session_codecs.cpp;
   0x7a840 is not decompiled yet: src/stubs/lane_d.cpp) */
void transport_address_cache_initialize(void);
void qos_attempts_initialize(void);
void qos_attempts_release_all(void);
bool transport_title_address_update(void);
void transport_store_hardware_address(void);

void transport_start_network_libraries(void);
void transport_shutdown(void);

/* record_pool_activate, which retail inlines here (record_pool.cpp is /Ob1) */
static inline void transport_data_make_valid(s_record_pool *data)
{
	data->valid = true;
	record_pool_release_all(data);
}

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

// @retail 0x8d730
void transport_reset(void)
{
	for (long i = 0; i < g_transport_globals.transition_function_count; i++)
	{
		if (g_transport_globals.reset_functions[i])
			g_transport_globals.reset_functions[i](g_transport_globals.contexts[i]);
	}
}

// @retail 0x8d770
void transport_register_transition_functions(transport_transition_function startup, transport_transition_function shutdown, transport_transition_function reset, void *context)
{
	g_transport_globals.initialization_callbacks[g_transport_globals.transition_function_count] = startup;
	g_transport_globals.shutdown_functions[g_transport_globals.transition_function_count] = shutdown;
	g_transport_globals.reset_functions[g_transport_globals.transition_function_count] = reset;
	g_transport_globals.contexts[g_transport_globals.transition_function_count] = context;
	g_transport_globals.transition_function_count++;
}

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

// Starts the network libraries and the online service, then calls the startup functions of the network modules.
// @retail 0x8d840
void transport_start_network_libraries(void)
{
	if (!g_transport_globals.started)
	{
		WSADATA wsa_data = { 0 };
		XNetStartupParams parameters = { 0 };
		parameters.cfgSizeOfStruct = sizeof(parameters);
		parameters.cfgFlags = 0;
		parameters.cfgPrivatePoolSizeInPages = 12;
		parameters.cfgEnetReceiveQueueLength = 8;
		parameters.cfgIpFragMaxSimultaneous = 4;
		parameters.cfgIpFragMaxPacketDiv256 = 8;
		parameters.cfgSockMaxSockets = 24;
		parameters.cfgSockDefaultRecvBufsizeInK = 8;
		parameters.cfgSockDefaultSendBufsizeInK = 8;
		parameters.cfgKeyRegMax = 8;
		parameters.cfgSecRegMax = 40;
		parameters.cfgQosDataLimitDiv4 = 0xff;
		XNetGetEthernetLinkStatus();
		if (XNetStartup(&parameters) == 0)
		{
			if (WSAStartup(MAKEWORD(2, 0), &wsa_data) == 0)
			{
				/* XONLINE_STARTUP_PARAMS is empty; retail passes a zeroed dword */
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
		for (long key = 0; key < 8; key++)
		{
			s_xnet_registry_entry *entry = &(*(s_xnet_registry_entry (*)[8])g_transport_and_bandwidth_globals.key_registry)[key];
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

void __stdcall transport_title_address_forget(long unused);

// Clears the title address and the key registry, and has the address forgotten on shutdown and reset.
// @retail 0x7a840
void transport_address_cache_initialize(void)
{
    memset(&g_transport_and_bandwidth_globals.is_address_cache_ready, 0, 0x144);
    transport_register_transition_functions(0,
        (transport_transition_function)transport_title_address_forget,
        (transport_transition_function)transport_title_address_forget, 0);
    g_transport_and_bandwidth_globals.is_address_cache_ready = 1;
}
