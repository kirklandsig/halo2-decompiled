/* port/runtime/crash_frames.h: who called the place a program crashed at, read from the thread's stack, for the crash
   reports of Linux (fault_report_linux.h) and Windows (windows/start_crash.h).

   The game's functions and most of the port's keep a frame pointer: each frame holds the address of the one above it and
   behind that the return address. A library may use that register for something else, and graphics drivers mostly do. Then
   the first frames are looked for on the stack above the stack pointer: several that follow one another, since a word may
   look like a frame by accident. Calls that are over leave frames there too, so the first few callers can, rarely, be
   theirs. */
#ifndef PORT_CRASH_FRAMES_H
#define PORT_CRASH_FRAMES_H

#include <stddef.h>
#include <stdint.h>

/* the program's own code, from start to end (end 0: not known), and how its bytes and a stack's are read: read gives 0
   for memory that is not there */
struct port_program_code
{
	uint32_t start, end;
	int (*read)(uint32_t address, void *bytes, size_t length);
};

#define PORT_FRAME_SPAN 0x100000u /* how far above a frame the next one may lie, and how much of a stack is searched */
#define PORT_FRAMES_PASSED 16     /* the most frames examined for one caller, including the frame with its return address */
#define PORT_FRAMES_ENOUGH 4      /* so many frames that follow one another are no accident */
#define PORT_STACK_WORDS 128      /* how many of a stack's words are read at once */

/* Return 1 if the bytes before AT look like an x86 call in the program.
   A direct call must point inside the program. Store its destination in
   *target. For a call through a register or memory, store 0 instead.
   Return 0 if neither form qualifies. */
static inline int port_call_before(const struct port_program_code *program, uint32_t at, uint32_t *target)
{
	enum { LONGEST = 7 };
	unsigned char code[LONGEST + 1] = {0}; /* the last byte stays 0: for a length of two, call[2] below is that byte */
	unsigned int length;
	if (at < program->start + LONGEST || at > program->end || !program->read(at - LONGEST, code, LONGEST))
		return 0;
	if (code[LONGEST - 5] == 0xe8)
	{
		*target = at + (code[LONGEST - 4] | code[LONGEST - 3] << 8 | code[LONGEST - 2] << 16 |
			(uint32_t)code[LONGEST - 1] << 24);
		if (*target >= program->start && *target < program->end)
			return 1;
	}
	*target = 0;
	for (length = 2; length <= LONGEST; length++)
	{
		/* An indirect call starts with FF and a byte that selects operation 2.
           Its address may need an extra byte for an index and a displacement
           of one or four bytes. That gives two to seven bytes in all.
           The direct call above uses E8 and a four-byte displacement. */
		const unsigned char *call = code + LONGEST - length;
		const unsigned int mode = call[1] >> 6, base = call[1] & 7, indexed = mode != 3 && base == 4;
		const int wide = mode == 2 || (mode == 0 && (indexed ? call[2] & 7 : base) == 5);
		if (call[0] == 0xff && (call[1] >> 3 & 7) == 2 && length == 2 + indexed + (wide ? 4 : mode == 1))
			return 1;
	}
	return 0;
}

/* Return 1 if the function starts with the indirect jump that can lead
   through the library function table. The test checks only the opcode
   and addressing mode. */
static inline int port_jumps_to_library(const struct port_program_code *program, uint32_t function)
{
	unsigned char code[2];
	return program->read(function, code, sizeof(code)) && code[0] == 0xff && code[1] == 0x25;
}

/* Return WORD, the first word of FRAME, if it could point to the next frame.
   It must be a multiple of four and lie above FRAME by at most PORT_FRAME_SPAN
   bytes. Otherwise return 0. This test does not check the return address. */
static inline uint32_t port_frame_above(uint32_t frame, uint32_t word)
{
	return word > frame && word - frame <= PORT_FRAME_SPAN && !(word & 3) ? word : 0;
}

/* Return the next return address in the program and advance *frame past it.
   Skip library frames when the program's bounds are known. If its end is unknown,
   accept the first return address. Examine at most PORT_FRAMES_PASSED frames.
   If no address qualifies, clear *frame and return 0. */
static inline uint32_t port_next_caller(const struct port_program_code *program, uint32_t *frame)
{
	uint32_t words[2], target;
	int passed;
	for (passed = 0; passed < PORT_FRAMES_PASSED && *frame && !(*frame & 3) &&
			program->read(*frame, words, sizeof(words)); passed++)
	{
		*frame = port_frame_above(*frame, words[0]);
		if (!program->end || port_call_before(program, words[1], &target))
			return words[1];
	}
	*frame = 0;
	return 0;
}

