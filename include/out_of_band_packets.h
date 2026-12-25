/* The message gateway, which carries messages outside of any connection. */

#ifndef OUT_OF_BAND_PACKETS_H
#define OUT_OF_BAND_PACKETS_H

struct s_network_message_gateway;
struct s_network_address_and_port;

void __fastcall network_message_gateway_send_pending_messages(s_network_message_gateway *gateway);

/* network_observer_channel_forget_address flushes pending messages before dropping the address. Both this
   check and the queue compare only the address bytes and their length, ignoring the port. */
void __fastcall network_message_gateway_send_pending_messages_to_address(
	s_network_message_gateway *gateway, s_network_address_and_port const *address);

/* object is the gateway and destination points to the address. */
bool __stdcall network_message_of_band_queue(
	void *object, long destination, long type, long size, void *message);

#endif
