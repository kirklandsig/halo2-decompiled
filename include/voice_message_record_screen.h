/* The screen that records a voice message of up to 15 seconds to send to another player. */

#ifndef VOICE_MESSAGE_RECORD_SCREEN_H
#define VOICE_MESSAGE_RECORD_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Queue the screen in the requested window and return it. The sender supplies the recording buffer. */
c_ui_screen *__stdcall voice_message_record_screen_load(s_screen_parameters *parameters);

#endif
