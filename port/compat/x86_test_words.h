/* Generate repeatable inputs and accumulate checksums for vectors_test.c and x86_in_c_test.cpp.
   Each test program starts its own sequence from the same seed. */

#ifndef PORT_X86_TEST_WORDS_H
#define PORT_X86_TEST_WORDS_H

#include <stdint.h>

static uint32_t next_word(void)
{
	static uint64_t state = 0x9e3779b97f4a7c15u;
	state ^= state << 13;
	state ^= state >> 7;
	state ^= state << 17;
	return (uint32_t)(state >> 16);
}

/* Mix one result word into the running checksum. Each test supplies its own starting value. */
static inline uint32_t checksum_word(uint32_t sum, uint32_t word)
{
	sum = (sum ^ word) * 16777619u;
	return sum ^ (sum >> 15);
}

#endif /* PORT_X86_TEST_WORDS_H */
