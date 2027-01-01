/* port/runtime/crash_frames_test.cpp: the callers of a crash (crash_frames.h), read from a made-up stack of a made-up
   program. Each case lays out the frames and the calls it needs. The rest of the arrays is still readable. */

#include "test.h"
#include "test_root.h"
#include "crash_frames.h"

/* the made-up program's functions, 0x40 bytes apart, and the stack's words */
#define CODE 0x10000u
#define STACK 0x20000u
#define LIBRARY 0x70001234u
enum { STUB, DRAWS, SHOWS, PLAYS, STARTS, OTHER, FUNCTIONS, WORDS = 48, FUNCTION_SIZE = 0x40 };
static unsigned char code[FUNCTIONS * FUNCTION_SIZE];
static uint32_t stack[WORDS];
static int zero_reads;

static uint32_t function(int which)
{
	return CODE + which * FUNCTION_SIZE;
}

static uint32_t word(int which)
{
	return STACK + which * 4;
}

/* reads the made-up code and stack; 0 for memory that is neither */
static int made_read(uint32_t address, void *bytes, size_t length)
{
	const uint32_t end = address >= STACK ? STACK + sizeof(stack) : CODE + sizeof(code);
	const unsigned char *from;
	size_t i;
	if (!address)
		zero_reads++;
	if (address < CODE || address >= end || length > end - address)
		return 0;
	from = address >= STACK ? (const unsigned char *)stack + (address - STACK) : code + (address - CODE);
	for (i = 0; i < length; i++)
		((unsigned char *)bytes)[i] = from[i];
	return 1;
}

static const struct port_program_code program = {CODE, CODE + sizeof(code), made_read};

/* Writes a direct call of the function TO at byte OFFSET in the function FROM. Gives the address it returns to. */
static uint32_t calls(int from, int offset, int to)
{
	unsigned char *at = code + from * FUNCTION_SIZE + offset;
	const uint32_t back = function(from) + offset + 5, distance = function(to) - back;
	at[0] = 0xe8;
	at[1] = (unsigned char)distance;
	at[2] = (unsigned char)(distance >> 8);
	at[3] = (unsigned char)(distance >> 16);
	at[4] = (unsigned char)(distance >> 24);
	return back;
}

/* the same for a call through a register */
static uint32_t calls_by_pointer(int from, int offset)
{
	unsigned char *at = code + from * FUNCTION_SIZE + offset;
	at[0] = 0xff;
	at[1] = 0xd0;
	return function(from) + offset + 2;
}

/* writes a frame to the stack's word AT: the address of the frame above it, and the return address */
static void frame(int at, uint32_t above, uint32_t back)
{
	stack[at] = above;
	stack[at + 1] = back;
}

static uint32_t shows_draws, plays_shows, starts_plays;

/* Sets up the usual call chain. STARTS calls PLAYS, PLAYS calls SHOWS, and SHOWS calls DRAWS.
   The frames of DRAWS, SHOWS and PLAYS hold the return addresses in their callers.
   The stack pointer starts at the first word of the stack. */
static void lay_out()
{
	test_fill(code, 0x90, sizeof(code)); /* x86 no-operation instructions */
	test_fill(stack, 0, sizeof(stack));
	code[STUB * FUNCTION_SIZE] = 0xff; /* a jump through the table of the libraries' functions */
	code[STUB * FUNCTION_SIZE + 1] = 0x25;
	shows_draws = calls(SHOWS, 8, DRAWS);
	plays_shows = calls(PLAYS, 8, SHOWS);
	starts_plays = calls(STARTS, 8, PLAYS);
	frame(20, word(28), shows_draws);
	frame(28, word(36), plays_shows);
	frame(36, 0, starts_plays);
}

/* whether the callers are these three, by the stack and frame pointers given */
static bool found_all(uint32_t stack_pointer, uint32_t frame_pointer)
{
	uint32_t callers[8];
	return port_crash_callers(&program, stack_pointer, frame_pointer, callers, 8) == 3 && callers[0] == shows_draws &&
		callers[1] == plays_shows && callers[2] == starts_plays;
}

