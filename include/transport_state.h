/* Menus and online tasks check the transport before going online. */

#ifndef TRANSPORT_STATE_H
#define TRANSPORT_STATE_H

/* Tells whether the transport layer is set up and its network libraries are running. */
bool __fastcall transport_is_started(void);

#endif
