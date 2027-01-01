/* port/runtime/windows/start_places.h reports where the program's threads are at a crash (start_crash.h),
   at a time limit or on request (start_watch.h). It is part of start.c.
   Start with port_threads_places for the list of threads and port_callers for the search for callers on a stack.

   Any thread may hold any lock. While a thread is suspended, the report reads memory and registers
   without taking any lock of the C library or the heap. */
#ifndef PORT_WINDOWS_START_PLACES_H
#define PORT_WINDOWS_START_PLACES_H

/* ---- the callers on a stack ---- */

/* the possible return addresses the stack scan reports at most
   (port/link/name_report.py shows up to twelve callers) */
#define PORT_REPORT_CALLERS 12

/* The bounds of the stack whose frames are followed. port_thread_callers (start_crash.h) sets them
   for the thread that crashed or for one that is held still. */
static uint32_t port_walked_low, port_walked_high;

static int port_program_read(uint32_t address, void *bytes, size_t length);

/* Byte offsets from the image base, the PE header and each section record,
   the size of a section record and the flag for executable sections. */
enum
{
	port_pe_offset = 0x3c,
	port_pe_section_count = 6,
	port_pe_optional_size = 20,
	port_pe_optional_header = 24,
	port_section_virtual_size = 8,
	port_section_virtual_address = 12,
	port_section_flags = 36,
	port_section_bytes = 40,
	port_section_executable = 0x20000000
};

/* Finds the span of executable sections once for each reporting thread.
   A crash can overlap a time limit. Each thread keeps its own code
   bounds so it can read code without waiting for the other thread.
   The stack bounds that port_program_read uses are shared. */
static const struct port_program_code *port_program(void)
{
	static __thread struct port_program_code program;
	if (program.read)
		return &program;
	const unsigned char *base = (const unsigned char *)__ImageBase;
	const unsigned char *pe = base + *(const uint32_t *)(base + port_pe_offset);
	const unsigned int sections = *(const unsigned short *)(pe + port_pe_section_count);
	const unsigned char *section = pe + port_pe_optional_header + *(const unsigned short *)(pe + port_pe_optional_size);
	unsigned int i;
	for (i = 0; i < sections; i++, section += port_section_bytes)
	{
		if (!(*(const uint32_t *)(section + port_section_flags) & port_section_executable))
			continue;
		const uint32_t first = (uint32_t)(unsigned long)base + *(const uint32_t *)(section + port_section_virtual_address);
		const uint32_t last = first + *(const uint32_t *)(section + port_section_virtual_size);
		if (!program.start || first < program.start)
			program.start = first;
		if (last > program.end)
			program.end = last;
	}
	program.read = port_program_read;
	return &program;
}

/* Copies length bytes from address into bytes and returns 1.
   Returns 0 without copying if the range falls outside the program's
   code span and the stack being examined. */
static int port_program_read(uint32_t address, void *bytes, size_t length)
{
	const struct port_program_code *program = port_program();
	const int code = address >= program->start && address < program->end;
	const uint32_t end = code ? program->end : port_walked_high;
	size_t i;
	if ((!code && address < port_walked_low) || address >= end || length > end - address)
		return 0;
	for (i = 0; i < length; i++)
		((unsigned char *)bytes)[i] = ((const unsigned char *)(unsigned long)address)[i];
	return 1;
}

/* Appends "; stack: " and up to PORT_REPORT_CALLERS possible return
   addresses, nearest the stack pointer first. Returns the next free
   position in the text. Appends nothing when it finds none.
   STACK is the stack pointer. The words from there up to STACK_HIGH are
   read only when the pointer is inside the bounds given. */
static char *port_callers(char *at, const unsigned long *stack, unsigned long stack_low, unsigned long stack_high)
{
	const struct port_program_code *program;
	uint32_t target;
	int found = 0;
	if ((unsigned long)stack < stack_low || (unsigned long)stack >= stack_high)
		return at;
	program = port_program();
	for (; found < PORT_REPORT_CALLERS && (unsigned long)(stack + 1) <= stack_high; stack++)
	{
		if (!port_call_before(program, *stack, &target))
			continue;
		at = port_text(at, found ? " " : "; stack: ");
		at = port_hex(at, *stack);
		found++;
	}
	return at;
}

