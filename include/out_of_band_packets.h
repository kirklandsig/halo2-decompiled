/* The message gateway collects messages for one address and sends them in a single packet
   outside any connection. */

#ifndef OUT_OF_BAND_PACKETS_H
#define OUT_OF_BAND_PACKETS_H

struct s_network_message_gateway;
struct s_network_address_and_port;

/* Finish and send the current packet if one is pending. */
void __fastcall network_message_gateway_send_pending_messages(s_network_message_gateway *gateway);

/* network_observer_channel_forget_address flushes pending messages before dropping the address. Both this
   check and the queue compare only the address bytes and their length, ignoring the port. */
void __fastcall network_message_gateway_send_pending_messages_to_address(
	s_network_message_gateway *gateway, s_network_address_and_port const *address);

/* destination holds a pointer to an s_network_address_and_port. size is the decoded message size
   in bytes. A change of address or lack of room for the encoded message and final zero bit sends
   the earlier messages first. Return false if even an empty packet is too small, leaving it pending. */
bool __stdcall network_message_out_of_band_queue(
	void *gateway_object, long destination, long type, long size, void *message);

#endif
