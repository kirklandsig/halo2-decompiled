/* The Ethernet link controls when the network libraries run. Network modules register callbacks
   for startup, shutdown and reset. */

#ifndef TRANSPORT_H
#define TRANSPORT_H

/* Initialize the address cache and probe pool. Try to start the libraries if the link is up. */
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