/* how many frames follow one another from FRAME on, each with a return address in the program: PORT_FRAMES_ENOUGH at
   most */
static inline int port_linked_frames(const struct port_program_code *program, uint32_t frame)
{
	uint32_t words[2], target;
	int frames = 0;
	while (frames < PORT_FRAMES_ENOUGH && frame && program->read(frame, words, sizeof(words)) &&
			port_call_before(program, words[1], &target))
	{
		frames++;
		frame = port_frame_above(frame, words[0]);
	}
	return frames;
}

/* Read the stack from AT on into WORDS, and return how many of its words are there: PORT_STACK_WORDS at most, fewer in
   front of memory that cannot be read. On Linux a read asks the system. One for each word of a long stack would
   hold the thread for seconds, for minutes where another program watches its calls (strace), and the game with it. */
static inline unsigned int port_stack_words(const struct port_program_code *program, uint32_t at, uint32_t *words)
{
	unsigned int count = PORT_STACK_WORDS;
	while (count && !program->read(at, words, count * sizeof(*words)))
		count /= 2;
	return count;
}

/* Search upward from AT for the first chain of PORT_FRAMES_ENOUGH
   linked frames. The count includes the first frame. If no chain is
   that long, return the start of the first of the longest chains.
   Return 0 if no chain has at least two frames. */
static inline uint32_t port_search_frame(const struct port_program_code *program, uint32_t at)
{
	const uint32_t end = at + PORT_FRAME_SPAN;
	uint32_t words[PORT_STACK_WORDS], found = 0;
	unsigned int count, i;
	int most = 1;
	while (at != end && (count = port_stack_words(program, at, words)) != 0)
		for (i = 0; i < count && at != end; i++, at += sizeof(*words))
		{
			const int frames = port_frame_above(at, words[i]) ? port_linked_frames(program, at) : 0;
			if (frames > most)
			{
				most = frames;
				found = at;
			}
			if (most == PORT_FRAMES_ENOUGH)
				return found;
		}
	return found;
}

/* the frame at which the callers of a crash begin: the frame pointer's, FRAME, where it leads to one, or the start
   of the chain that port_search_frame chooses at or above the stack pointer, STACK */
static inline uint32_t port_crash_frame(const struct port_program_code *program, uint32_t stack, uint32_t frame)
{
	uint32_t along = frame;
	return port_next_caller(program, &along) ? frame : port_search_frame(program, stack);
}

/* Store up to MOST return addresses in CALLERS, innermost first, and return the count.
   If a function keeps no frame pointer and the chain breaks, search the stack
   for the next chain. The search takes time. Pass 0 for STACK to use only the
   chain that starts at FRAME. */
static inline int port_crash_callers(const struct port_program_code *program, uint32_t stack, uint32_t frame,
	uint32_t *callers, int most)
{
	int found = 0;
	frame = port_crash_frame(program, stack, frame);
	while (frame && found < most)
	{
		const uint32_t last = frame, caller = port_next_caller(program, &frame);
		if (caller)
			callers[found++] = caller;
		if (!frame && stack)
			frame = port_search_frame(program, last + 2 * sizeof(last));
	}
	return found;
}

/* Find the return address of a call into the library where the crash occurs.
   Return 0 if no candidate qualifies. The frame chain can start at the
   frame of the function that calls the library. The return address there is
   already in that function's caller, so the call into the library is missing.
   Search for it between the stack pointer and that frame. Calls that have finished leave addresses
   there too.
   If the call into that function gives its start address, choose the closest
   return address above that start whose call could reach a library.
   If the function's start is unknown, take the first such candidate on the stack. */
static inline uint32_t port_library_caller(const struct port_program_code *program, uint32_t stack, uint32_t frame)
{
	uint32_t words[PORT_STACK_WORDS], next, function, target, nearest = 0;
	unsigned int count, i;
	frame = port_crash_frame(program, stack, frame);
	/* If the call leading to this frame goes through a library jump,
           the frame already gives the return address we seek. Skip the search. */
	if (frame <= stack || frame - stack > PORT_FRAME_SPAN || !program->read(frame + sizeof(next), &next, sizeof(next)) ||
			!port_call_before(program, next, &function) || (function && port_jumps_to_library(program, function)))
		return 0;
	while (stack < frame && (count = port_stack_words(program, stack, words)) != 0)
		for (i = 0; i < count && stack < frame; i++, stack += sizeof(*words))
			if (words[i] > function && (!nearest || (function && words[i] < nearest)) &&
					port_call_before(program, words[i], &target) && (!target || port_jumps_to_library(program, target)))
				nearest = words[i];
	return nearest;
}

#endif
