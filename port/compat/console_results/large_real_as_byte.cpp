// port/compat/console_results/large_real_as_byte.cpp: a real too large for the byte it is packed into
// (src/motion_smoothing.cpp). The console keeps the low bits of the whole number.

#include "../../../src/motion_smoothing.cpp"
#include "check.h"

static void port_test(void)
{
	real volatile high = 1.0f, value = 2.5f;
	int result = real_pack_byte_rounded_down(0.0f, high, value);

	printf("2.5 on a scale from 0 to 1 gives the byte %d (the console %d)\n", result, 637 & 0xff);
	port_check(result == (637 & 0xff), "a real too large for its byte keeps the low bits");
}
