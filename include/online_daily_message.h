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

/* Checks whether the request allows reading the message. The file itself may still be missing. */
bool __fastcall message_of_the_day_available(void);

/* Copies the message, or one randomly chosen line, to output. Returns false without changing output
   if the data is unavailable or the read fails. */
bool __stdcall message_of_the_day_read(long mode, s_name_buffer *output);

#endif
