/* Allocating an endpoint for network traffic. */

#ifndef TRANSPORT_ENDPOINT_ALLOCATE_H
#define TRANSPORT_ENDPOINT_ALLOCATE_H

#include "base_definitions.h"

struct s_transport_endpoint;

/* Allocate and return an endpoint for the given protocol (e_transport_endpoint_protocol).
   The endpoint stores the protocol but has no open socket.
   Return NULL if transport has not started or allocation fails. */
s_transport_endpoint *__fastcall transport_endpoint_allocate(word protocol);

#endif
