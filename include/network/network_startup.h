/* Network startup connects the packet link, message handlers and channel observer to the sessions
   for parties, joining and matchmaking. They share one set of network objects. */

#ifndef NETWORK_STARTUP_H
#define NETWORK_STARTUP_H

/* Sets up the packet link, message handlers, channel observer and network sessions. Does nothing if they are
   already running. Startup marks the network running even if the packet link fails to open. */
void network_create_subsystems(void);

#endif
