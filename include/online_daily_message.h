/* At sign-in the game downloads the message of the day. The menus read the saved message and lobby
   lines in the player's language from n:\message_of_the_day.dat. */

#ifndef ONLINE_DAILY_MESSAGE_H
#define ONLINE_DAILY_MESSAGE_H

/* The file begins with the message and ends with a list of lines for the lobby. */
enum e_daily_message_part
{
	_daily_message_text,
	_daily_message_random_line
};

struct s_name_buffer;

/* True when the request has a kind other than none and its has-data flag is set.
   The saved file may still be missing. */
bool __fastcall message_of_the_day_available(void);

/* Reads the saved message or a random lobby line into output and returns true on success.
   _daily_message_random_line picks a lobby line. A count of zero still selects the first slot.
   Any other mode copies the message. Returns false without changing output if the data is unavailable,
   the read fails or the list has more than 32 lines. */
bool __stdcall message_of_the_day_read(long mode, s_name_buffer *output);

#endif
