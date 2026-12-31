/* port: the native networking, accounts and voice: start-up, clean-up and
   the link (docs/how_it_works.md). online_native.h names the
   other files. Built only when PORT_ONLINE_NATIVE is defined:
   online_offline.cpp and online_service_offline.cpp then leave out
   these families and answer the remaining calls. */

#ifdef PORT_ONLINE_NATIVE

#include "online_native.h"

/* ---- start-up and the link ----------------------------------------------
   The callers (transport.cpp):
   - transport_update 0x8d7e0 (and transport_layer_create 0x8d690 at start-up)
     polls XNetGetEthernetLinkStatus every frame and tests only bit 0
     (XNET_ETHERNET_LINK_ACTIVE). When it comes on,
     transport_start_network_libraries 0x8d840 calls XNetStartup with its
     parameters (12 bytes), WSAStartup(2.0) and XOnlineStartup with a zeroed
     dword, in that order, and starts the transport only when all three return
     0; it cleans up what started when one fails. When the bit goes off,
     transport_shutdown 0x8d970 releases the game's keys and calls
     XOnlineCleanup, WSACleanup and XNetCleanup; no caller reads their results.
   Natively the link is up whenever the port has a host address (its
   settings, online_host.h) and the game's ports are not taken
   (port_is_taken): with no address (no running interface, or
   PORT_ONLINE_ADDRESS=off) it is down, and the game stays offline as the
   stand-ins leave it. XNetStartup takes the two counts the port keeps
   (cfgKeyRegMax keys and cfgSecRegMax associations; 0 keeps the game's 8
   and 40) and the QoS data limit (cfgQosDataLimitDiv4, times 4), reads
   the settings again and returns 0. XNetCleanup drops every key and
   association. */

static bool port_transport_on;                    /* between XNetStartup and XNetCleanup */

int __stdcall XNetStartup(const XNetStartupParams *parameters)
{
	XNetStartupParams usual;
	memset(&usual, 0, sizeof(usual));
	if (!parameters)
		parameters = &usual;
	port_transport_on = true;
	port_machines_start(parameters->cfgKeyRegMax, parameters->cfgSecRegMax);
	port_ports_anew();                     /* the game asks for its ports afresh, with the settings read again */
	port_net_reload();
	port_probes_start(parameters->cfgQosDataLimitDiv4 * 4u);
	return 0;
}

/* Stops the transport, clears the machine and key tables, finishes
   pending QoS results, closes the QoS socket and returns 0.
   The game already releases all its QoS results by this point
   (qos_attempts_release_all 0x7b430).
   The transport may stop because the port gives up its host address
   for a new one. Reloading the settings makes the next frame look for
   the new address without waiting for the next one-second check.
   A system link list opened without a network stays empty. */
int __stdcall XNetCleanup(void)
{
	port_transport_on = false;
	port_machines_end();
	port_probes_end();
	port_net_reload();
	return 0;
}

/* Reports the link as active when the port has a host address and the
   game's ports are available. Without an address it reports the link
   as down and skips port_is_taken.
   After a bind failure on a configured base, the first poll with an
   address reports the link as active. The next poll with an address
   reports it as down even if the port is free by then.
   Polled every frame, it also reads waiting QoS probes, answers and hellos
   and sends hellos and connection probes when due. */
DWORD __stdcall XNetGetEthernetLinkStatus(void)
{
	port_read_anew();
	if (port_transport_on)
		port_hello();
	port_probes_run();
	if (port_transport_on)
		port_update_connections();
	return port_net_link() == 0 && !port_is_taken() ? XNET_ETHERNET_LINK_ACTIVE : 0;
}

/* The online service's start-up and clean-up (xonline.h): the service has
   nothing to start natively, so XOnlineStartup returns S_OK and
   transport_start_network_libraries can start the transport. With an account
   of this machine's (online_accounts.cpp), sign-in starts a task that ends
   in failure. The other services still answer offline (online_service_offline.cpp).
   Both start-up and clean-up go to the online service trace (online_host.h,
   PORT_ONLINE_TRACE) as the stand-ins' recorded calls do. */
static unsigned long port_online_startups;
static unsigned long port_online_cleanups;

HRESULT __stdcall XOnlineStartup(const XONLINE_STARTUP_PARAMS *parameters)
{
	(void)parameters;
	port_net_trace("XOnlineStartup", __builtin_frame_address(0), ++port_online_startups);
	return S_OK;
}

HRESULT __stdcall XOnlineCleanup(void)
{
	port_net_trace("XOnlineCleanup", __builtin_frame_address(0), ++port_online_cleanups);
	return S_OK;
}

#endif
