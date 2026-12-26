/* A network message starts with an 8-bit type and a 16-bit size in bytes of decoded data. */

#ifndef MESSAGE_TYPE_AND_SIZE_H
#define MESSAGE_TYPE_AND_SIZE_H

struct s_bitstream;
class c_network_message_type_table;

void __fastcall network_message_write_header(s_bitstream *stream, long type, long size);

/* Fills both outputs before validation. Returns true only for a valid stream and a registered type whose
   minimum and maximum sizes include the decoded size. */
bool __fastcall network_message_read_header(
	s_bitstream *stream, long *type, c_network_message_type_table const *collection, long *size);

#endif
