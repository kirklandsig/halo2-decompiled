/* port/runtime/sse_fixup.c handles SSE instructions that fault because
   their memory operands miss a required 16-byte boundary. It serves every
   program that links the runtime on 32-bit x86 Linux and Windows.
   On Linux it also reports crashes and stack overflows, sends the program
   an interrupt and limits how long shutdown can take.

   Start at port_sse_vectored on Windows or port_sse_handler on Linux.
   Both use port_sse_decode to recognize an instruction. For shutdown on
   Linux, start at port_host_interrupt and port_host_end_limit.

   Why. The console's compiler happens to put some of the game's stack
   buffers on a 16-byte boundary, and the game's code then reads the
   objects it builds in them with SSE moves that need one (movaps and its
   kind). The port's compiler owes a char array no alignment (on the 32-bit
   x86 targets a local array of any size is aligned to 1; only the 64-bit
   targets' ABI gives a large one 16), so there such a move faults: a
   general protection fault, for which the processor gives no address.
   In havok_tree_walk_ray_cells the game build now gives the leaf's char
   buffer[0x100] a 16-byte boundary of its own. The
   port's compile command (-fmax-type-align=4, port/probe.py) has a vector
   read through a pointer with an instruction that takes any address. What
   that leaves is a type declared with a boundary of its own that lies in
   such a buffer, and the moves the game wrote in assembly blocks: the
   runtime answers those, for every place and for every run.

   What. When the faulting instruction is one of those below and its memory
   operand is not on a 16-byte boundary, the fault handler does it itself on
   the XMM register in the interrupted thread's saved state, and the thread
   goes on after the instruction:

   - the moves: 0f 28 and 0f 29 (movaps; movapd with the 66 prefix), 0f 2b
     (movntps; movntpd with 66), 66 0f 6f and 66 0f 7f (movdqa), 66 0f e7
     (movntdq);
   - the packed instructions of SSE and SSE2 that compute on 16 bytes of
     memory (PORT_SSE_PACKED, below, and the shuffles and compares): sums,
     products, compares, the bits of floats, doubles and whole numbers.
     Unoptimised, the compiler reads memory into a register with a move
     before it computes. Optimised, as players have the game, it lets the
     packed instruction read the memory: 32 times through a pointer or an
     index, all but one of them in the physics.

   Any 32-bit memory operand goes (a base, an index with its scale, a
   displacement). Except for the shuffles, a packed instruction is done by the
   same instruction on two registers of the handler's own, with the thread's rounding and its rule for
   very small numbers; the marks it leaves (a result that was rounded, a
   division by zero) are added to the thread's. An error the thread asked to be
   stopped at is marked and not stopped at; the game asks for none.

   Memory. The 16 bytes are read or written only when the host says
   they can be: on Linux through process_vm_readv and process_vm_writev on
   the process itself (an address that is not mapped, or a store to a page
   that is not writable, fails there and not in the handler), or through a
   pipe where the system refuses the two calls; on Windows
   after VirtualQuery says every page of the 16 bytes is committed and
   readable, or writable for a store. If process_vm_writev writes only
   the first part of a store because the next page refuses it, the handler
   tries to restore the original bytes. It does not check whether that
   write succeeds. If the handler cannot complete the instruction, it
   passes the fault on as described below.

   What happens to a fault the fix-up cannot handle. On Linux the fix-up
   calls the previous signal handler directly. This can be the crash
   report in port/link.py's run image or a test host's own handler.
   If the previous action is the default or ignores the signal, the
   fix-up sets the default action. A faulting instruction runs again
   and the process ends. A signal sent by a program does not recur on
   its own, so the fix-up sends it again.
   On Windows the fix-up is the first vectored exception handler.
   It passes every exception it cannot fix to the remaining handlers.
   The startup code's crash report comes last (windows/start.c).

   Reports. Each of the first 64 places (instruction addresses) is written once to
   the standard error with the instruction, its address and the callers found on
   the frame pointer chain (the game's code keeps a frame pointer;
   only return addresses inside the program's image are named when its bounds are known),
   and a count at 1000 moves and each power of ten after ("N moves made
   unaligned so far, at P places": "at 1 place" for one, and "places or
   more" once the list is full); the first 64 places are
   kept (port_sse_fixup_count). The text is made and written without the
   C library's print (a fault can come in the middle of it).

   The switch. HALO2_PORT_SSE_FIXUP=0 turns it off (the moves fault as
   before, and the handler is there for no signal); any other value, or
   none, leaves it on.

   A stack overflow on Linux. The kernel puts a signal's frame
   on the faulting thread's stack, so a fault on a thread whose stack is
   used up runs no handler at all: the kernel ends the process by SIGSEGV
   with nothing written (measured: no line of the run image's report, of
   the fix-up's or of a test's own handler). The fix-up's action asks for
   the alternate signal stack (SA_ONSTACK), and each thread needs one set
   up for that to do anything: port_host_fault_stack (host_faults.h) gives
   the calling thread one of its own, 64 KB at least (four times the
   kernel's least for a signal's frame when that is more) with a page
   below it that faults, freed when the thread ends (a thread key's
   destructor), and keeps the thread's stack's ends in a table. The
   constructor below calls it for the main thread, the runtime's thread
   start for every thread the game starts (clock_threads.c), and the
   gamepad backends' threads at their start. A thread that has an
   alternate stack already keeps it. HALO2_PORT_FAULT_STACK=0 gives none.
   Then the handler, on that stack, takes a fault with an address in the
   thread's stack or just below it for a stack overflow, writes one line
   ("port runtime: stack overflow on thread ...": the instruction, the
   address, the stack pointer, the thread's stack and the callers), and
   the fault goes on as any other (above): to the run image's report, or
   the default action, so the process ends as it did. On Windows the
   startup code reserves room for a crash report on stacks large enough
   to hold it (windows/start_crash.h). The call to port_host_fault_stack
   in host_windows_threads.c reports whether that startup code is present.

   A crash on Linux. With the default action the kernel ends
   the process and writes nothing: the shell of a terminal says one word,
   and a player who started the game from the file manager has a window
   that is gone. So the handler is also there for the other signals of a
   crash (a bus error, an instruction the processor does not have, an
   arithmetic fault, the program's own abort), each with the action that
   was there before as its next, and it writes one line in words ("port
   runtime: the game crashed: ...": what, the access, the instruction and
   the library it is in with the distance from its start, the callers; for
   a crash in a library and for a call to where there is no code, the place
   that made the call). It comes
   in front of any other handler's report too: a player's program has
   port/link's, which gives the signal, addresses and registers, and the PC check knows a crash by
   this line. Then the message window where nobody reads the lines
   (port_player_crashed, player.c), and the fault goes on as above. A report
   that writes many lines after it calls port_fault_last_words, so that the
   end of the log has words too. A signal
   another program sent is no crash: it goes on without a word.

   Where it is put in place. A constructor (below) calls
   port_sse_fixup_install when the program starts. On Linux that is a
   constructor with no priority, which runs after those with one and, among
   the rest, in the order of the link: port/link.py's run image installs
   its own fault report from the first object of its link, so the fix-up
   comes after it and keeps it as the next handler. Host code that sets a
   SIGSEGV action later calls port_sse_fixup_install again (host_faults.h).
   On Windows the vectored handler runs before the start-up's unhandled
   exception filter.

   Plain C for the 32-bit x86 hosts; on Windows only the compiler's own
   headers (host_windows.h), and every Windows call here is one whose name
   the game does not use. */

#define _GNU_SOURCE

#if defined(__i386__)

#ifdef _WIN32
#include "host_windows.h" /* getenv, strcmp, memcpy, write */
#else
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#endif

#include "crash_frames.h"
#include "host_faults.h"
#include "host_settings.h"

#define PORT_SSE_PLACES 64       /* the places kept and reported */
#define PORT_SSE_CALLERS 8       /* callers a place's report names at most */

/* ---- the instructions ---- */

struct port_sse_move
{
	uint32_t address;      /* the memory operand */
	unsigned int length;   /* the instruction's bytes */
	unsigned int xmm;      /* the XMM register, 0 to 7 */
	int store;             /* 1: register to memory; 0: memory to register */
	unsigned int packed;   /* 0: a move; else the PORT_SSE_KEY of one that computes */
	unsigned int number;   /* the byte behind the operand, where it has one */
	const char *name;      /* the instruction, for the report */
};

/* an instruction by its prefix (0, or the byte 0x66, 0xf3 or 0xf2) and the
   byte behind its 0f */
#define PORT_SSE_KEY(prefix, code) ((prefix) << 8 | (code))

