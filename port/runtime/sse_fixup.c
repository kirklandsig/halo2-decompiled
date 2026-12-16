/* port/runtime/sse_fixup.c: the fix-up of aligned SSE moves whose memory
   operand is not on a 16-byte boundary, in every program that links the
   runtime, on Linux and on Windows.

   Why. The console's compiler happens to put some of the game's stack
   buffers on a 16-byte boundary, and the game's code then reads the
   objects it builds in them with SSE moves that need one (movaps and its
   kind). The port's compiler owes a char array no alignment (on the 32-bit
   x86 targets a local array of any size is aligned to 1; only the 64-bit
   targets' ABI gives a large one 16), so there such a move faults: a
   general protection fault, for which the processor gives no address. The
   online lane met it first, as its stop 10 (port/online/README.md):
   function_3009e0 builds a leaf's shape in a char buffer[0x100], and the
   leaf's code (function_2deb20, rotate_2da450) reads it with movaps, on
   the vehicles' ray tests in a multiplayer game. No compile option answers
   it (the online lane's round 236: the frame is already realigned, and the
   buffer sits at a fixed odd offset in it); the game source's own answer
   (the buffer aligned) is its owner's to give. Until then, and for any
   other place of the kind, the runtime does what that lane's test host
   does, for every run.

   What. When the faulting instruction is one of the moves below and its
   memory operand is not on a 16-byte boundary, the fault handler makes the
   move itself, unaligned, on the XMM register in the interrupted thread's
   saved state, and the thread goes on after the instruction. The moves:
   0f 28 and 0f 29 (movaps; movapd with the 66 prefix), 0f 2b (movntps;
   movntpd with 66), 66 0f 6f and 66 0f 7f (movdqa), 66 0f e7 (movntdq),
   with any 32-bit memory operand (a base, an index with its scale, a
   displacement). Nothing else: an SSE instruction that computes on an
   unaligned memory operand faults as before. The port builds the game at
   -O0 (port/link.py, the Windows link), where the compiler reads memory
   into a register with a move before it computes, so the moves are the
   whole of this kind of fault there; an optimised build folds reads into
   arithmetic, which this does not decode.

   Memory. The move's 16 bytes are read or written only when the host says
   they can be: on Linux through process_vm_readv and process_vm_writev on
   the process itself (an address that is not mapped, or a store to a page
   that is not writable, fails there and not in the handler); on Windows
   after VirtualQuery says every page of the 16 bytes is committed and
   readable, or writable for a store. A store the host takes only in part
   (its end on a page it refuses) has its first part put back. A move that
   cannot be made so is not made: the fault goes on as below.

   What goes on. Any other fault, and a move that cannot be made, goes to
   what handled faults before: on Linux the SIGSEGV action that was in
   place when the fix-up was put in (port/link.py's run image's report, a
   test host's own), called as the kernel would call it; with the
   default action, that action is put back and the instruction runs again,
   so the process ends as it did without the fix-up. On Windows the
   handler is the first vectored exception handler, and it lets every
   exception it does not fix go on to the rest (the start-up's crash
   report at the end, windows/start.c).

   Reports. Each new place (the instruction's address) is written once to
   the standard error with the move, its address and the callers found on
   the frame pointer chain (the game's code keeps a frame pointer at -O0;
   only return addresses inside the program's image are named),
   and a count at 1000 moves and each power of ten after; the first 64
   places are kept (port_sse_fixup_moves). The text is made and written
   without the C library's print (a fault can come in the middle of it).

   The switch. HALO2_PORT_SSE_FIXUP=0 turns it off (the moves fault as
   before); any other value, or none, leaves it on.

   Where it is put in place. A constructor (below) calls
   port_sse_fixup_install when the program starts. On Linux that is a
   constructor with no priority, which runs after those with one and, among
   the rest, in the order of the link: port/link.py's run image installs
   its own fault report from the first object of its link, so the fix-up
   comes after it and keeps it as the next handler. Host code that sets a
   SIGSEGV action later calls port_sse_fixup_install again (host_faults.h).
   On Windows the order does not matter: a vectored handler runs before any
   other way of handling an exception.

   Plain C for the 32-bit x86 hosts; on Windows only the compiler's own
   headers (host_windows.h), and every Windows call here is one whose name
   the game does not use. */

#define _GNU_SOURCE

#if defined(__i386__)

