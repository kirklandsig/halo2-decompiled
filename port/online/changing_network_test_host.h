/* The changing network test calls the host through these declarations.
   Both sides include them so the compiler checks the C definitions against
   the calls from the game side, where the default calling convention differs.

   changing_network_test_host.c defines them. Its comments say what cn_tunnel,
   cn_send and cn_socket do and return.
   cn_set_read_clock sets the time the port reads on the calling thread alone.
   Zero restores the host clock on that thread.
   cn_asked_by_game returns how often the game's main thread has asked for the
   list of network cards since the last cn_slow_cards.
   cn_send counts successful sends in the shared counter at counter_index.
   Pass the same index to cn_sent to read that count. */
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
	int count_and_time_at, int datagrams_per_second, int milliseconds, int counter_index);
unsigned int PORT_NET_CALL cn_sent(int counter_index);
void PORT_NET_CALL cn_wait(int child);
int PORT_NET_CALL cn_socket(const char *address_text, int port);
int PORT_NET_CALL cn_socket_send(int s, const char *to, int port, const unsigned char *data, int length);
int PORT_NET_CALL cn_socket_read(int s, unsigned char *data, int length);
void PORT_NET_CALL cn_socket_close(int s);

#ifdef __cplusplus
}
#endif

#endif
