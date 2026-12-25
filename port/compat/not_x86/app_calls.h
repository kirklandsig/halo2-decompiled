/* Calls from the native files of the low image. */
#ifndef PORT_APP_CALLS_H
#define PORT_APP_CALLS_H
void port_app_no_room(const char *what);
int port_app_finishing(void);
void port_app_frame(void);
void port_app_wait(void);
void port_app_output_begin(void);
void port_app_output_end(void);
void port_app_callback(void (*call)(void *), void *argument);
unsigned port_app_word(__UINTPTR_TYPE__ address, const char *place);
#define PORT_APP_WORD(p) port_app_word((__UINTPTR_TYPE__)(p), __func__)
#endif