/* the callers along the frames, with a frame pointer that is right, wrong or leads nowhere */
static void test_callers()
{
	uint32_t callers[8];
	lay_out();
	TEST_CHECK("port_crash_callers", "the callers along the frame pointer", found_all(word(0), word(20)));
	TEST_CHECK("port_crash_callers", "a frame pointer that holds something else", found_all(word(0), 0x10) && found_all(word(0), 7) &&
		found_all(word(0), LIBRARY) && found_all(word(0), 0));
	frame(8, 0, function(OTHER));
	TEST_CHECK("port_crash_callers", "the address of a function is no caller", found_all(word(0), word(8)));
	TEST_CHECK("port_crash_callers", "no search without the stack pointer", port_crash_callers(&program, 0, 0x10, callers, 8) == 0 &&
		port_crash_callers(&program, 0, 0, callers, 8) == 0 && found_all(0, word(20)) && !zero_reads);
	TEST_CHECK("port_crash_callers", "no more than are asked for", port_crash_callers(&program, word(0), word(20), callers, 2) == 2);
	frame(4, word(6), LIBRARY);
	frame(6, word(20), LIBRARY);
	TEST_CHECK("port_crash_callers", "a library's own frames are passed over", found_all(word(0), word(4)));
	frame(4, word(40), shows_draws); /* one frame alone, by accident */
	TEST_CHECK("port_crash_callers", "the longest chain of frames", found_all(word(0), 0x10));
	lay_out();
	frame(28, 0, 0);
	frame(36, 0, 0);
	/* A stack search skips a lone frame, but a valid frame pointer finds it. */
	TEST_CHECK("port_crash_callers", "a frame alone is found by nobody", port_crash_callers(&program, word(0), 0x10, callers, 8) == 0 &&
		port_crash_callers(&program, word(0), word(20), callers, 8) == 1);
	lay_out();
	frame(20, 0x10, shows_draws);
	TEST_CHECK("port_crash_callers", "resume the search after a dead end using the stack pointer", found_all(word(0), word(20)) &&
		port_crash_callers(&program, 0, word(20), callers, 8) == 1);
	lay_out();
	frame(36, word(WORDS), starts_plays);
	TEST_CHECK("port_crash_callers", "an end at memory that is not there", found_all(word(0), word(20)) && found_all(word(0), 0x10));
	frame(36, word(38) + 2, starts_plays); /* an address between two stack words */
	TEST_CHECK("port_crash_callers", "an end at an odd address", found_all(word(0), word(20)));
}

/* Checks that the search finds the return address of the call into
   the library where the crash occurs. It expects zero if the frame
   chain already includes that call or the stack has no suitable address. */
static void test_library_caller()
{
	uint32_t draws_library, back;
	lay_out();
	draws_library = calls_by_pointer(DRAWS, 0x20);
	stack[16] = draws_library;
	TEST_CHECK("port_library_caller", "the function that called the library", port_library_caller(&program, word(0), word(20)) ==
		draws_library && port_library_caller(&program, word(0), 0x10) == draws_library);
	stack[2] = calls_by_pointer(OTHER, 0x20);
	stack[4] = calls(DRAWS, 0x10, OTHER);
	TEST_CHECK("port_library_caller", "not another function's call, nor one inside the program",
		port_library_caller(&program, word(0), word(20)) == draws_library);
	back = calls(DRAWS, 0x18, STUB);
	stack[6] = back;
	TEST_CHECK("port_library_caller", "a call through the table of the libraries' functions",
		port_library_caller(&program, word(0), word(20)) == back);
	frame(18, word(20), back); /* the library keeps the frame pointer on the stack, right below the return address */
	TEST_CHECK("port_library_caller", "none where the callers begin with it", port_library_caller(&program, word(0), word(18)) == 0);
	lay_out();
	stack[2] = calls_by_pointer(DRAWS, 0x20);
	stack[24] = calls_by_pointer(SHOWS, 0x20);
	TEST_CHECK("port_library_caller", "not the call of a function before it", port_library_caller(&program, word(0), word(28)) == stack[24]);
	lay_out();
	TEST_CHECK("port_library_caller", "none that is not on the stack", port_library_caller(&program, word(0), word(20)) == 0);
}

/* how often a long stack with no frames on it was read */
static int quiet_reads;

static int quiet_read(uint32_t address, void *bytes, size_t length)
{
	quiet_reads++;
	if (address < STACK)
		return 0;
	memset(bytes, 0, length);
	return 1;
}

/* Checks that a search of the full stack range reads many words at once.
   The test counts reads because each real read on Linux makes the thread wait
   for the system. */
static void test_long_stack()
{
	const struct port_program_code quiet = {CODE, CODE + sizeof(code), quiet_read};
	const int words = PORT_FRAME_SPAN / 4, enough = words / 100;
	uint32_t callers[8];
	quiet_reads = 0;
	TEST_CHECK("port_crash_callers", "a long stack is read many words at a time",
		port_crash_callers(&quiet, word(0), 0x10, callers, 8) == 0 && quiet_reads < enough);
}

int main()
{
	test_own_root();
	test_callers();
	test_library_caller();
	test_long_stack();
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
