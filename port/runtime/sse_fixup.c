/* port/runtime/sse_fixup.c does SSE instructions for the game that fault because
   their memory operand is not on a 16-byte boundary, on 32-bit x86 Linux and
   Windows. On Linux its signal handler is also the one that reports a crash.

   Start at port_sse_vectored on Windows or port_sse_handler on Linux.

   Its parts, which no other file includes unless it says so:

   fault_line.h           a line of a report (arm_faults.c includes it too)
   sse_instructions.h     which instruction it is, and what it computes
   fault_stack_linux.h    a signal stack for each thread
   fault_report_linux.h   a crash and a stack overflow in words
   program_end_linux.h    the program's own interrupt, and a limit for its end (arm_faults.c includes it too)

   Why. The console's compiler happens to put some of the game's stack
   buffers on a 16-byte boundary, and the game's code then reads the
   objects it builds in them with SSE moves that need one (movaps and its
   kind). The port's compiler owes a char array no alignment (on the 32-bit
   x86 targets a local array of any size is aligned to 1; only the 64-bit
   targets' ABI gives a large one 16), so there such a move faults: a
   general protection fault, for which the processor gives no address.
   The game build gives the leaf's char buffer[0x100] in
   physlib_tree_walk_ray_cells a 16-byte boundary of its own. The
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
     memory (PORT_SSE_PACKED, and the shuffles and compares): sums,
     products, compares, the bits of floats, doubles and whole numbers.
     Unoptimized, the compiler reads memory into a register with a move
     before it computes. Optimized, as players have the game, it lets the
     packed instruction read the memory: 32 times through a pointer or an
     index, all but one of them in the physics.

   The handler accepts 32-bit addresses formed from any combination of
   a base, a scaled index and a displacement. It rejects segment overrides.
   Except for the shuffles, a packed instruction is done by the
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

   What happens to a fault the fix-up cannot handle. On Linux a crash is
   first reported in words (fault_report_linux.h). A signal another program
   sent is no crash and goes on without a word. Then the handler calls the
   previous one directly. This can be the crash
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
   kept (port_sse_fixup_count).

   The switch. HALO2_PORT_SSE_FIXUP=0 turns the fix-up off, and the moves
   fault. On Linux it also turns off the reports of crashes and stack
   overflows, which the same handler writes. Any other value, or none,
   leaves all of them on.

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
#include "fault_line.h"
#include "sse_instructions.h"

#define PORT_SSE_PLACES 64       /* the places kept and reported */
#define PORT_FAULT_CALLERS 8     /* callers a report names at most */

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
static int port_sse_execute(const struct port_sse_instruction *instruction, unsigned char *xmm, void *mxcsr)
{
	unsigned char operand[16];
	uint32_t word;
	if (instruction->store)
		return port_sse_write(instruction->address, xmm, 16);
	if (!instruction->packed)
		return port_sse_read(instruction->address, xmm, 16);
	if (!port_sse_read(instruction->address, operand, 16))
		return 0;
	memcpy(&word, mxcsr, sizeof(word));
	port_sse_compute(instruction->packed, instruction->number, xmm, operand, &word);
	memcpy(mxcsr, &word, sizeof(word));
	return 1;
}

/* ---- the count and the places' reports ---- */

static unsigned long port_sse_moves_made;
static unsigned long port_sse_places_kept;
static uint32_t port_sse_place[PORT_SSE_PLACES];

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

static struct port_program_code port_fault_program(void)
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

static struct port_program_code port_fault_program(void)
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
static void port_fault_put_callers(struct port_fault_line *line, uint32_t stack, uint32_t frame)
{
	const struct port_program_code program = port_fault_program();
	uint32_t callers[PORT_FAULT_CALLERS];
	const int found = port_crash_callers(&program, stack, frame, callers, PORT_FAULT_CALLERS);
	int i;
	port_fault_put(line, "; callers");
	for (i = 0; i < found; i++)
	{
		port_fault_put(line, " ");
		port_fault_put_hex(line, callers[i]);
	}
	if (found == 0)
		port_fault_put(line, " (none found)");
}

/* Write the line of a new place. total is the count with this instruction. */
static void port_sse_say_place(uint32_t at, const struct port_sse_instruction *instruction, uint32_t frame, unsigned long total)
{
	struct port_fault_line line = {{0}, 0};
	port_fault_put(&line, "port runtime: sse fix-up: ");
	port_fault_put_hex(&line, at);
	port_fault_put(&line, " ");
	port_fault_put(&line, instruction->name);
	port_fault_put(&line, instruction->store ? ", a store to " : ", a load from ");
	port_fault_put_hex(&line, instruction->address);
	port_fault_put(&line, " (xmm");
	port_fault_put_number(&line, instruction->xmm);
	port_fault_put(&line, "), made unaligned; move ");
	port_fault_put_number(&line, total);
	port_fault_put_callers(&line, 0, frame);
	port_fault_write(&line);
}

