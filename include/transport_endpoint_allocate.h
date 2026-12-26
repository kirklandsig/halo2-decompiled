/* Allocating an endpoint for network traffic. */

#ifndef TRANSPORT_ENDPOINT_ALLOCATE_H
#define TRANSPORT_ENDPOINT_ALLOCATE_H

#include "base_definitions.h"

struct s_transport_endpoint;

/* Save the protocol (e_transport_endpoint_protocol) without opening a socket.
   Return NULL if transport has not started or allocation fails. */
s_transport_endpoint *__fastcall transport_endpoint_allocate(word protocol);

#endif
