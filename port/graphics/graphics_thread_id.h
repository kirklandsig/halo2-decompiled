/* port/graphics/graphics_thread_id.h says which host thread is running. port_this_thread gives an id
   that the caller keeps in a plain static, and port_same_thread compares two of them. */
#ifndef PORT_GRAPHICS_THREAD_ID_H
#define PORT_GRAPHICS_THREAD_ID_H

#include <pthread.h>

#ifdef _WIN32
#include "../runtime/host_windows.h"
typedef unsigned long port_thread_id;
static inline port_thread_id port_this_thread(void)
{
	return port_host_thread_id();
}
static inline int port_same_thread(port_thread_id a, port_thread_id b)
{
	return a == b;
}
#else
typedef pthread_t port_thread_id;
static inline port_thread_id port_this_thread(void)
{
	return pthread_self();
}
static inline int port_same_thread(port_thread_id a, port_thread_id b)
{
	return pthread_equal(a, b);
}
#endif

#endif