static void port_sse_say_count(unsigned long total)
{
	/* read once: another thread may add a place meanwhile */
	const unsigned long places = __atomic_load_n(&port_sse_places_kept, __ATOMIC_RELAXED);
	struct port_fault_line line = {{0}, 0};
	port_fault_put(&line, "port runtime: sse fix-up: ");
	port_fault_put_number(&line, total);
	port_fault_put(&line, " moves made unaligned so far, at ");
	port_fault_put_number(&line, places);
	port_fault_put(&line, places == PORT_SSE_PLACES ? " places or more" : places == 1 ? " place" : " places");
	port_fault_write(&line);
}

/* Count an instruction that was done. Report its place when it is new, with the
   callers from frame on, and the count at 1,000 and each power of ten after. */
static void port_sse_made(uint32_t at, const struct port_sse_instruction *instruction, uint32_t frame)
{
	const unsigned long total = __sync_add_and_fetch(&port_sse_moves_made, 1);
	unsigned long power = 1000;
	if (port_sse_new_place(at))
		port_sse_say_place(at, instruction, frame, total);
	while (power < total && power <= 0xffffffffUL / 10)
		power *= 10;
	if (power == total)
		port_sse_say_count(total);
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
	struct port_sse_instruction instruction;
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
	if (!port_sse_decode((const unsigned char *)(uintptr_t)state->eip, registers, &instruction) ||
			!port_sse_execute(&instruction, state->extended + PORT_SSE_XMM + instruction.xmm * 16,
				state->extended + PORT_SSE_MXCSR))
		return PORT_SSE_SEARCH;
	port_sse_made(state->eip, &instruction, state->ebp);
	state->eip += instruction.length;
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

#include "fault_stack_linux.h"
#include "fault_report_linux.h"

/* the action each signal had before (port_fault_signals): where what the fix-up does not make goes */
static struct sigaction port_sse_next[PORT_FAULT_SIGNALS];

/* Run the faulting SSE instruction and advance the saved instruction pointer.
   Call this only for a general protection fault.
   Return 1 if the thread can resume after the instruction. Return 0 if the
   saved register state is missing, the instruction does not qualify for
   the fix-up, or the memory access fails. */
static int port_sse_fix(ucontext_t *state)
{
	greg_t *r = state->uc_mcontext.gregs;
	unsigned char *fp = (unsigned char *)state->uc_mcontext.fpregs;
	struct port_sse_instruction instruction;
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
	if (!port_sse_decode((const unsigned char *)(uintptr_t)(uint32_t)r[REG_EIP], registers, &instruction) ||
			!port_sse_execute(&instruction, fp + PORT_SSE_FPSTATE_XMM + instruction.xmm * 16, fp + PORT_SSE_FPSTATE_MXCSR))
		return 0;
	port_sse_made((uint32_t)r[REG_EIP], &instruction, (uint32_t)r[REG_EBP]);
	r[REG_EIP] = (greg_t)((uint32_t)r[REG_EIP] + instruction.length);
	return 1;
}

/* log_limit.c's: the log left alone, and player.c's: the message window;
   weak names, null in a program without them */
void port_log_settle(void) __attribute__((weak));
void port_player_crashed(void) __attribute__((weak));

/* Hand a signal to the action that was there before the handler. */
static void port_sse_pass_on(struct sigaction next, int signal_number, siginfo_t *information, void *context, int sent)
{
	/* Both forms of handler share the field that holds SIG_DFL or SIG_IGN. */
	if (next.sa_handler == SIG_DFL || next.sa_handler == SIG_IGN)
	{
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
	else if (next.sa_flags & SA_SIGINFO)
		next.sa_sigaction(signal_number, information, context);
	else
		next.sa_handler(signal_number);
}

static void port_sse_handler(int signal_number, siginfo_t *information, void *context)
{
	const int error = errno; /* the interrupted code's */
	const int sent = information && information->si_code <= 0; /* by a program, this one or another, and by no fault */
	const int bad_page = signal_number == SIGSEGV && information &&
		(information->si_code == SEGV_MAPERR || information->si_code == SEGV_ACCERR);
	int which = 0;
	/* a general protection fault comes with SI_KERNEL and no address */
	if (signal_number == SIGSEGV && information && information->si_code == SI_KERNEL && port_sse_fix(context))
	{
		errno = error;
		return;
	}
	while (which < PORT_FAULT_SIGNALS - 1 && port_fault_signals[which].number != signal_number)
		which++;
	if (information && context && (!sent || information->si_pid == getpid()))
	{
		if (port_log_settle)
			port_log_settle();
		if (!bad_page || !port_fault_overflow(information, context))
			port_fault_crash(which, information, context);
		if (port_player_crashed)
			port_player_crashed();
	}
	port_sse_pass_on(port_sse_next[which], signal_number, information, context, sent);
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

#include "program_end_linux.h"

#endif

/* Tries to install the fix-up when the program starts (see "Where it is put in place").
   On Linux, the constructor also asks for the main thread's alternate
   signal stack (fault_stack_linux.h). */
__attribute__((constructor)) static void port_sse_fixup_start(void)
{
	port_host_fault_stack();
	port_sse_fixup_install();
}

#else

/* an empty file is not valid C; the fix-up is for the 32-bit x86 hosts */
typedef int port_sse_fixup_not_x86;

#endif

