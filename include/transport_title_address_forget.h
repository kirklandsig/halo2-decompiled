/* The transport layer's shutdown and reset function for the console's own network address. */

#ifndef TRANSPORT_TITLE_ADDRESS_FORGET_H
#define TRANSPORT_TITLE_ADDRESS_FORGET_H

/* Clear both address flags but keep the bytes. The next transport update with a live link retries the lookup. */
void __stdcall transport_title_address_forget(long unused);

#endif
