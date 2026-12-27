/* port/runtime/crash_frames.h: who called the place a program crashed at, read from the thread's stack, for the crash
   reports of Linux (sse_fixup.c) and Windows (windows/start_crash.h).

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
#define PORT_FRAMES_PASSED 16     /* the frames of libraries passed over to the next caller, at most */
#define PORT_FRAMES_ENOUGH 4      /* so many frames that follow one another are no accident */

/* whether a call in the program's own code ends at the address AT, and in *target where it goes: 0 for one through a
   register or memory */
static inline int port_call_before(const struct port_program_code *program, uint32_t at, uint32_t *target)
{
	enum { LONGEST = 7 };
	unsigned char code[LONGEST + 1] = {0};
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
		/* ff /2: the operand's kind says how long the instruction is */
		const unsigned char *call = code + LONGEST - length;
		const unsigned int mode = call[1] >> 6, base = call[1] & 7, indexed = mode != 3 && base == 4;
		const int wide = mode == 2 || (mode == 0 && (indexed ? call[2] & 7 : base) == 5);
		if (call[0] == 0xff && (call[1] >> 3 & 7) == 2 && length == 2 + indexed + (wide ? 4 : mode == 1))
			return 1;
	}
	return 0;
}

/* whether a function is a jump through the table of the libraries' functions */
static inline int port_jumps_to_library(const struct port_program_code *program, uint32_t function)
{
	unsigned char code[2];
	return program->read(function, code, sizeof(code)) && code[0] == 0xff && code[1] == 0x25;
}

/* the frame above FRAME: its first word, WORD, where that can be the address of one; else 0 */
static inline uint32_t port_frame_above(uint32_t frame, uint32_t word)
{
	return word > frame && word - frame <= PORT_FRAME_SPAN && !(word & 3) ? word : 0;
}

/* the next return address in the program along the frames from *frame, which is moved past it. Those of libraries are passed
   over. Where the frames end it is 0, and so is *frame */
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

/* the first frame from the address AT up with enough others behind it. The stack of a thread may have fewer: then the first
   with the most, but two at least; else 0 */
static inline uint32_t port_search_frame(const struct port_program_code *program, uint32_t at)
{
	const uint32_t end = at + PORT_FRAME_SPAN;
	uint32_t word, found = 0;
	int most = 1;
	for (; most < PORT_FRAMES_ENOUGH && at != end && program->read(at, &word, sizeof(word)); at += sizeof(word))
	{
		const int frames = port_frame_above(at, word) ? port_linked_frames(program, at) : 0;
		if (frames > most)
		{
			most = frames;
			found = at;
		}
	}
	return found;
}

/* the frame at which the callers of a crash begin: the frame pointer's, FRAME, where it leads to one, or the first found
   above the stack pointer, STACK */
static inline uint32_t port_crash_frame(const struct port_program_code *program, uint32_t stack, uint32_t frame)
{
	uint32_t along = frame;
	return port_next_caller(program, &along) ? frame : port_search_frame(program, stack);
}

/* the return addresses along the frames of a crash, innermost first, MOST at most in CALLERS: how many. Where the way
   breaks, at a function that keeps no frame pointer, it goes on at the next frames found. The search takes a while: with 0
   for STACK there is none, and only the frames from FRAME on count */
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

/* the place in the program that called the library a crash is in, where the callers along the frames begin one too far out;
   else 0. The first frame is then the one of the function that called the library, and the call's return address lies between
   the stack pointer and that frame, among those of calls that are over. The first caller's call names the function, so the
   address wanted is the nearest behind its start whose call can have gone to a library */
static inline uint32_t port_library_caller(const struct port_program_code *program, uint32_t stack, uint32_t frame)
{
	uint32_t word, next, function, target, nearest = 0;
	frame = port_crash_frame(program, stack, frame);
	/* (after a call to a library the frame is the library's own, and the callers begin with its) */
	if (frame <= stack || frame - stack > PORT_FRAME_SPAN || !program->read(frame + sizeof(word), &next, sizeof(next)) ||
			!port_call_before(program, next, &function) || (function && port_jumps_to_library(program, function)))
		return 0;
	for (; stack < frame && program->read(stack, &word, sizeof(word)); stack += sizeof(word))
		if (word > function && (!nearest || (function && word < nearest)) && port_call_before(program, word, &target) &&
				(!target || port_jumps_to_library(program, target)))
			nearest = word;
	return nearest;
}

#endif
