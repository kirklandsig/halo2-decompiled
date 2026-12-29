/* The changing network test calls the host through these declarations.
   Both sides include them so the compiler checks the C definitions against
   the calls from the game side, where the default calling convention differs. */
#ifndef PORT_ONLINE_CHANGING_NETWORK_TEST_HOST_H
#define PORT_ONLINE_CHANGING_NETWORK_TEST_HOST_H

#include "online_host.h"

#ifdef __cplusplus
extern "C" {
#endif

unsigned int PORT_NET_CALL cn_microseconds(void);
unsigned int PORT_NET_CALL cn_processor_microseconds(void);
void PORT_NET_CALL cn_set_read_clock(unsigned int milliseconds);
void PORT_NET_CALL cn_flush(void);
void PORT_NET_CALL cn_slow_cards(int milliseconds);
int PORT_NET_CALL cn_asked_by_game(void);
int PORT_NET_CALL cn_tunnel(const char *name);
void PORT_NET_CALL cn_sleep(int milliseconds);
int PORT_NET_CALL cn_system(const char *command);
void PORT_NET_CALL cn_setenv(const char *name, const char *value);
int PORT_NET_CALL cn_send(const char *from, const char *to, int port, const unsigned char *data, int length,
	int number_at, int rate, int milliseconds, int place);
unsigned int PORT_NET_CALL cn_sent(int place);
void PORT_NET_CALL cn_wait(int child);
int PORT_NET_CALL cn_socket(const char *address_text, int port);
int PORT_NET_CALL cn_socket_send(int s, const char *to, int port, const unsigned char *data, int length);
int PORT_NET_CALL cn_socket_read(int s, unsigned char *data, int length);
void PORT_NET_CALL cn_socket_close(int s);

#ifdef __cplusplus
}
#endif

#endif
