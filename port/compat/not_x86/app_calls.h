/* Calls from the native files of the low image. */
#ifndef PORT_APP_CALLS_H
#define PORT_APP_CALLS_H
void port_app_no_room(const char *what);
void port_app_keep(const char *text);
int port_app_finishing(void);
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
void port_app_output_begin(void);
void port_app_output_end(void);
void port_app_callback(void (*call)(void *), void *argument);
unsigned port_app_word(__UINTPTR_TYPE__ address, const char *place);
#define PORT_APP_WORD(p) port_app_word((__UINTPTR_TYPE__)(p), __func__)
#endif
