/* A network message starts with an 8-bit type and a 16-bit size in bytes of decoded data. */

#ifndef MESSAGE_TYPE_AND_SIZE_H
#define MESSAGE_TYPE_AND_SIZE_H

struct s_bitstream;
class c_network_message_type_table;

/* Writes the message type and decoded byte count to the stream. Supply a type that fits in
   8 bits and a byte count that fits in 16. The writer discards higher bits without reporting
   an error to the caller. */
void __fastcall network_message_write_header(s_bitstream *stream, long type, long size);

/* Reads the message type and decoded byte count and returns true if the stream is valid,
   the type is registered and the byte count falls within its minimum and maximum sizes.
   Both outputs are filled before validation. Use them only on success. */
bool __fastcall network_message_read_header(
	s_bitstream *stream, long *type, c_network_message_type_table const *collection, long *size);

#endif
