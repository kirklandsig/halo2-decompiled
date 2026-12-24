/* port/macos/guest_bias.h: where the window of the game's 4-byte addresses lies in a Mac process. A multiple of 4 GB.
   memory.s holds the same number as a shift. */
#define GUEST_BIAS 0x10000000000ULL
