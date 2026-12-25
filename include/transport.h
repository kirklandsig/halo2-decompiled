/* Startup and shutdown of the transport layer. */

#ifndef TRANSPORT_H
#define TRANSPORT_H

/* Sets up the transport layer, and starts it at once when the Ethernet link is up. */
void transport_layer_create(void);

/* Shuts the transport layer down, frees the pool of quality of service probes and forgets all registered
   functions. */
void transport_dispose(void);

/* Calls the reset functions of the network modules. The online logon task does this before it calls
   online_logon_finish. */
void __fastcall transport_reset(void);

/* Starts the network libraries when the Ethernet link comes up and shuts them down when it goes down.
   While the link is up, it also asks for the console's own address until there is one. */
void __fastcall transport_update(void);

#endif