/* the packed instructions with two registers and no byte behind them. The
   ones that read half of a register's bytes, which need no boundary, are not
   among them (cvtps2pd, cvtdq2pd) */
#define PORT_SSE_PACKED(EACH) \
	EACH(0, 0x14, "unpcklps") EACH(0, 0x15, "unpckhps") EACH(0, 0x51, "sqrtps") EACH(0, 0x52, "rsqrtps") EACH(0, 0x53, "rcpps") \
	EACH(0, 0x54, "andps") EACH(0, 0x55, "andnps") EACH(0, 0x56, "orps") EACH(0, 0x57, "xorps") EACH(0, 0x58, "addps") \
	EACH(0, 0x59, "mulps") EACH(0, 0x5b, "cvtdq2ps") EACH(0, 0x5c, "subps") EACH(0, 0x5d, "minps") EACH(0, 0x5e, "divps") \
	EACH(0, 0x5f, "maxps") \
	EACH(0x66, 0x14, "unpcklpd") EACH(0x66, 0x15, "unpckhpd") EACH(0x66, 0x51, "sqrtpd") EACH(0x66, 0x54, "andpd") \
	EACH(0x66, 0x55, "andnpd") EACH(0x66, 0x56, "orpd") EACH(0x66, 0x57, "xorpd") EACH(0x66, 0x58, "addpd") EACH(0x66, 0x59, "mulpd") \
	EACH(0x66, 0x5a, "cvtpd2ps") EACH(0x66, 0x5b, "cvtps2dq") EACH(0x66, 0x5c, "subpd") EACH(0x66, 0x5d, "minpd") \
	EACH(0x66, 0x5e, "divpd") EACH(0x66, 0x5f, "maxpd") EACH(0xf3, 0x5b, "cvttps2dq") EACH(0x66, 0xe6, "cvttpd2dq") \
	EACH(0xf2, 0xe6, "cvtpd2dq") \
	EACH(0x66, 0x60, "punpcklbw") EACH(0x66, 0x61, "punpcklwd") EACH(0x66, 0x62, "punpckldq") EACH(0x66, 0x63, "packsswb") \
	EACH(0x66, 0x64, "pcmpgtb") EACH(0x66, 0x65, "pcmpgtw") EACH(0x66, 0x66, "pcmpgtd") EACH(0x66, 0x67, "packuswb") \
	EACH(0x66, 0x68, "punpckhbw") EACH(0x66, 0x69, "punpckhwd") EACH(0x66, 0x6a, "punpckhdq") EACH(0x66, 0x6b, "packssdw") \
	EACH(0x66, 0x6c, "punpcklqdq") EACH(0x66, 0x6d, "punpckhqdq") EACH(0x66, 0x74, "pcmpeqb") EACH(0x66, 0x75, "pcmpeqw") \
	EACH(0x66, 0x76, "pcmpeqd") EACH(0x66, 0xd1, "psrlw") EACH(0x66, 0xd2, "psrld") EACH(0x66, 0xd3, "psrlq") EACH(0x66, 0xd4, "paddq") \
	EACH(0x66, 0xd5, "pmullw") EACH(0x66, 0xd8, "psubusb") EACH(0x66, 0xd9, "psubusw") EACH(0x66, 0xda, "pminub") EACH(0x66, 0xdb, "pand") \
	EACH(0x66, 0xdc, "paddusb") EACH(0x66, 0xdd, "paddusw") EACH(0x66, 0xde, "pmaxub") EACH(0x66, 0xdf, "pandn") EACH(0x66, 0xe0, "pavgb") \
	EACH(0x66, 0xe1, "psraw") EACH(0x66, 0xe2, "psrad") EACH(0x66, 0xe3, "pavgw") EACH(0x66, 0xe4, "pmulhuw") EACH(0x66, 0xe5, "pmulhw") \
	EACH(0x66, 0xe8, "psubsb") EACH(0x66, 0xe9, "psubsw") EACH(0x66, 0xea, "pminsw") EACH(0x66, 0xeb, "por") EACH(0x66, 0xec, "paddsb") \
	EACH(0x66, 0xed, "paddsw") EACH(0x66, 0xee, "pmaxsw") EACH(0x66, 0xef, "pxor") EACH(0x66, 0xf1, "psllw") EACH(0x66, 0xf2, "pslld") \
	EACH(0x66, 0xf3, "psllq") EACH(0x66, 0xf4, "pmuludq") EACH(0x66, 0xf5, "pmaddwd") EACH(0x66, 0xf6, "psadbw") EACH(0x66, 0xf8, "psubb") \
	EACH(0x66, 0xf9, "psubw") EACH(0x66, 0xfa, "psubd") EACH(0x66, 0xfb, "psubq") EACH(0x66, 0xfc, "paddb") EACH(0x66, 0xfd, "paddw") \
	EACH(0x66, 0xfe, "paddd")

/* the ones with a byte behind the operand: which compare, which parts */
#define PORT_SSE_NUMBERED(EACH) \
	EACH(0, 0xc2, "cmpps") EACH(0x66, 0xc2, "cmppd") EACH(0, 0xc6, "shufps") EACH(0x66, 0xc6, "shufpd") \
	EACH(0x66, 0x70, "pshufd") EACH(0xf3, 0x70, "pshufhw") EACH(0xf2, 0x70, "pshuflw")

/* the packed instruction's name, or NULL for any other */
static const char *port_sse_packed_name(unsigned int key)
{
	switch (key)
	{
#define PORT_SSE_NAME(prefix, code, name) case PORT_SSE_KEY(prefix, code): return name;
	PORT_SSE_PACKED(PORT_SSE_NAME)
	PORT_SSE_NUMBERED(PORT_SSE_NAME)
	default:
		return NULL;
	}
}

/* two registers' bytes through an instruction written in the text: TO op= FROM */
#define PORT_SSE_RUN(text, to, from) \
	__asm__ __volatile__("movups (%0), %%xmm0\n\tmovups (%1), %%xmm1\n\t" text " %%xmm1, %%xmm0\n\tmovups %%xmm0, (%0)" \
		: : "r"(to), "r"(from) : "xmm0", "xmm1", "memory")

/* Run the packed instruction and store the result in the thread's saved
   register TO. FROM holds the 16 bytes read from memory. Use the thread's
   rounding mode in *MXCSR and add any new exception flags to those already
   set there. Restore the handler's own MXCSR before returning. */
