/* Native code in the game image calls these functions to coordinate
   with the host app. Check addresses with PORT_APP_WORD before passing
   them to game code that stores only four bytes. */
#ifndef PORT_APP_CALLS_H
#define PORT_APP_CALLS_H
void port_app_no_room(const char *what);
/* The lines that stay in the report of a run, by what they are about. A later text takes the place of the one before. */
enum port_app_kept { PORT_KEPT_SOUND, PORT_KEPT_FILMS, PORT_KEPT_PACKS };
void port_app_keep(enum port_app_kept about, const char *text);
int port_app_finishing(void);
int port_app_closing(void); /* 1 once the app has asked for the game's close: from then on it is silent */
void port_app_frame(void);
void port_app_wait(void);
#ifdef __ANDROID__
/* the port inside the Android app, and not a program of its own there */
#define PORT_ANDROID_APP 1
void port_android_begin_picture(void);
void port_android_shown(unsigned long frame, const void *pixels, unsigned width, unsigned height, unsigned pitch);
void port_android_program_made(void);
int port_android_preparing(void);
void port_android_keep_programs(void);
#endif
/* Tells the app's screen that the graphics driver owes an answer (0), or that it has given it (1). */
void port_android_driver_answers(int answers);
/* How long a pause waits in all, for the graphics driver and for a save, and how long a change of the screen waits for
   the driver, in milliseconds. The system calls an app dead whose main thread stands for about five seconds. */
#ifndef PORT_APP_PAUSE_MS
#define PORT_APP_PAUSE_MS 3000
#endif
/* Bracket each sound write so a pause can wait for it to finish. */
void port_app_output_begin(void);
void port_app_output_end(void);
/* Run a game callback on this thread with a stack below 4 GB.
   If it needs a temporary stack, skip the call during shutdown or on allocation failure. */
void port_app_callback(void (*call)(void *), void *argument);
unsigned port_app_word(__UINTPTR_TYPE__ address, const char *place);
#define PORT_APP_WORD(p) port_app_word((__UINTPTR_TYPE__)(p), __func__)
#endif
