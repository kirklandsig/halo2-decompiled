/* port/macos/pass/guest_bias.h: where the window of the game's 4-byte addresses lies in a Mac process: at a multiple of
   4 GB. port/macos/memory.s has the same number. */
#define GUEST_BIAS 0x10000000000ULL
