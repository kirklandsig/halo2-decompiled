/* The message gateway collects messages for one address and sends them in a single packet
   outside any connection. */

#ifndef OUT_OF_BAND_PACKETS_H
#define OUT_OF_BAND_PACKETS_H

struct s_network_message_gateway;
struct s_network_address_and_port;

/* Finish and send the current packet if one is pending. */
void __fastcall network_message_gateway_send_pending_messages(s_network_message_gateway *gateway);

/* Send the current packet if it goes to this address. network_observer_channel_forget_address calls this
   before it drops the address. Two addresses are the same if they have the same length above zero and
   the same bytes. The port does not count, here or in the queue below. */
void __fastcall network_message_gateway_send_pending_messages_to_address(
	s_network_message_gateway *gateway, s_network_address_and_port const *address);

/* Adds a message to the outgoing packet for destination. destination holds a pointer to an
   s_network_address_and_port. type is an e_network_message_type. size is the decoded size in bytes.
   A 1 bit precedes each message and a 0 bit ends the packet. A change of address or lack of room
   for the encoded message and the final bit sends the earlier messages first.
   Returns true if the message fits. Otherwise returns false and leaves an empty packet pending. */
bool __stdcall network_message_out_of_band_queue(
	void *gateway_object, long destination, long type, long size, void *message);

#endif
