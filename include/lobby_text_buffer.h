/* The session lobby keeps each game variant setting in a separate text buffer.
   Both fields share the same 256 character slots, including the terminator. */

#ifndef LOBBY_TEXT_BUFFER_H
#define LOBBY_TEXT_BUFFER_H

#include "base_definitions.h"

union s_lobby_text_buffer
{
	s_lobby_text_buffer();
	word characters[0x100];
	word text[0x100];
};

#endif
