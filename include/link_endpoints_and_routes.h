/* LINK_ENDPOINTS_AND_ROUTES.H: the network link (src/link_endpoints_and_routes.cpp), as the message
   gateway (src/out_of_band_packets.cpp) sends through it */

#ifndef LINK_ENDPOINTS_AND_ROUTES_H
#define LINK_ENDPOINTS_AND_ROUTES_H

#include "base_definitions.h"
#include "network_address_checks.h"
#include "bitstream.h"

class c_packet_link;

void network_link_send_out_of_band(c_packet_link *link, s_bitstream const *stream, s_network_address_and_port const *address, long *size_out);

#endif