static void port_sse_compute(unsigned int key, unsigned int number, unsigned char *to, const unsigned char *from, uint32_t *mxcsr)
{
	uint32_t own, word = (*mxcsr & ~0x3fu) | 0x1f80; /* no mark yet, and no stop at one */
	uint32_t a[4], b[4], r[4];
	unsigned int i;
	memcpy(a, to, 16);
	memcpy(b, from, 16);
	__asm__ __volatile__("stmxcsr %0" : "=m"(own));
	__asm__ __volatile__("ldmxcsr %0" : : "m"(word));
	switch (key)
	{
#define PORT_SSE_CASE(prefix, code, name) case PORT_SSE_KEY(prefix, code): PORT_SSE_RUN(name, to, from); break;
	PORT_SSE_PACKED(PORT_SSE_CASE)
	case PORT_SSE_KEY(0, 0xc2):
	case PORT_SSE_KEY(0x66, 0xc2):
		switch (key >> 8 << 3 | (number & 7))
		{
#define PORT_SSE_COMPARE(n) \
		case n: PORT_SSE_RUN("cmpps $" #n ",", to, from); break; \
		case 0x66 << 3 | n: PORT_SSE_RUN("cmppd $" #n ",", to, from); break;
		PORT_SSE_COMPARE(0) PORT_SSE_COMPARE(1) PORT_SSE_COMPARE(2) PORT_SSE_COMPARE(3)
		PORT_SSE_COMPARE(4) PORT_SSE_COMPARE(5) PORT_SSE_COMPARE(6) PORT_SSE_COMPARE(7)
		}
		break;
	case PORT_SSE_KEY(0, 0xc6): /* two parts of the register, two of the operand */
		for (i = 0; i < 4; i++)
			r[i] = (i < 2 ? a : b)[number >> (2 * i) & 3];
		memcpy(to, r, 16);
		break;
	case PORT_SSE_KEY(0x66, 0xc6):
		for (i = 0; i < 4; i++)
			r[i] = (i < 2 ? a : b)[(number >> (i / 2) & 1) * 2 + i % 2];
		memcpy(to, r, 16);
		break;
	case PORT_SSE_KEY(0x66, 0x70):
		for (i = 0; i < 4; i++)
			r[i] = b[number >> (2 * i) & 3];
		memcpy(to, r, 16);
		break;
	case PORT_SSE_KEY(0xf3, 0x70): /* the operand, four of its 16-bit parts in another order */
	case PORT_SSE_KEY(0xf2, 0x70):
	{
		memcpy(to, from, 16);
		const unsigned int offset = (key >> 8) == 0xf3 ? 8 : 0;
		for (i = 0; i < 4; i++)
			memcpy(to + offset + 2 * i, from + offset + 2 * (number >> (2 * i) & 3), 2);
		break;
	}
	}
	__asm__ __volatile__("stmxcsr %0" : "=m"(word));
	__asm__ __volatile__("ldmxcsr %0" : : "m"(own));
	*mxcsr |= word & 0x3f;
}

static uint32_t port_sse_word(const unsigned char *bytes)
{
	return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

/* the moves, by their second byte: they have no form with another prefix than
   66. A name without 66 that is NULL is an MMX move of 8 bytes, which needs no
   alignment */
static const struct
{
	unsigned char second, store;
	const char *name, *name_66;
} port_sse_moves[] = {
	{0x28, 0, "movaps", "movapd"},
	{0x29, 1, "movaps", "movapd"},
	{0x2b, 1, "movntps", "movntpd"},
	{0x6f, 0, NULL, "movdqa"},
	{0x7f, 1, NULL, "movdqa"},
	{0xe7, 1, NULL, "movntdq"},
};

/* what the instruction with this prefix (0 for none) and second byte does; 0
   when it is none of those above */
static int port_sse_kind(unsigned int prefix, unsigned int second, struct port_sse_move *move)
{
	size_t i;
	move->store = move->packed = 0;
	for (i = 0; (prefix == 0 || prefix == 0x66) && i < sizeof(port_sse_moves) / sizeof(port_sse_moves[0]); i++)
		if (port_sse_moves[i].second == second)
		{
			move->store = port_sse_moves[i].store;
			move->name = prefix ? port_sse_moves[i].name_66 : port_sse_moves[i].name;
			return move->name != NULL;
		}
	move->packed = PORT_SSE_KEY(prefix, second);
	move->name = port_sse_packed_name(move->packed);
	return move->name != NULL;
}

/* Return the memory operand's 32-bit address and advance *at past its
   encoding. The first byte (ModRM) selects the addressing mode and the
   base register or a second byte (SIB). That byte gives the scale, index
   and base. A displacement follows when the mode or base requires one. */
static uint32_t port_sse_operand(const unsigned char **at, const uint32_t registers[8])
{
	const unsigned char *next = *at;
	const unsigned int mod = *next >> 6, rm = *next & 7;
	uint32_t address = 0;
	int whole = mod == 2; /* a displacement of 4 bytes follows */
	next++;
	if (rm == 4)
	{
		const unsigned int scale = *next >> 6, index = (*next >> 3) & 7, base = *next & 7;
		next++;
		if (base == 5 && mod == 0)
			whole = 1;
		else
			address = registers[base];
		if (index != 4)
			address += registers[index] << scale;
	}
	else if (rm == 5 && mod == 0)
		whole = 1;
	else
		address = registers[rm];
	if (whole)
	{
		address += port_sse_word(next);
		next += 4;
	}
	else if (mod == 1)
		address += (uint32_t)(int32_t)(signed char)*next++;
	*at = next;
	return address;
}

/* The instruction at code, with the general registers in the order its
   encoding numbers them (eax, ecx, edx, ebx, esp, ebp, esi, edi): 1 when
   it is one of those above and its operand is not on a 16-byte boundary,
   with *move filled. Reads no byte past the end of such an instruction
   (the processor has just read them all), and stops at the first byte
   that is not one. */
static int port_sse_decode(const unsigned char *code, const uint32_t registers[8], struct port_sse_move *move)
{
	const unsigned char *at = code;
	const unsigned int prefix = *at == 0x66 || *at == 0xf3 || *at == 0xf2 ? *at : 0;
	unsigned int second;
	if (prefix)
		at++;
	if (*at++ != 0x0f)
		return 0;
	second = *at++;
	if (!port_sse_kind(prefix, second, move))
		return 0;
	move->xmm = (*at >> 3) & 7;
	if (*at >> 6 == 3)
		return 0; /* its operand is a register, which never faults so */
	move->address = port_sse_operand(&at, registers);
	/* (these three have a number behind the operand) */
	move->number = second == 0xc2 || second == 0xc6 || second == 0x70 ? *at++ : 0;
	move->length = (unsigned int)(at - code);
	return (move->address & 15) != 0;
}

/* ---- the host's checked memory ---- */

#ifdef _WIN32

#ifndef PORT_IMPORT
#define PORT_IMPORT __declspec(dllimport)
#endif

PORT_IMPORT void *__stdcall AddVectoredExceptionHandler(unsigned long first, long (__stdcall *handler)(void *pointers));
PORT_IMPORT unsigned long __stdcall RemoveVectoredExceptionHandler(void *handle);
PORT_IMPORT size_t __stdcall VirtualQuery(const void *address, void *information, size_t length);

/* VirtualQuery's answer (32-bit) */
struct port_sse_region
{
	uintptr_t base;
	uintptr_t allocation_start;
	unsigned long allocation_protection;
	size_t size;
	unsigned long state;
	unsigned long protection;
	unsigned long type;
};

#define PORT_SSE_COMMITTED 0x1000
#define PORT_SSE_GUARD 0x100
/* the page protections that let a program read, and write */
#define PORT_SSE_READABLE 0xee  /* READONLY, READWRITE, WRITECOPY, EXECUTE_READ, _READWRITE, _WRITECOPY */
#define PORT_SSE_WRITABLE 0xcc  /* READWRITE, WRITECOPY, EXECUTE_READWRITE, EXECUTE_WRITECOPY */

/* whether every page of the range is committed and allows the access */
static int port_sse_pages(uint32_t address, size_t length, int write)
{
	uintptr_t at = address, end = (uintptr_t)address + length;
	if (end < at)
		return 0;
	while (at < end)
	{
		struct port_sse_region region;
		uintptr_t next;
		if (VirtualQuery((const void *)at, &region, sizeof(region)) != sizeof(region) ||
				region.state != PORT_SSE_COMMITTED || (region.protection & PORT_SSE_GUARD) ||
				!(region.protection & (write ? PORT_SSE_WRITABLE : PORT_SSE_READABLE)))
			return 0;
		next = region.base + region.size;
		if (next <= at)
			return 0;
		at = next;
	}
	return 1;
}

static int port_sse_read(uint32_t address, void *bytes, size_t length)
{
	if (!port_sse_pages(address, length, 0))
		return 0;
	memcpy(bytes, (const void *)(uintptr_t)address, length);
	return 1;
}

static int port_sse_write(uint32_t address, const void *bytes, size_t length)
{
	if (!port_sse_pages(address, length, 1))
		return 0;
	memcpy((void *)(uintptr_t)address, bytes, length);
	return 1;
}

#else

/* Copy length bytes through a pipe. Return 1 only if
   both the write and the read transfer all the bytes. An invalid address
   makes the transfer fail without raising a fault in the handler.
   This works in a signal handler when the kernel lacks process_vm_readv
   or process_vm_writev or a sandbox refuses them. Firejail's usual rule
   names the read call. */
static int port_sse_through_pipe(void *to, const void *from, size_t length)
{
	int ends[2], good;
	if (pipe2(ends, O_CLOEXEC) != 0)
		return 0;
	good = write(ends[1], from, length) == (ssize_t)length && read(ends[0], to, length) == (ssize_t)length;
	close(ends[0]);
	close(ends[1]);
	return good;
}

static int port_sse_read(uint32_t address, void *bytes, size_t length)
{
	struct iovec local, remote;
	ssize_t got;
	local.iov_base = bytes;
	local.iov_len = length;
	remote.iov_base = (void *)(uintptr_t)address;
	remote.iov_len = length;
	got = process_vm_readv(getpid(), &local, 1, &remote, 1, 0);
	if (got < 0 && errno != EFAULT)
		return port_sse_through_pipe(bytes, (const void *)(uintptr_t)address, length);
	return got == (ssize_t)length;
}

static int port_sse_write(uint32_t address, const void *bytes, size_t length)
{
	unsigned char before[16];
	struct iovec local, remote;
	ssize_t written;
	if (length > sizeof(before) || !port_sse_read(address, before, length))
		return 0;
	local.iov_base = (void *)bytes;
	local.iov_len = length;
	remote.iov_base = (void *)(uintptr_t)address;
	remote.iov_len = length;
	written = process_vm_writev(getpid(), &local, 1, &remote, 1, 0);
	if (written == (ssize_t)length)
		return 1;
	if (written < 0 && errno != EFAULT)
	{
		/* a pipe's read does not say how much of it was written before the
		   page that refuses, so the last byte is tried first, with what is
		   there */
		void *last = (void *)(uintptr_t)(address + (uint32_t)length - 1);
		return port_sse_through_pipe(last, before + length - 1, 1) &&
			port_sse_through_pipe((void *)(uintptr_t)address, bytes, length);
	}
	if (written > 0)
	{
		/* Try to restore the bytes the host wrote before the store failed.
		   The repair can fail too. We do not check its result. */
		local.iov_base = before;
		local.iov_len = (size_t)written;
		remote.iov_len = (size_t)written;
		process_vm_writev(getpid(), &local, 1, &remote, 1, 0);
	}
	return 0;
}

#endif

/* Execute the instruction using the saved 16-byte XMM register and
   the saved rounding mode and exception flags in MXCSR. Return 1 if
   the thread can resume after the instruction. Return 0 if the memory
   access fails. */
static int port_sse_execute(const struct port_sse_move *move, unsigned char *xmm, void *mxcsr)
{
	unsigned char operand[16];
	uint32_t word;
	if (move->store)
		return port_sse_write(move->address, xmm, 16);
	if (!move->packed)
		return port_sse_read(move->address, xmm, 16);
	if (!port_sse_read(move->address, operand, 16))
		return 0;
	memcpy(&word, mxcsr, sizeof(word));
	port_sse_compute(move->packed, move->number, xmm, operand, &word);
	memcpy(mxcsr, &word, sizeof(word));
	return 1;
}

/* ---- the count and the reports ---- */

static unsigned long port_sse_moves_made;
static unsigned long port_sse_places_kept;
static uint32_t port_sse_place[PORT_SSE_PLACES];

/* a line of the report, made without the C library's print */
struct port_sse_line
{
	char text[512];
	unsigned int length;
};

static void port_sse_put(struct port_sse_line *line, const char *text)
{
	while (*text && line->length < sizeof(line->text) - 1)
		line->text[line->length++] = *text++;
}

static void port_sse_put_hex(struct port_sse_line *line, uint32_t value)
{
	static const char digits[] = "0123456789abcdef";
	char text[11];
	int i;
	text[0] = '0';
	text[1] = 'x';
	for (i = 0; i < 8; i++)
		text[2 + i] = digits[(value >> (28 - 4 * i)) & 15];
	text[10] = 0;
	port_sse_put(line, text);
}

static void port_sse_put_number(struct port_sse_line *line, unsigned long value)
{
	char text[12];
	int at = sizeof(text) - 1;
	text[at] = 0;
	do
	{
		text[--at] = (char)('0' + value % 10);
		value /= 10;
	} while (value && at > 0);
	port_sse_put(line, text + at);
}

static void port_sse_say(struct port_sse_line *line)
{
	const char *text = line->text;
	unsigned int left;
	line->text[line->length++] = '\n';
	left = line->length;
	while (left > 0)
	{
		long written = (long)write(2, text, left);
		if (written <= 0)
			break;
		text += written;
		left -= (unsigned int)written;
	}
}

/* 1 when the place is new (kept now); 0 when it was seen before or the
   list is full. Two threads at two new places at once each take a slot of
   their own. */
static int port_sse_new_place(uint32_t at)
{
	int i;
	for (i = 0; i < PORT_SSE_PLACES; i++)
	{
		uint32_t seen = __atomic_load_n(&port_sse_place[i], __ATOMIC_RELAXED);
		if (seen == 0)
			seen = __sync_val_compare_and_swap(&port_sse_place[i], 0, at);
		if (seen == 0)
		{
			__sync_fetch_and_add(&port_sse_places_kept, 1);
			return 1;
		}
		if (seen == at)
			return 0;
	}
	return 0;
}

/* The program's own code, for the callers: on Linux from the start of the
   executable to the end of its text, which the linker defines when asked;
   on Windows the whole image (its base and the size its header gives).
   Its end stays 0 when it is not known. */
#ifdef _WIN32
#define PORT_PE_HEADER_OFFSET 0x3c     /* e_lfanew in the DOS header */
#define PORT_PE_IMAGE_SIZE_OFFSET 0x50 /* SizeOfImage relative to the PE signature */

extern char __ImageBase[] __attribute__((weak));

static struct port_program_code port_sse_program(void)
{
	struct port_program_code program = {0, 0, port_sse_read};
	const unsigned char *base = (const unsigned char *)__ImageBase;
	uint32_t header;
	if (!base || base[0] != 'M' || base[1] != 'Z')
		return program;
	header = port_sse_word(base + PORT_PE_HEADER_OFFSET);
	if (base[header] != 'P' || base[header + 1] != 'E')
		return program;
	program.start = (uint32_t)(uintptr_t)base;
	program.end = program.start + port_sse_word(base + header + PORT_PE_IMAGE_SIZE_OFFSET);
	return program;
}
#else
extern char __executable_start[] __attribute__((weak));
extern char etext[] __attribute__((weak));

static struct port_program_code port_sse_program(void)
{
	struct port_program_code program = {0, 0, port_sse_read};
	if (__executable_start && etext)
	{
		program.start = (uint32_t)(uintptr_t)__executable_start;
		program.end = (uint32_t)(uintptr_t)etext;
	}
	return program;
}
#endif

/* Append "; callers" and the return addresses found by crash_frames.h.
   Pass 0 for stack to follow only the frame pointer chain, as the SSE
   and stack overflow reports do. Otherwise the search can also look
   for frames on the stack. Every read goes through port_sse_read so
   the search can stop safely at missing memory. The stack overflow
   report can encounter a missing page at the end of the stack. */
static void port_sse_put_callers(struct port_sse_line *line, uint32_t stack, uint32_t frame)
{
	const struct port_program_code program = port_sse_program();
	uint32_t callers[PORT_SSE_CALLERS];
	const int found = port_crash_callers(&program, stack, frame, callers, PORT_SSE_CALLERS);
	int i;
	port_sse_put(line, "; callers");
	for (i = 0; i < found; i++)
	{
		port_sse_put(line, " ");
		port_sse_put_hex(line, callers[i]);
	}
	if (found == 0)
		port_sse_put(line, " (none found)");
}

/* Count a completed instruction. Report each new instruction address
   until the table fills. Use frame to find its callers. Report the
   total at 1,000 instructions and each power of ten after that. */
static void port_sse_made(uint32_t at, const struct port_sse_move *move, uint32_t frame)
{
	unsigned long total = __sync_add_and_fetch(&port_sse_moves_made, 1);
	struct port_sse_line line;
	if (port_sse_new_place(at))
	{
		line.length = 0;
		port_sse_put(&line, "port runtime: sse fix-up: ");
		port_sse_put_hex(&line, at);
		port_sse_put(&line, " ");
		port_sse_put(&line, move->name);
		port_sse_put(&line, move->store ? ", a store to " : ", a load from ");
		port_sse_put_hex(&line, move->address);
		port_sse_put(&line, " (xmm");
		port_sse_put_number(&line, move->xmm);
		port_sse_put(&line, "), made unaligned; move ");
		port_sse_put_number(&line, total);
		port_sse_put_callers(&line, 0, frame);
		port_sse_say(&line);
	}
	if (total >= 1000)
	{
		unsigned long power = 1000;
		while (power < total && power <= 0xffffffffUL / 10)
			power *= 10;
		if (power == total)
		{
			/* read once: another thread may add a place meanwhile */
			unsigned long places = __atomic_load_n(&port_sse_places_kept, __ATOMIC_RELAXED);
			line.length = 0;
			port_sse_put(&line, "port runtime: sse fix-up: ");
			port_sse_put_number(&line, total);
			port_sse_put(&line, " moves made unaligned so far, at ");
			port_sse_put_number(&line, places);
			port_sse_put(&line, places == PORT_SSE_PLACES ? " places or more" : places == 1 ? " place" : " places");
			port_sse_say(&line);
		}
	}
}

unsigned long PORT_HOST_CALL port_sse_fixup_count(unsigned long *places)
{
	if (places)
		*places = __atomic_load_n(&port_sse_places_kept, __ATOMIC_RELAXED);
	return __atomic_load_n(&port_sse_moves_made, __ATOMIC_RELAXED);
}

/* the switch: on unless HALO2_PORT_SSE_FIXUP is "0" */
static int port_sse_wanted(void)
{
	return !port_setting_off("HALO2_PORT_SSE_FIXUP");
}

/* ---- the handler ---- */

#ifdef _WIN32

/* what Windows gives a vectored handler: the exception's record and the
   thread's state (CONTEXT, 32-bit x86), as far as the fix-up reads them */
struct port_sse_record
{
	unsigned long code;
	unsigned long flags;
	void *record;
	void *address;
	unsigned long parameters;
	uintptr_t information[15];
};

struct port_sse_context
{
	unsigned long flags;
	unsigned long debug_registers[6];
	unsigned char float_save[112];
	unsigned long gs, fs, es, ds;
	unsigned long edi, esi, ebx, edx, ecx, eax;
	unsigned long ebp, eip, cs, eflags, esp, ss;
	unsigned char extended[512];   /* the FXSAVE image */
};

struct port_sse_pointers
{
	struct port_sse_record *record;
	struct port_sse_context *context;
};

/* the layout's two offsets the fix-up depends on */
typedef char port_sse_eip_check[offsetof(struct port_sse_context, eip) == 0xb8 ? 1 : -1];
typedef char port_sse_extended_check[offsetof(struct port_sse_context, extended) == 0xcc ? 1 : -1];

#define PORT_SSE_ACCESS_VIOLATION 0xc0000005UL      /* a general protection fault comes as this */
#define PORT_SSE_PRIVILEGED 0xc0000096UL            /* or, from some hosts, as this */
#define PORT_SSE_RUNNING 8                          /* an access violation's kind: the memory was run */
#define PORT_SSE_LONGEST 15                         /* the bytes an instruction has at most */
#define PORT_SSE_CONTEXT_EXTENDED 0x00010020UL      /* the state holds the FXSAVE image */
#define PORT_SSE_XMM 160                            /* XMM0 in the FXSAVE image */
#define PORT_SSE_MXCSR 24                           /* and the word of rounding and marks */
#define PORT_SSE_CONTINUE (-1L)                     /* go on at the state's address */
#define PORT_SSE_SEARCH 0L                          /* not this handler's: the next one */

static void *port_sse_handle;

/* whether the fault is the reading of the instruction itself: a call to
   address 0, or to any place that holds no code. The system calls that kind 8
   where memory has its no-run mark on; without it, the address tells. Nothing
   may be read there: this handler would fault in its turn, and the crash's
   report would name it and not the call */
static int port_sse_no_code(const struct port_sse_record *record, uint32_t at)
{
	return record->code == PORT_SSE_ACCESS_VIOLATION && record->parameters >= 2 &&
		(record->information[0] == PORT_SSE_RUNNING || record->information[1] - at < PORT_SSE_LONGEST);
}

static long __stdcall port_sse_vectored(void *pointers)
{
	struct port_sse_record *record = ((struct port_sse_pointers *)pointers)->record;
	struct port_sse_context *state = ((struct port_sse_pointers *)pointers)->context;
	struct port_sse_move move;
	uint32_t registers[8];
	if ((record->code != PORT_SSE_ACCESS_VIOLATION && record->code != PORT_SSE_PRIVILEGED) ||
			(state->flags & PORT_SSE_CONTEXT_EXTENDED) != PORT_SSE_CONTEXT_EXTENDED ||
			port_sse_no_code(record, state->eip))
		return PORT_SSE_SEARCH;
	registers[0] = state->eax;
	registers[1] = state->ecx;
	registers[2] = state->edx;
	registers[3] = state->ebx;
	registers[4] = state->esp;
	registers[5] = state->ebp;
	registers[6] = state->esi;
	registers[7] = state->edi;
	if (!port_sse_decode((const unsigned char *)(uintptr_t)state->eip, registers, &move) ||
			!port_sse_execute(&move, state->extended + PORT_SSE_XMM + move.xmm * 16, state->extended + PORT_SSE_MXCSR))
		return PORT_SSE_SEARCH;
	port_sse_made(state->eip, &move, state->ebp);
	state->eip += move.length;
	return PORT_SSE_CONTINUE;
}

int PORT_HOST_CALL port_sse_fixup_install(void)
{
	if (port_sse_handle)
	{
		RemoveVectoredExceptionHandler(port_sse_handle);
		port_sse_handle = NULL;
	}
	if (!port_sse_wanted())
		return 0;
	port_sse_handle = AddVectoredExceptionHandler(1, port_sse_vectored);
	return port_sse_handle != NULL;
}

/* host_windows_threads.c defines port_host_fault_stack beside the weak
   declaration of the startup stack reservation. Keep that declaration in
   one object to avoid a duplicate symbol at link time. */

#else

/* in the signal frame's floating-point state (the kernel's 32-bit layout,
   which ucontext's fpregs points to): the word that is 0 when the FXSAVE
   image follows, and in that image the word of rounding and marks, and XMM0 */
#define PORT_SSE_FPSTATE_MAGIC 110
#define PORT_SSE_FPSTATE_MXCSR 136
#define PORT_SSE_FPSTATE_XMM 272

/* the crash's signals the handler takes, with their words, and the action
   each had before: where what the fix-up does not make goes. The fix-up's
   own is the first */
static const struct { int number; const char *words; } port_fault_signals[] = {
	{SIGSEGV, "a bad address"},
	{SIGBUS, "a bus error"},
	{SIGILL, "an instruction the processor does not have"},
	{SIGFPE, "an arithmetic fault"},
	{SIGABRT, "it stopped itself"},
};
#define PORT_FAULT_SIGNALS ((int)(sizeof(port_fault_signals) / sizeof(port_fault_signals[0])))
static struct sigaction port_sse_next[PORT_FAULT_SIGNALS];

static int port_sse_fix(ucontext_t *state)
{
	greg_t *r = state->uc_mcontext.gregs;
	unsigned char *fp = (unsigned char *)state->uc_mcontext.fpregs;
	struct port_sse_move move;
	uint32_t registers[8];
	if (!fp || *(unsigned short *)(fp + PORT_SSE_FPSTATE_MAGIC) != 0)
		return 0;
	registers[0] = (uint32_t)r[REG_EAX];
	registers[1] = (uint32_t)r[REG_ECX];
	registers[2] = (uint32_t)r[REG_EDX];
	registers[3] = (uint32_t)r[REG_EBX];
	registers[4] = (uint32_t)r[REG_ESP];
	registers[5] = (uint32_t)r[REG_EBP];
	registers[6] = (uint32_t)r[REG_ESI];
	registers[7] = (uint32_t)r[REG_EDI];
	if (!port_sse_decode((const unsigned char *)(uintptr_t)(uint32_t)r[REG_EIP], registers, &move) ||
			!port_sse_execute(&move, fp + PORT_SSE_FPSTATE_XMM + move.xmm * 16, fp + PORT_SSE_FPSTATE_MXCSR))
		return 0;
	port_sse_made((uint32_t)r[REG_EIP], &move, (uint32_t)r[REG_EBP]);
	r[REG_EIP] = (greg_t)((uint32_t)r[REG_EIP] + move.length);
	return 1;
}

/* ---- each thread's alternate signal stack, and a stack overflow's
   report (Linux; see "A stack overflow on Linux" above) ---- */

#define PORT_FAULT_STACK_LEAST 0x10000u   /* an alternate stack's bytes, at least */
#define PORT_FAULT_THREADS 256            /* the threads whose stacks are kept in the table */
#define PORT_FAULT_REACH 0x10000u         /* how far beyond a stack's bottom (or a stack
                                             pointer) a fault is still its overflow */
#define PORT_FAULT_REPORTS 4              /* the overflow lines a process writes at most */
#define PORT_FAULT_KEPT ((void *)1)       /* the key's value for a thread whose alternate
                                             stack is not the runtime's */

/* a thread's stack, as the C library's thread attributes give it when the
   thread asks for its alternate stack: the thread (its kernel id; 0 for a
   free slot), its stack's lowest address and the address past its top (high 0 while the
   slot is being written: such a slot is read as holding nothing) */
struct port_fault_thread
{
	volatile int thread;
	volatile uint32_t low;
	volatile uint32_t high;
};

static struct port_fault_thread port_fault_threads[PORT_FAULT_THREADS];
static pthread_key_t port_fault_key;
static pthread_once_t port_fault_once = PTHREAD_ONCE_INIT;
static int port_fault_keyed;
static __thread int port_fault_forking;
static volatile unsigned long port_fault_reports;

static int port_fault_thread_id(void)
{
	return (int)syscall(SYS_gettid);
}

static unsigned long port_fault_page(void)
{
	long page = sysconf(_SC_PAGESIZE);
	return page > 0 ? (unsigned long)page : 0x1000u;
}

/* an alternate stack's bytes: PORT_FAULT_STACK_LEAST, or four times the
   least the kernel asks of one (AT_MINSIGSTKSZ: a signal's frame with the
   processor's whole register state; 3,632 bytes on a processor with
   AVX-512) when that is more, in whole pages */
static unsigned long port_fault_stack_bytes(void)
{
	unsigned long bytes = 4 * getauxval(AT_MINSIGSTKSZ), page = port_fault_page();
	if (bytes < PORT_FAULT_STACK_LEAST)
		bytes = PORT_FAULT_STACK_LEAST;
	return (bytes + page - 1) / page * page;
}

static struct port_fault_thread *port_fault_find(int thread)
{
	int i;
	for (i = 0; i < PORT_FAULT_THREADS; i++)
		if (__atomic_load_n(&port_fault_threads[i].thread, __ATOMIC_ACQUIRE) == thread)
			return &port_fault_threads[i];
	return NULL;
}

static void port_fault_forget(struct port_fault_thread *slot)
{
	slot->high = 0;
	__atomic_store_n(&slot->thread, 0, __ATOMIC_RELEASE);
}

/* the calling thread's stack put in the table (a slot taken first, then
   its ends written); no new slot when the table is full */
static void port_fault_record(int thread)
{
	pthread_attr_t attributes;
	void *bottom;
	size_t size;
	struct port_fault_thread *slot = port_fault_find(thread);
	int i;
	if (pthread_getattr_np(pthread_self(), &attributes) != 0)
		return;
	if (pthread_attr_getstack(&attributes, &bottom, &size) == 0 && size > 0)
	{
		for (i = 0; !slot && i < PORT_FAULT_THREADS; i++)
			if (__sync_bool_compare_and_swap(&port_fault_threads[i].thread, 0, thread))
				slot = &port_fault_threads[i];
		if (slot)
		{
			slot->high = 0;
			slot->low = (uint32_t)(uintptr_t)bottom;
			__sync_synchronize();
			slot->high = (uint32_t)((uintptr_t)bottom + size);
		}
	}
	pthread_attr_destroy(&attributes);
}

/* the key's destructor, when a thread that asked for an alternate stack
   ends: its slot freed, and the runtime's stack taken off if still in
   use, and unmapped in either case */
static void port_fault_thread_end(void *mapping)
{
	struct port_fault_thread *slot = port_fault_find(port_fault_thread_id());
	if (slot)
		port_fault_forget(slot);
	if (mapping != PORT_FAULT_KEPT)
	{
		unsigned long page = port_fault_page();
		stack_t now, off;
		if (sigaltstack(NULL, &now) == 0 && !(now.ss_flags & SS_DISABLE) &&
				now.ss_sp == (char *)mapping + page)
		{
			memset(&off, 0, sizeof(off));
			off.ss_flags = SS_DISABLE;
			sigaltstack(&off, NULL);
		}
		munmap(mapping, page + port_fault_stack_bytes());
	}
}

/* a child process has only the thread that forked: its slot is the
   child's main thread's now, and every other slot is freed */
static void port_fault_before_fork(void)
{
	port_fault_forking = port_fault_thread_id();
}

static void port_fault_child(void)
{
	int me = port_fault_thread_id(), i;
	for (i = 0; i < PORT_FAULT_THREADS; i++)
	{
		int thread = __atomic_load_n(&port_fault_threads[i].thread, __ATOMIC_ACQUIRE);
		if (thread == port_fault_forking && thread != 0)
			__atomic_store_n(&port_fault_threads[i].thread, me, __ATOMIC_RELEASE);
		else if (thread != 0)
			port_fault_forget(&port_fault_threads[i]);
	}
}

static void port_fault_start(void)
{
	port_fault_keyed = pthread_key_create(&port_fault_key, port_fault_thread_end) == 0;
	pthread_atfork(port_fault_before_fork, NULL, port_fault_child);
}

int PORT_HOST_CALL port_host_fault_stack(void)
{
	unsigned long page = port_fault_page(), bytes = port_fault_stack_bytes();
	int thread = port_fault_thread_id();
	stack_t now, ours;
	void *mapping;
	if (port_setting_off("HALO2_PORT_FAULT_STACK"))
		return 0;
	pthread_once(&port_fault_once, port_fault_start);
	if (sigaltstack(NULL, &now) != 0)
		return 0;
	if (!(now.ss_flags & SS_DISABLE))
	{
		/* one of its own (or the runtime's, from an earlier call): kept */
		if (port_fault_keyed && (pthread_getspecific(port_fault_key) ||
			pthread_setspecific(port_fault_key, PORT_FAULT_KEPT) == 0))
			port_fault_record(thread);
		return 1;
	}
	/* A stack we allocate needs its thread's destructor to return it. */
	if (!port_fault_keyed)
		return 0;
	mapping = mmap(NULL, page + bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
	if (mapping == MAP_FAILED)
		return 0;
	/* the page below the stack faults, so a handler that runs out of it
	   ends there and writes nothing over other memory */
	if (mprotect(mapping, page, PROT_NONE) != 0 || pthread_setspecific(port_fault_key, mapping) != 0)
	{
		munmap(mapping, page + bytes);
		return 0;
	}
	memset(&ours, 0, sizeof(ours));
	ours.ss_sp = (char *)mapping + page;
	ours.ss_size = bytes;
	if (sigaltstack(&ours, NULL) != 0)
	{
		if (pthread_setspecific(port_fault_key, NULL) == 0)
			munmap(mapping, page + bytes);
		return 0;
	}
	port_fault_record(thread);
	return 1;
}

/* player.c's: whether what makes the file to send is beside the program */
int port_player_has_report(void) __attribute__((weak));
static void port_fault_put_help(struct port_sse_line *line)
{
	if (port_player_has_report && port_player_has_report())
		port_sse_put(line, ". For help send report.txt, which make-report.sh beside the program makes");
}

/* How the line in words of this run's crash begins, after "port runtime: ". NULL if there is none. */
static const char *port_fault_said;

/* Return 1 if the fault looks like a stack overflow, even when the
   process has reached its limit of PORT_FAULT_REPORTS reports.
   Return 0 otherwise.

   The caller supplies a SIGSEGV for an unmapped page or a forbidden
   access. If we know the thread's stack bounds, the address must lie
   below the top and at most PORT_FAULT_REACH below the bottom.
   Otherwise it must lie within PORT_FAULT_REACH of the interrupted
   stack pointer.

   Each report gives the thread, instruction, fault address, stack
   pointer and callers from the frame pointer chain. When the stack
   bounds are known, it also gives them and the distance from the
   bottom. Read memory through port_sse_read and avoid the C library's
   print functions, as in the fix-up report. */
static int port_fault_overflow(siginfo_t *information, ucontext_t *state)
{
	greg_t *r = state->uc_mcontext.gregs;
	uint32_t address = (uint32_t)(uintptr_t)information->si_addr, pointer = (uint32_t)r[REG_ESP];
	uint32_t low = 0, high = 0;
	int thread = port_fault_thread_id(), recorded = 0, overflow;
	struct port_fault_thread *slot = port_fault_find(thread);
	struct port_sse_line line;
	if (slot && __atomic_load_n(&slot->thread, __ATOMIC_ACQUIRE) == thread)
	{
		high = slot->high;
		low = slot->low;
		recorded = high != 0 && low < high;
	}
	/* a kept stack: below its top and not too far below its bottom (a
	   frame over a page is probed a page at a time from the stack pointer
	   down, so its fault can lie far below the stack pointer); else near
	   the stack pointer */
	if (recorded)
		overflow = address >= low - PORT_FAULT_REACH && address < high;
	else
		overflow = address >= pointer - PORT_FAULT_REACH && address < pointer + PORT_FAULT_REACH;
	if (!overflow || __sync_add_and_fetch(&port_fault_reports, 1) > PORT_FAULT_REPORTS)
		return overflow;
	line.length = 0;
	port_fault_said = "stack overflow";
	port_sse_put(&line, "port runtime: stack overflow on thread ");
	port_sse_put_number(&line, (unsigned long)thread);
	port_sse_put(&line, thread == (int)getpid() ? " (the main thread): at " : " (not the main thread): at ");
	port_sse_put_hex(&line, (uint32_t)r[REG_EIP]);
	port_sse_put(&line, ", address ");
	port_sse_put_hex(&line, address);
	port_sse_put(&line, ", stack pointer ");
	port_sse_put_hex(&line, pointer);
	if (recorded)
	{
		port_sse_put(&line, "; the thread's stack ");
		port_sse_put_hex(&line, low);
		port_sse_put(&line, " to ");
		port_sse_put_hex(&line, high);
		port_sse_put(&line, " (");
		port_sse_put_number(&line, (unsigned long)((high - low) / 1024));
		port_sse_put(&line, " KB), the address ");
		port_sse_put_number(&line, (unsigned long)(address < low ? low - address : address - low));
		port_sse_put(&line, address < low ? " bytes below its bottom" : " bytes above its bottom");
	}
	else
		port_sse_put(&line, "; the thread's stack not kept (no port_host_fault_stack on it)");
	port_sse_put_callers(&line, 0, (uint32_t)r[REG_EBP]);
	port_fault_put_help(&line);
	port_sse_say(&line);
	return 1;
}

/* a hexadecimal number at *at, which is moved past it */
static uint32_t port_fault_hex(const char **at)
{
	uint32_t value = 0;
	for (;; (*at)++)
	{
		const char c = **at;
		if (c >= '0' && c <= '9')
			value = value << 4 | (uint32_t)(c - '0');
		else if (c >= 'a' && c <= 'f')
			value = value << 4 | (uint32_t)(c - 'a' + 10);
		else
			return value;
	}
}

/* the file mapped at the address at, from the kernel's list of the
   process's mappings: its name without its folder, and in *start where
   the run of file mappings with that name begins. 0
   when no file does. Read a piece at a time, with nothing of the C
   library's that could wait for a lock the crashed thread holds */
static int port_fault_file(uint32_t at, char *name, size_t size, uint32_t *start)
{
	char line[256], piece[512];
	unsigned int length = 0, slash = 0;
	int found = 0, maps = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
	ssize_t n, i;
	name[0] = 0;
	*start = 0;
	while (!found && maps >= 0 && (n = read(maps, piece, sizeof(piece))) > 0)
		for (i = 0; i < n && !found; i++)
		{
			const char c = piece[i];
			if (c == '/')
			{
				/* the name begins anew at each folder's end */
				if (!slash)
					slash = length + 1;
				length = slash;
				continue;
			}
			if (c != '\n')
			{
				if (length < sizeof(line) - 1)
					line[length++] = c;
				continue;
			}
			line[length] = 0;
			if (slash)
			{
				const char *word = line, *file = line + slash;
				const uint32_t from = port_fault_hex(&word);
				uint32_t to;
				unsigned int k = 0;
				word++;
				to = port_fault_hex(&word);
				while (k < size - 1 && file[k] && file[k] == name[k])
					k++;
				if (name[k] || (k < size - 1 && file[k]))
				{
					/* a different name from the last file mapping's */
					for (k = 0; k < size - 1 && file[k]; k++)
						name[k] = file[k];
					name[k] = 0;
					*start = from;
				}
				found = at >= from && at < to;
			}
			length = slash = 0;
		}
	if (maps >= 0)
		close(maps);
	return found;
}

/* whether an address is in the program's own code */
static int port_fault_own(uint32_t at)
{
	const struct port_program_code program = port_sse_program();
	return at >= program.start && at < program.end;
}

/* code_memory.c's (host_memory.h); a weak name, null in a program without it */
const char *PORT_HOST_CALL port_host_code_memory_name(const void *address, size_t *offset) __attribute__((weak));

/* an address in code: outside the program's own with the name of its
   library, or of the block that the port wrote it into, and the distance
   from that one's start */
static void port_fault_put_place(struct port_sse_line *line, uint32_t at)
{
	char name[64];
	const char *block;
	uint32_t start;
	size_t offset = 0;
	port_sse_put_hex(line, at);
	if (port_fault_own(at))
		return;
	block = port_host_code_memory_name ? port_host_code_memory_name((const void *)at, &offset) : NULL;
	if (block)
	{
		port_sse_put(line, " in the written code \"");
		port_sse_put(line, block);
		port_sse_put(line, "\" + ");
		port_sse_put_hex(line, (uint32_t)offset);
		return;
	}
	if (!port_fault_file(at, name, sizeof(name), &start))
	{
		port_sse_put(line, " in no file");
		return;
	}
	port_sse_put(line, " in ");
	port_sse_put(line, name);
	port_sse_put(line, " + ");
	port_sse_put_hex(line, at - start);
}

/* Write what follows a thread's place, AT: where that is in a library, the function of the program that called it, if
   the stack shows it, and then the callers. */
static void port_fault_put_called_from(struct port_sse_line *line, uint32_t at, uint32_t stack, uint32_t frame)
{
	const struct port_program_code program = port_sse_program();
	const uint32_t caller = port_fault_own(at) ? 0 : port_library_caller(&program, stack, frame);
	if (caller)
	{
		port_sse_put(line, ", called from ");
		port_sse_put_hex(line, caller);
	}
	port_sse_put_callers(line, stack, frame);
}

/* Write where the calling thread was when a signal interrupted it, for a game that shows no new picture. */
void PORT_HOST_CALL port_fault_thread_place(const void *context)
{
	const greg_t *r = ((const ucontext_t *)context)->uc_mcontext.gregs;
	const int thread = port_fault_thread_id(), error = errno;
	struct port_sse_line line;
	line.length = 0;
	port_sse_put(&line, "port runtime: at the standstill thread ");
	port_sse_put_number(&line, (unsigned long)thread);
	port_sse_put(&line, thread == (int)getpid() ? " (the main thread) was at " : " was at ");
	port_fault_put_place(&line, (uint32_t)r[REG_EIP]);
	port_fault_put_called_from(&line, (uint32_t)r[REG_EIP], (uint32_t)r[REG_ESP], (uint32_t)r[REG_EBP]);
	port_sse_say(&line);
	errno = error;
}

/* log_limit.c's: the log left alone, and player.c's: the message window;
   weak names, null in a program without them */
void port_log_settle(void) __attribute__((weak));
void port_player_crashed(void) __attribute__((weak));

/* a crash, in words (see "A crash on Linux") */
static void port_fault_crash(int which, siginfo_t *information, ucontext_t *state)
{
	greg_t *r = state->uc_mcontext.gregs;
	const uint32_t at = (uint32_t)r[REG_EIP], address = (uint32_t)(uintptr_t)information->si_addr;
	const int itself = port_fault_signals[which].number == SIGABRT;
	/* a page fault's access, from the processor's error code */
	const int page_fault = r[REG_TRAPNO] == 14 && information->si_code > 0;
	const int ran = page_fault && (r[REG_ERR] & 16 || address == at);
	const uint32_t stack = (uint32_t)r[REG_ESP], frame = (uint32_t)r[REG_EBP];
	/* a call to a place that holds no code: what called it is on top of the
	   stack, and in no frame yet */
	uint32_t caller = 0;
	const int called = ran && port_sse_read(stack, &caller, sizeof(caller));
	struct port_sse_line line;
	line.length = 0;
	port_fault_said = "the game crashed";
	port_sse_put(&line, "port runtime: the game crashed: ");
	port_sse_put(&line, port_fault_signals[which].words);
	port_sse_put(&line, " (signal ");
	port_sse_put_number(&line, (unsigned long)port_fault_signals[which].number);
	port_sse_put(&line, ")");
	if (page_fault)
	{
		port_sse_put(&line, ran ? ", a call to " : r[REG_ERR] & 2 ? ", a write to " : ", a read of ");
		port_sse_put_hex(&line, address);
	}
	/* (a program that stops itself does so in the kernel's own page, which
	   says nothing) */
	if (!itself)
	{
		port_sse_put(&line, called ? ", where there is no code, called from " : ", at ");
		port_fault_put_place(&line, called ? caller : at);
	}
	if (called)
		port_sse_put_callers(&line, stack, frame);
	else
		port_fault_put_called_from(&line, at, stack, frame);
	port_fault_put_help(&line);
	port_sse_say(&line);
}

/* Write a crash's last line, which says in words where the report of it stands and which file to send. */
void PORT_HOST_CALL port_fault_last_words(void)
{
	struct port_sse_line line;
	if (!port_fault_said)
		return;
	line.length = 0;
	port_sse_put(&line, "port runtime: the game has ended at a fault. The line further up that begins \"port runtime: ");
	port_sse_put(&line, port_fault_said);
	port_sse_put(&line, "\" says at which");
	port_fault_put_help(&line);
	port_sse_say(&line);
}

static void port_sse_handler(int signal_number, siginfo_t *information, void *context)
{
	struct sigaction next;
	int which = 0, handled, sent, error = errno;
	/* a general protection fault comes with SI_KERNEL and no address */
	if (signal_number == SIGSEGV && information && information->si_code == SI_KERNEL && port_sse_fix((ucontext_t *)context))
	{
		errno = error; /* the interrupted code's */
		return;
	}
	while (which < PORT_FAULT_SIGNALS - 1 && port_fault_signals[which].number != signal_number)
		which++;
	next = port_sse_next[which];
	handled = (next.sa_flags & SA_SIGINFO) ? next.sa_sigaction != NULL : next.sa_handler != SIG_DFL && next.sa_handler != SIG_IGN;
	sent = information && information->si_code <= 0; /* by a program, this one or another, and by no fault */
	if (information && context && (!sent || information->si_pid == getpid()))
	{
		if (port_log_settle)
			port_log_settle();
		/* a stack overflow is reported before it goes on */
		if (!(signal_number == SIGSEGV && (information->si_code == SEGV_MAPERR || information->si_code == SEGV_ACCERR) &&
				port_fault_overflow(information, (ucontext_t *)context)))
			port_fault_crash(which, information, (ucontext_t *)context);
		if (port_player_crashed)
			port_player_crashed();
	}
	if (handled)
	{
		if (next.sa_flags & SA_SIGINFO)
			next.sa_sigaction(signal_number, information, context);
		else
			next.sa_handler(signal_number);
		return;
	}
	/* the default: put back, so the instruction faults again and the
	   process ends as it would have without the handler. A signal that was
	   sent does not come again by itself: it is sent once more, and held
	   until the handler returns */
	next.sa_flags &= ~SA_SIGINFO;
	next.sa_handler = SIG_DFL;
	sigaction(signal_number, &next, NULL);
	if (sent)
		raise(signal_number);
}

static int port_sse_in_front(const struct sigaction *action)
{
	return (action->sa_flags & SA_SIGINFO) && action->sa_sigaction == port_sse_handler;
}

int PORT_HOST_CALL port_sse_fixup_install(void)
{
	struct sigaction now, ours;
	int i, installed = 0;
	const int wanted = port_sse_wanted();
	memset(&ours, 0, sizeof(ours));
	ours.sa_sigaction = port_sse_handler;
	ours.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigemptyset(&ours.sa_mask);
	/* the fix-up's own signal last: the answer is about that one */
	for (i = PORT_FAULT_SIGNALS - 1; i >= 0; i--)
	{
		installed = 0;
		if (sigaction(port_fault_signals[i].number, NULL, &now) != 0)
			continue;
		if (!wanted)
		{
			if (port_sse_in_front(&now))
				sigaction(port_fault_signals[i].number, &port_sse_next[i], NULL);
			continue;
		}
		if (!port_sse_in_front(&now))
		{
			port_sse_next[i] = now;
			if (sigaction(port_fault_signals[i].number, &ours, NULL) != 0)
				continue;
		}
		installed = 1;
	}
	return installed;
}

/* ---- the program's own interrupt (host_faults.h), Linux's half; the
   Windows one is the start-up's (windows/start.c) ---- */


/* files.c's; a weak name, null in a program without it */
void port_files_finish(void) __attribute__((weak));

/* The seconds an end that runs the exit-time functions may take, as in the
   Windows start-up (PORT_EXIT_SECONDS there). It lets the sound, the
   graphics card's driver and the threads that serve them go, and any of
   those may wait for ever. The player closed the window, or chose an entry
   that ends the game, and sees nothing of the program any more, but left
   running it keeps its folders: the next start would say that another copy
   of the game runs. A saved game being written has long been waited for by
   then (files.c) */
#define PORT_END_SECONDS 15

/* the status the end was to have; PORT_END_BY_INTERRUPT: none, the
   interrupt signal ends the process, so whoever started the program sees
   the end it asked for */
#define PORT_END_BY_INTERRUPT (-1)
static int port_end_status = PORT_END_BY_INTERRUPT;

static void *port_end_limit(void *unused)
{
	static const char line[] = "port runtime: the program's end did not finish in 15 s; the process ends at once\n";
	struct timespec rest = {PORT_END_SECONDS, 0};
	struct sigaction plain;
	sigset_t interrupt;
	(void)unused;
	port_host_fault_stack();
	while (nanosleep(&rest, &rest) != 0 && errno == EINTR)
		;
	if (write(2, line, sizeof(line) - 1) < 0)
		;
	if (port_end_status != PORT_END_BY_INTERRUPT)
		_exit(port_end_status);
	memset(&plain, 0, sizeof(plain));
	plain.sa_handler = SIG_DFL;
	sigemptyset(&plain.sa_mask);
	sigaction(SIGINT, &plain, NULL);
	sigemptyset(&interrupt);
	sigaddset(&interrupt, SIGINT);
	pthread_sigmask(SIG_UNBLOCK, &interrupt, NULL);
	raise(SIGINT);
	_exit(128 + SIGINT);
}

/* Start a thread that limits shutdown to PORT_END_SECONDS. Only the
   first call sets the status and tries to start the thread. The thread
   blocks all signals except the fault signals so the program's other
   threads receive signals sent to the process. */
void PORT_HOST_CALL port_host_end_limit(int status)
{
	static int begun;
	pthread_t thread;
	pthread_attr_t attributes;
	sigset_t all, before;
	int i;
	if (__atomic_exchange_n(&begun, 1, __ATOMIC_ACQ_REL))
		return;
	port_end_status = status;
	sigfillset(&all);
	for (i = 0; i < PORT_FAULT_SIGNALS; i++)
		sigdelset(&all, port_fault_signals[i].number);
	pthread_sigmask(SIG_SETMASK, &all, &before);
	pthread_attr_init(&attributes);
	pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&attributes, 65536);
	pthread_create(&thread, &attributes, port_end_limit, NULL);
	pthread_attr_destroy(&attributes);
	pthread_sigmask(SIG_SETMASK, &before, NULL);
}

/* Send this process the same interrupt signal as Ctrl+C at a terminal.
   Never send it to the process group. Restore the default action first
   if the program ignores the signal. A shell without job control can
   start a background program that way. Unblock the signal in the
   calling thread so other threads cannot keep it from arriving.

   The default action ends the process without running exit functions.
   Wait for a save in progress before sending the signal. Normally the
   process ends before kill returns. If it still runs after two seconds,
   exit with 130, the shell's status for this signal.

   If the program has its own handler, as in port/link/time_limit.c,
   start the PORT_END_SECONDS limit before sending the signal.
   In that case this call can return. */
void PORT_HOST_CALL port_host_interrupt(void)
{
	static const char line[] = "port runtime: an interrupt from the program (port_host_interrupt); the program "
		"ends as at Ctrl+C (the interrupt signal)\n";
	struct sigaction now;
	sigset_t interrupt;
	int waited, handled = 0;
	if (sigaction(SIGINT, NULL, &now) == 0)
	{
		if (!(now.sa_flags & SA_SIGINFO) && now.sa_handler == SIG_IGN)
		{
			now.sa_handler = SIG_DFL;
			sigaction(SIGINT, &now, NULL);
		}
		handled = (now.sa_flags & SA_SIGINFO) ? now.sa_sigaction != NULL : now.sa_handler != SIG_DFL;
	}
	/* the line is a courtesy: a failed write changes nothing */
	if (write(2, line, sizeof(line) - 1) < 0)
		;
	/* the signal's default action runs no exit-time function, so a saved
	   file being written is waited for here (files.c) */
	if (!handled && port_files_finish)
		port_files_finish();
	if (handled)
		port_host_end_limit(PORT_END_BY_INTERRUPT);
	sigemptyset(&interrupt);
	sigaddset(&interrupt, SIGINT);
	pthread_sigmask(SIG_UNBLOCK, &interrupt, NULL);
	kill(getpid(), SIGINT);
	if (handled)
		return;
	for (waited = 0; waited < 200; waited++)
	{
		struct timespec step = {0, 10000000L};
		nanosleep(&step, NULL);
	}
	_exit(128 + SIGINT);
}

#endif

/* in place when the program starts (see "Where it is put in place"), with
   the main thread's alternate signal stack (Linux; see "A stack overflow
   on Linux") */
__attribute__((constructor)) static void port_sse_fixup_start(void)
{
	port_host_fault_stack();
	port_sse_fixup_install();
}

#else

/* an empty file is not valid C; the fix-up is for the 32-bit x86 hosts */
typedef int port_sse_fixup_not_x86;

#endif
