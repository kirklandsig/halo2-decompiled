/* The transport layer's shutdown and reset function for the console's own network address. */

#ifndef TRANSPORT_TITLE_ADDRESS_FORGET_H
#define TRANSPORT_TITLE_ADDRESS_FORGET_H

/* Marks the console's own address as unknown, so that transport_title_address_update looks it up again. */
void __stdcall transport_title_address_forget(long unused);

#endif