/* ---- the threads' places ---- */

/* Where a thread is: its instruction and stack pointers, and the lowest
   address and the top of its stack's committed part. For the thread that
   crashed the pointers are as the exception left them. The id is filled
   in for that thread only. */
struct port_thread_context
{
	unsigned long id, eip, esp, stack_low, stack_top;
};

/* port_places_busy is 1 while a thread writes the list.
   port_places_take tries to claim the list for the caller. It returns 1
   on success or 0 after at most wait_ms sleeps of one millisecond each.
   A crash report or a time limit proceeds even if the wait expires. */
static volatile long port_places_busy;

static int port_places_take(int wait_ms)
{
	long none = 0;
	int waited = 0;
	while (!__atomic_compare_exchange_n(&port_places_busy, &none, 1, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
	{
		if (waited++ >= wait_ms)
			return 0;
		none = 0;
		SleepEx(1, 0);
	}
	return 1;
}

/* who writes the run's final list: 0 nobody yet, 1 the time limit, 2 a
   crash's report */
static volatile long port_places_owner;

/* A crash allows this many seconds for the thread list, plus PORT_OVERFLOW_SECONDS
   for a stack overflow. The timed run's fallback polls for the list with up to
   PORT_PLACES_SECONDS * 100 ten-millisecond sleeps. */
#define PORT_PLACES_SECONDS 10

/* OpenThread rights to suspend and resume, read registers and query stack bounds. */
enum
{
	port_thread_suspend_resume = 0x02,
	port_thread_get_context = 0x08,
	port_thread_query_information = 0x40,
	port_thread_report_access = port_thread_suspend_resume | port_thread_get_context | port_thread_query_information
};

/* the main thread (a handle that may suspend it and read its registers,
   or null) and its stack's top, kept by the entry point for the time
   limit's report */
static void *port_main_thread;
static unsigned long port_main_stack_high, port_main_thread_id;
/* the stack words each thread's line gives (HALO2_PORT_WINDOWS_STACK_WORDS),
   and the most it may ask for; the threads listed at most besides the one that crashed */
#define PORT_PLACE_WORDS 256
#define PORT_PLACE_WORDS_MOST 4096
#define PORT_PLACE_THREADS 512
static unsigned long port_place_words = PORT_PLACE_WORDS;

/* The ID of the thread that ends a timed run when it takes too long
   (port_time_fallback in start_watch.h), and whether the threads' places
   are done, which that thread waits for. The time limit's list leaves
   out its own thread and the fallback thread if its ID is known. */
static volatile unsigned long port_fallback_thread_id;
static volatile int port_places_done;

/* CONTEXT for x86: a thread's registers, by the names that the reports read. The parts
   asked for are CONTEXT_i386 | CONTEXT_CONTROL */
struct port_registers
{
	unsigned long parts;
	unsigned char others[0xb0];
	unsigned long ebp, eip, cs, flags, esp, ss;
	unsigned char extended[512];
};
typedef char port_registers_size[sizeof(struct port_registers) == 0x2cc &&
	__builtin_offsetof(struct port_registers, esp) == 0xc4 ? 1 : -1];
#define PORT_REGISTERS_CONTROL 0x00010001ul

/* Writes a line with the main thread's place and its possible callers.
   Writes nothing when there is no handle or the thread cannot be held.
   Use the handle and stack top saved at startup. port_thread_hold would
   open a new handle and query the stack again at the time limit.
   The thread is held still while its registers and its callers are read
   (memory reads only: it may hold any lock). It is let go before the line
   is written. */
static void port_main_thread_place(void)
{
	static struct port_registers registers __attribute__((aligned(16)));
	char text[600], *at = text;
	if (!port_main_thread)
		return;
	if (SuspendThread(port_main_thread) == 0xfffffffful)
		return;
	registers.parts = PORT_REGISTERS_CONTROL;
	at = port_text(at, "port windows: the main thread at ");
	if (GetThreadContext(port_main_thread, &registers))
	{
		unsigned long eip = registers.eip;
		unsigned long *stack = (unsigned long *)registers.esp;
		at = port_hex(at, eip);
		at = port_text(at, " (image base ");
		at = port_hex(at, (unsigned long)__ImageBase);
		at = port_text(at, ")");
		/* read the stack from the thread's stack pointer up to its top */
		at = port_callers(at, stack, (unsigned long)stack, port_main_stack_high);
	}
	else
		at = port_text(at, "an unknown place (its registers could not be read)");
	ResumeThread(port_main_thread);
	at = port_text(at, "\n");
	*at = 0;
	port_say(text);
}

/* Copies up to port_place_words words from the stack pointer toward the
   top of the stack. Returns the number copied, or zero if the pointer is
   out of bounds, is unaligned or has no whole word left to read.
   Only read memory while a thread is suspended. It may hold any lock,
   including the heap's and standard error's. */
static unsigned long port_copy_stack_words(const struct port_thread_context *place, unsigned long *words)
{
	unsigned long at = place->esp, count = 0;
	if (at >= place->stack_low && at < place->stack_top && !(at & 3))
		for (; count < port_place_words && at + 4 <= place->stack_top; at += 4)
			words[count++] = *(const unsigned long *)at;
	return count;
}

/* Holds a thread still and copies its instruction and stack pointers into *PLACE.
   The caller initializes the stack bounds in *PLACE to zero. This function fills
   them in if it gets the address of the thread's information block.
   Returns the thread's handle, which the caller gives to port_thread_go_on.
   On failure it returns null and puts the rest of the thread's line in *WHY.

   System calls that may take a lock come before the thread is held. Read the
   information block while the thread is held. Until then the thread may end
   and its information block may disappear. */
static void *port_thread_hold(unsigned long id, struct port_registers *registers, struct port_thread_context *place,
	const char **why)
{
	/* THREAD_BASIC_INFORMATION gives the information block, with the stack
	   base and limit at offsets 4 and 8. */
	unsigned long basic[7], block = 0;
	void *thread = OpenThread(port_thread_report_access, 0, id);
	*why = " could not be opened (it may have ended)";
	if (!thread)
		return 0;
	if (NtQueryInformationThread(thread, 0, basic, sizeof(basic), 0) == 0)
		block = basic[1];
	*why = " at an unknown place (it could not be held still)";
	if (SuspendThread(thread) != 0xfffffffful)
	{
		registers->parts = PORT_REGISTERS_CONTROL;
		if (GetThreadContext(thread, registers))
		{
			place->eip = registers->eip;
			place->esp = registers->esp;
			if (block)
			{
				place->stack_top = ((const unsigned long *)block)[1];
				place->stack_low = ((const unsigned long *)block)[2];
			}
			return thread;
		}
		ResumeThread(thread);
		*why = " at an unknown place (its registers could not be read)";
	}
	NtClose(thread);
	return 0;
}

/* Lets a thread that port_thread_hold holds run again and closes its handle. */
static void port_thread_go_on(void *thread)
{
	ResumeThread(thread);
	NtClose(thread);
}

/* Appends the instruction pointer, stack pointer, stack top and any words copied. */
static char *port_format_thread_place(char *at, const struct port_thread_context *place,
	const unsigned long *words, unsigned long got)
{
	unsigned long i;
	at = port_text(at, " at ");
	at = port_hex(at, place->eip);
	at = port_text(at, " (image base ");
	at = port_hex(at, (unsigned long)__ImageBase);
	at = port_text(at, "); stack pointer ");
	at = port_hex(at, place->esp);
	at = port_text(at, ", top ");
	at = place->stack_top ? port_hex(at, place->stack_top) : port_text(at, "unknown");
	if (port_place_words)
	{
		at = port_text(at, "; stack words:");
		if (!got)
			at = port_text(at, " none (no complete aligned word within the known stack bounds)");
		for (i = 0; i < got; i++)
		{
			*at++ = ' ';
			at = port_hex(at, words[i]);
		}
	}
	return at;
}

/* Writes one thread's instruction pointer, stack pointer, stack top and
   stack words, or a message if the thread or its registers are unavailable.
   The faulting thread waits in the crash filter, so use its saved exception
   context. Any other thread goes on before its line is written. */
static void port_thread_place(unsigned long id, const struct port_thread_context *crashed)
{
	static unsigned long words[PORT_PLACE_WORDS_MOST];
	static char text[PORT_PLACE_WORDS_MOST * 11 + 400];
	struct port_thread_context place = {0};
	char *at = text;
	at = port_text(at, "port windows: thread ");
	at = port_hex(at, id);
	if (id == port_main_thread_id)
		at = port_text(at, " (the main thread)");
	if (crashed)
	{
		place = *crashed;
		at = port_format_thread_place(at, &place, words, port_copy_stack_words(&place, words));
	}
	else
	{
		static struct port_registers registers __attribute__((aligned(16)));
		const char *why;
		void *thread = port_thread_hold(id, &registers, &place, &why);
		if (thread)
		{
			const unsigned long got = port_copy_stack_words(&place, words);
			port_thread_go_on(thread);
			at = port_format_thread_place(at, &place, words, got);
		}
		else
			at = port_text(at, why);
	}
	at = port_text(at, "\n");
	*at = 0;
	port_say(text);
}

static unsigned long port_place_ids[PORT_PLACE_THREADS];

/* Stores up to PORT_PLACE_THREADS IDs from this process, skipping the calling thread and LEFT_OUT.
   Returns the number stored, or -1 with a message if the snapshot fails.
   The snapshot can take the heap's lock, so no thread may be held still meanwhile. */
static long port_threads_list(unsigned long left_out)
{
	/* THREADENTRY32 holds its size, a count, the thread ID, the process
	   ID, two priorities and flags. The calling thread's information
	   block holds the current process ID at offset 0x20. */
	unsigned long entry[7], process, me = port_thread_id();
	long count = 0;
	void *snapshot;
	__asm__ volatile("movl %%fs:0x20, %0" : "=r"(process));
	snapshot = CreateToolhelp32Snapshot(0x4ul, 0);
	if (snapshot == (void *)-1)
	{
		port_say("port windows: the threads' places: the system's list of threads could not be read\n");
		return -1;
	}
	entry[0] = sizeof(entry);
	if (Thread32First(snapshot, entry))
		do
		{
			if (entry[3] == process && entry[2] != me && entry[2] != left_out && count < PORT_PLACE_THREADS)
				port_place_ids[count++] = entry[2];
			entry[0] = sizeof(entry);
		} while (Thread32Next(snapshot, entry));
	NtClose(snapshot);
	return count;
}

/* Reports where the process's threads are at a crash, at the time limit or on request.
   Selects up to PORT_PLACE_THREADS threads of this process, excluding the calling thread.
   A line before the list gives the thread count and one after it gives the number of lines written.

   At a crash, adds the faulting thread first, with the registers saved by the exception.
   When CRASHED is null, omits the fallback thread if its ID is known.
   A zero REQUEST then means the time limit. A nonzero REQUEST identifies
   the request whose thread writes the report. */
static void port_threads_places(const struct port_thread_context *crashed, unsigned long request)
{
	const long count = port_threads_list(crashed ? crashed->id : __atomic_load_n(&port_fallback_thread_id, __ATOMIC_SEQ_CST));
	char text[360], *at = text;
	long i;
	if (count < 0)
		return;
	const unsigned long total = (unsigned long)count + (crashed ? 1 : 0);
	if (request)
	{
		at = port_text(at, "port windows: the threads at request ");
		at = port_decimal(at, request);
		at = port_text(at, ": ");
	}
	else
		at = port_text(at, crashed ? "port windows: the threads at the crash: " :
			"port windows: the threads at the time limit: ");
	at = port_decimal(at, total);
	at = port_text(at, crashed ? " (the thread that crashed first, as the exception left it; the report's own thread "
		"left out), each other held still in turn; up to " : request ? " (the requests' own thread left out), each "
		"held still in turn; up to " : " (the time limit's own two left out), each held still in turn; up to ");
	at = port_decimal(at, port_place_words);
	at = port_text(at, " stack words each, from the stack pointer up\n");
	*at = 0;
	port_say(text);
	if (crashed)
		port_thread_place(crashed->id, crashed);
	for (i = 0; i < count; i++)
		port_thread_place(port_place_ids[i], 0);
	at = text;
	at = port_text(at, "port windows: the threads' places end (lines written: ");
	at = port_decimal(at, total);
	at = port_text(at, ")\n");
	*at = 0;
	port_say(text);
}

#endif
