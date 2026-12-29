/* The screen that records a voice message of up to 15 seconds to send to another player. */

#ifndef VOICE_MESSAGE_RECORD_SCREEN_H
#define VOICE_MESSAGE_RECORD_SCREEN_H

class c_ui_screen;
struct s_screen_parameters;

/* Queues the screen in the requested window and returns it. Through s_voice_record_screen_view
   (xbox_live_message_send_screen.h), the sender then supplies the buffer, its capacity in bytes and
   pointers to receive the recorded byte count and duration in milliseconds. */
c_ui_screen *__stdcall voice_message_record_screen_load(s_screen_parameters *parameters);

#endif
