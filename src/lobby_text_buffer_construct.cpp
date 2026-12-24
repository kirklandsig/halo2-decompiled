// @flags /O2 /Gr /GL-
#include "lobby_text_buffer.h"

// Holds one text of the session lobby screen, up to 256 characters, empty at first.
// @retail 0x7f8a0
s_lobby_text_buffer::s_lobby_text_buffer()
{
	characters[0] = 0;
}