#ifdef _WIN32
#include "host_windows.h" /* getenv, strcmp, memcpy, write */
#else
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/uio.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#endif

#include "host_faults.h"

#define PORT_SSE_PLACES 64       /* the places kept and reported */
#define PORT_SSE_CALLERS 8       /* callers a place's report names at most */
#define PORT_SSE_FRAME_SPAN 0x100000 /* how far above a frame the next one may lie */

/* ---- the moves ---- */

struct port_sse_move
{
	uint32_t address;      /* the memory operand */
	unsigned int length;   /* the instruction's bytes */
	unsigned int xmm;      /* the XMM register, 0 to 7 */
	int store;             /* 1: register to memory; 0: memory to register */
	const char *name;      /* the instruction, for the report */
};

static uint32_t port_sse_word(const unsigned char *bytes)
{
	return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

/* The instruction at code, with the general registers in the order its
   encoding numbers them (eax, ecx, edx, ebx, esp, ebp, esi, edi): 1 when
   it is one of the moves and its operand is not on a 16-byte boundary,
   with *move filled. Reads no byte past the end of such an instruction
   (the processor has just read them all), and stops at the first byte
   that is not one. */
static int port_sse_decode(const unsigned char *code, const uint32_t registers[8], struct port_sse_move *move)
{
	const unsigned char *at = code;
	int wide = 0;
	unsigned int mod, rm;
	uint32_t address;
	if (*at == 0x66)
	{
		wide = 1;
		at++;
	}
	if (*at++ != 0x0f)
		return 0;
	switch (*at++)
	{
	case 0x28:
		move->store = 0;
		move->name = wide ? "movapd" : "movaps";
		break;
	case 0x29:
		move->store = 1;
		move->name = wide ? "movapd" : "movaps";
		break;
	case 0x2b:
		move->store = 1;
		move->name = wide ? "movntpd" : "movntps";
		break;
	/* without 66 these three are MMX moves of 8 bytes, which need no
	   alignment */
	case 0x6f:
		if (!wide)
			return 0;
		move->store = 0;
		move->name = "movdqa";
		break;
	case 0x7f:
		if (!wide)
			return 0;
		move->store = 1;
		move->name = "movdqa";
		break;
	case 0xe7:
		if (!wide)
			return 0;
		move->store = 1;
		move->name = "movntdq";
		break;
	default:
		return 0;
	}
	/* the operand: ModRM, then SIB and the displacement (32-bit
	   addressing); mod 3 is a register, which never faults so */
	mod = *at >> 6;
	rm = *at & 7;
	move->xmm = (*at >> 3) & 7;
	at++;
	if (mod == 3)
		return 0;
	if (rm == 4)
	{
		unsigned int scale = *at >> 6, index = (*at >> 3) & 7, base = *at & 7;
		at++;
		if (base == 5 && mod == 0)
		{
			address = port_sse_word(at);
			at += 4;
		}
		else
			address = registers[base];
		if (index != 4)
			address += registers[index] << scale;
	}
	else if (rm == 5 && mod == 0)
	{
		address = port_sse_word(at);
		at += 4;
	}
	else
		address = registers[rm];
	if (mod == 1)
	{
		address += (uint32_t)(int32_t)(signed char)*at;
		at += 1;
	}
	else if (mod == 2)
	{
		address += port_sse_word(at);
		at += 4;
	}
	move->address = address;
	move->length = (unsigned int)(at - code);
	return (address & 15) != 0;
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
	uintptr_t region_base;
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

static int port_sse_read(uint32_t address, void *bytes, size_t length)
{
	struct iovec local, remote;
	local.iov_base = bytes;
	local.iov_len = length;
	remote.iov_base = (void *)(uintptr_t)address;
	remote.iov_len = length;
	return process_vm_readv(getpid(), &local, 1, &remote, 1, 0) == (ssize_t)length;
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
	if (written > 0)
	{
		/* the host took the first part only: it is put back */
		local.iov_base = before;
		local.iov_len = (size_t)written;
		remote.iov_len = (size_t)written;
		process_vm_writev(getpid(), &local, 1, &remote, 1, 0);
	}
	return 0;
}

#endif

/* the move itself, on the register's 16 bytes in the saved state */
static int port_sse_make(const struct port_sse_move *move, unsigned char *xmm)
{
	if (move->store)
		return port_sse_write(move->address, xmm, 16);
	return port_sse_read(move->address, xmm, 16);
}

/* ---- the count and the reports ---- */

static volatile unsigned long port_sse_moves_made;
static volatile unsigned long port_sse_places_kept;
static volatile uint32_t port_sse_place[PORT_SSE_PLACES];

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
		uint32_t seen = port_sse_place[i];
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

/* The program's own image, where a caller must lie: on Linux its code
   (from the start of the executable to the end of its text, which the
   linker defines when asked); on Windows the whole image (its base and
   the size its header gives). Both ends 0 when the linker gave none. */
#ifdef _WIN32
extern char __ImageBase[] __attribute__((weak));

static void port_sse_image(uint32_t *start, uint32_t *end)
{
	const unsigned char *base = (const unsigned char *)__ImageBase;
	uint32_t header;
	if (!base || base[0] != 'M' || base[1] != 'Z')
		return;
	header = port_sse_word(base + 0x3c);
	if (base[header] != 'P' || base[header + 1] != 'E')
		return;
	*start = (uint32_t)(uintptr_t)base;
	*end = *start + port_sse_word(base + header + 0x50);
}
#else
extern char __executable_start[] __attribute__((weak));
extern char etext[] __attribute__((weak));

static void port_sse_image(uint32_t *start, uint32_t *end)
{
	if (!__executable_start || !etext)
		return;
	*start = (uint32_t)(uintptr_t)__executable_start;
	*end = (uint32_t)(uintptr_t)etext;
}
#endif

/* a move made at the instruction at, with the frame pointer frame */
static void port_sse_made(uint32_t at, const struct port_sse_move *move, uint32_t frame)
{
	unsigned long total = __sync_add_and_fetch(&port_sse_moves_made, 1);
	struct port_sse_line line;
	if (port_sse_new_place(at))
	{
		int callers = 0;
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
		port_sse_put(&line, "; callers");
		/* the frame pointer chain: each frame holds the one above it and
		   the return address; a link must be 4-byte aligned and lie above
		   the one before it, within PORT_SSE_FRAME_SPAN. A return address
		   outside the program's image (the host's libraries, or a word of
		   a function that keeps no frame pointer) is left out */
		uint32_t image_start = 0, image_end = 0;
		int links = 0;
		port_sse_image(&image_start, &image_end);
		while (callers < PORT_SSE_CALLERS && links < 2 * PORT_SSE_CALLERS && frame && (frame & 3) == 0)
		{
			uint32_t words[2];
			if (!port_sse_read(frame, words, sizeof(words)))
				break;
			links++;
			if (image_end == 0 || (words[1] >= image_start && words[1] < image_end))
			{
				port_sse_put(&line, " ");
				port_sse_put_hex(&line, words[1]);
				callers++;
			}
			if (words[0] <= frame || words[0] - frame > PORT_SSE_FRAME_SPAN)
				break;
			frame = words[0];
		}
		if (callers == 0)
			port_sse_put(&line, " (none found)");
		port_sse_say(&line);
	}
	if (total >= 1000)
	{
		unsigned long power = 1000;
		while (power < total && power <= 0xffffffffUL / 10)
			power *= 10;
		if (power == total)
		{
			line.length = 0;
			port_sse_put(&line, "port runtime: sse fix-up: ");
			port_sse_put_number(&line, total);
			port_sse_put(&line, " moves made unaligned so far, at ");
			port_sse_put_number(&line, port_sse_places_kept);
			port_sse_put(&line, port_sse_places_kept == PORT_SSE_PLACES ? " places or more" : " places");
			port_sse_say(&line);
		}
	}
}

unsigned long PORT_HOST_CALL port_sse_fixup_moves(unsigned long *places)
{
	if (places)
		*places = port_sse_places_kept;
	return port_sse_moves_made;
}

/* the switch: on unless HALO2_PORT_SSE_FIXUP is "0" */
static int port_sse_wanted(void)
{
	const char *setting = getenv("HALO2_PORT_SSE_FIXUP");
	return !(setting && strcmp(setting, "0") == 0);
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
#define PORT_SSE_CONTEXT_EXTENDED 0x00010020UL      /* the state holds the FXSAVE image */
#define PORT_SSE_XMM 160                            /* XMM0 in the FXSAVE image */
#define PORT_SSE_CONTINUE (-1L)                     /* go on at the state's address */
#define PORT_SSE_SEARCH 0L                          /* not this handler's: the next one */

static void *port_sse_handle;

static long __stdcall port_sse_vectored(void *pointers)
{
	struct port_sse_record *record = ((struct port_sse_pointers *)pointers)->record;
	struct port_sse_context *state = ((struct port_sse_pointers *)pointers)->context;
	struct port_sse_move move;
	uint32_t registers[8];
	if ((record->code != PORT_SSE_ACCESS_VIOLATION && record->code != PORT_SSE_PRIVILEGED) ||
			(state->flags & PORT_SSE_CONTEXT_EXTENDED) != PORT_SSE_CONTEXT_EXTENDED)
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
			!port_sse_make(&move, state->extended + PORT_SSE_XMM + move.xmm * 16))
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

#else

/* in the signal frame's floating-point state (the kernel's 32-bit layout,
   which ucontext's fpregs points to): the word that is 0 when the FXSAVE
   image follows, and XMM0 in that image */
#define PORT_SSE_FPSTATE_MAGIC 110
#define PORT_SSE_FPSTATE_XMM 272

/* the SIGSEGV action in place before the fix-up's: where what the fix-up
   does not make goes */
static struct sigaction port_sse_next;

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
			!port_sse_make(&move, fp + PORT_SSE_FPSTATE_XMM + move.xmm * 16))
		return 0;
	port_sse_made((uint32_t)r[REG_EIP], &move, (uint32_t)r[REG_EBP]);
	r[REG_EIP] = (greg_t)((uint32_t)r[REG_EIP] + move.length);
	return 1;
}

static void port_sse_handler(int signal_number, siginfo_t *information, void *context)
{
	struct sigaction next = port_sse_next;
	/* a general protection fault comes with SI_KERNEL and no address */
	if (information && information->si_code == SI_KERNEL && port_sse_fix((ucontext_t *)context))
		return;
	if (next.sa_flags & SA_SIGINFO)
	{
		if (next.sa_sigaction)
		{
			next.sa_sigaction(signal_number, information, context);
			return;
		}
	}
	else if (next.sa_handler != SIG_DFL && next.sa_handler != SIG_IGN)
	{
		next.sa_handler(signal_number);
		return;
	}
	/* the default: put back, so the instruction faults again and the
	   process ends as it would have without the fix-up */
	next.sa_flags &= ~SA_SIGINFO;
	next.sa_handler = SIG_DFL;
	sigaction(SIGSEGV, &next, NULL);
}

static int port_sse_in_front(const struct sigaction *action)
{
	return (action->sa_flags & SA_SIGINFO) && action->sa_sigaction == port_sse_handler;
}

int PORT_HOST_CALL port_sse_fixup_install(void)
{
	struct sigaction now, ours;
	if (sigaction(SIGSEGV, NULL, &now) != 0)
		return 0;
	if (!port_sse_wanted())
	{
		if (port_sse_in_front(&now))
			sigaction(SIGSEGV, &port_sse_next, NULL);
		return 0;
	}
	if (port_sse_in_front(&now))
		return 1;
	port_sse_next = now;
	memset(&ours, 0, sizeof(ours));
	ours.sa_sigaction = port_sse_handler;
	ours.sa_flags = SA_SIGINFO | SA_ONSTACK;
	sigemptyset(&ours.sa_mask);
	return sigaction(SIGSEGV, &ours, NULL) == 0;
}

/* ---- the program's own interrupt (host_faults.h), Linux's half; the
   Windows one is the start-up's (windows/start.c) ---- */

/* Ctrl+C at a terminal sends the interrupt signal, whose action ends the
   run: the system's default (the port sets no handler of its own; the
   process ends at once, with no exit-time function), or a handler the
   program has set. The call sends the same signal to its own process
   (never to its process group). An action of "ignore" (a run started in
   the background by a shell without job control has it) is set back to
   the default first, and the calling thread lets the signal in, so the
   run ends however the program's other threads hold it off. With the
   default action the process has ended before kill returns; should it
   not have in two seconds, it ends with the shell's status for the
   signal, 130. With a handler of the program's own, that handler runs as
   at Ctrl+C, and the call returns. */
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

/* in place when the program starts (see "Where it is put in place") */
__attribute__((constructor)) static void port_sse_fixup_start(void)
{
	port_sse_fixup_install();
}

#else

/* an empty file is not valid C; the fix-up is for the 32-bit x86 hosts */
typedef int port_sse_fixup_not_x86;

#endif
