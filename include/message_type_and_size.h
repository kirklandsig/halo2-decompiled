/* Each network message in a packet starts with an 8-bit type and a 16-bit size. */

#ifndef MESSAGE_TYPE_AND_SIZE_H
#define MESSAGE_TYPE_AND_SIZE_H

struct s_bitstream;
class c_network_message_type_table;

void __fastcall network_message_write_header(s_bitstream *stream, long type, long size);

/* Both outputs are filled before validation. Callers can use them only if the header passes all checks. */
bool __fastcall network_message_read_header(
	s_bitstream *stream, long *type, c_network_message_type_table const *collection, long *size);

#endif
