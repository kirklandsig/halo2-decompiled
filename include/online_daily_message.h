/* The message of the day: it is downloaded at logon, unpacked, and kept in n:\message_of_the_day.dat, from
   where the menus read it. */

#ifndef ONLINE_DAILY_MESSAGE_H
#define ONLINE_DAILY_MESSAGE_H

struct s_name_buffer;

/* Checks whether the request allows reading the message. The file itself may still be missing. */
bool __fastcall message_of_the_day_available(void);

/* What message_of_the_day_read reads. */
enum e_daily_message_part
{
	_daily_message_text,
	_daily_message_random_line
};

/* Reads an e_daily_message_part. */
bool __stdcall message_of_the_day_read(long mode, s_name_buffer *output);

#endif
