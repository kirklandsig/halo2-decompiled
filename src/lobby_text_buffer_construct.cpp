// @flags /O2 /Gr /GL-
// Each 256-character buffer for a game variant setting in the session lobby starts empty.

#include "lobby_text_buffer.h"

// @retail 0x7f8a0
s_lobby_text_buffer::s_lobby_text_buffer()
{
	characters[0] = 0;
}
