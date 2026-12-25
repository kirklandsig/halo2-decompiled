/* The question whether the network can be used, which the online tasks and the menus ask before they go
   online. */

#ifndef TRANSPORT_STATE_H
#define TRANSPORT_STATE_H

/* Tells whether the transport layer is set up and its network libraries are running. */
bool __fastcall transport_is_started(void);

#endif
