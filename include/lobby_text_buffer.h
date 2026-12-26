/* The session lobby displays a separate line of text for each game variant setting. */

#ifndef LOBBY_TEXT_BUFFER_H
#define LOBBY_TEXT_BUFFER_H

#include "base_definitions.h"
#include "screen_widgets.h"

/* One setting in the lobby screen. Both names refer to the same text, initially empty. */
union s_lobby_text_buffer
{
	s_lobby_text_buffer();
	word characters[k_ui_text_capacity];
	word text[k_ui_text_capacity];
};

#endif
