/* Starts and stops the transport layer (the console's network libraries and the online service) as the
   Ethernet link comes and goes. Network modules register callbacks for startup, shutdown and reset with
   transport_register_transition_functions in src/network/transport.cpp. */

#ifndef TRANSPORT_H
#define TRANSPORT_H

/* Set up the transport layer. Clear the cached addresses and session keys, and allocate the pool of quality
   of service probes, which measure connections to other consoles and to the online service.
   Try to start the libraries if the link is up. */
void transport_layer_create(void);

/* Shut down the libraries, free the probe pool and forget the callbacks.
   Do nothing if the transport layer is uninitialized. */
void transport_dispose(void);

/* Calls the reset functions of the network modules. The online logon task does this before it calls
   online_logon_finish. */
void __fastcall transport_reset(void);

/* Start the libraries when the Ethernet link comes up and shut them down when it goes down.
   Do nothing before initialization. While the link is up, keep asking for the console's own
   address until there is one. */
void __fastcall transport_update(void);

#endif
