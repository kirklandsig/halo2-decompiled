/* What the Linux backend reads and writes. The kernel's two time words
   follow the host, even when the test itself has four-byte longs. */
#ifndef PORT_TEST_EVENT_H
#define PORT_TEST_EVENT_H

struct host_input_event
{
#ifdef PORT_ARM64_32
	unsigned long long seconds, microseconds;
#else
	unsigned long seconds, microseconds;
#endif
	unsigned short type, code;
	long value;
};

#endif
