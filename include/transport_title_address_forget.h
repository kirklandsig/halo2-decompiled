/* The transport layer's shutdown and reset function for the console's own network address. */

#ifndef TRANSPORT_TITLE_ADDRESS_FORGET_H
#define TRANSPORT_TITLE_ADDRESS_FORGET_H

/* Invalidates the console's cached network address. Clears is_title_address_resolved and
   has_own_address in g_transport_and_bandwidth_globals (transport_and_bandwidth.h) while keeping
   the stored address bytes. The next transport update with a live link retries the lookup. */
void __stdcall transport_title_address_forget(long unused);

#endif
