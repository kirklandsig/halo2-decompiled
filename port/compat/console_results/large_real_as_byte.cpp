// Check how the game packs a value above the top of the scale. The console truncates 2.5 times 255
// to 637 and keeps its low eight bits.

#include "../../../src/base/math/real_quantization.cpp"
#include "check.h"

static void port_test(void)
{
	int const expected_byte = 637 & 0xff;
	real volatile high = 1.0f, value = 2.5f;
	int result = real_pack_byte_rounded_down(0.0f, high, value);

	printf("2.5 on a scale from 0 to 1 gives the byte %d (the console %d)\n", result, expected_byte);
	port_check(result == expected_byte, "a real too large for its byte keeps the low bits");
}
