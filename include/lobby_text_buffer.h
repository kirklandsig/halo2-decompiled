/* The session lobby and matchmaking screens show game variant settings one per line.
   Each line holds the setting's name, the screen's separator and the selected value. */

#ifndef LOBBY_TEXT_BUFFER_H
#define LOBBY_TEXT_BUFFER_H

#include "base_definitions.h"
#include "screen_widgets.h"

/* Both names refer to the same line. The constructor clears only its first character. */
union s_lobby_text_buffer
{
	s_lobby_text_buffer();
	word characters[k_ui_text_capacity];
	word text[k_ui_text_capacity];
};

#endif
