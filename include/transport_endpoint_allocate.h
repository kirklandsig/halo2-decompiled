/* Allocating an endpoint for network traffic. */

#ifndef TRANSPORT_ENDPOINT_ALLOCATE_H
#define TRANSPORT_ENDPOINT_ALLOCATE_H

#include "base_definitions.h"

struct s_transport_endpoint;

/* Creates an endpoint that has no socket yet; transport_endpoint_open_for_type picks the protocol by the
   type. Returns null when the transport is not started or the allocation fails. */
s_transport_endpoint *__fastcall transport_endpoint_allocate(word type);

#endif
