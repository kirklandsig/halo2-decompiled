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

/* Returns true once the message is in the outgoing packet for destination.
   destination holds a pointer to an s_network_address_and_port. size is the decoded message size
   in bytes. A change of address sends the earlier messages first. So does a lack of room for the
   encoded message and the 0 bit that ends the packet. Returns false if even an empty packet is too small. That empty
   packet then stays pending. */
bool __stdcall network_message_out_of_band_queue(
	void *gateway_object, long destination, long type, long size, void *message);

#endif
