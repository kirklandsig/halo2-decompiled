/* port/runtime/windows/start_places.h: where the program's threads are, for the start-up's reports (start.c): the callers
   on a stack, and a line for each thread, at a crash (start_crash.h), at a time limit and on request (start_watch.h).

   Any of the threads may hold any lock, so this reads memory and registers and takes none of the C library's or the
   heap's while one is held still. */
#ifndef PORT_WINDOWS_START_PLACES_H
#define PORT_WINDOWS_START_PLACES_H

/* ---- the callers on a stack ---- */

/* the callers a report names at most (port/link/name_report.py shows
   up to twelve) */
#define PORT_REPORT_CALLERS 12

/* the image's code: the span of its executable sections, from the section
   table behind the PE header */
static void port_code_span(unsigned long *start, unsigned long *end)
{
	unsigned char *pe = (unsigned char *)__ImageBase + *(unsigned long *)(__ImageBase + 0x3c);
	unsigned int sections = *(unsigned short *)(pe + 6), i;
	unsigned char *section = pe + 24 + *(unsigned short *)(pe + 20);
	*start = *end = 0;
	for (i = 0; i < sections; i++, section += 40)
	{
		/* IMAGE_SCN_MEM_EXECUTE; the section's place and size in memory */
		unsigned long first = (unsigned long)__ImageBase + *(unsigned long *)(section + 12);
		unsigned long last = first + *(unsigned long *)(section + 8);
		if (!(*(unsigned long *)(section + 36) & 0x20000000ul))
			continue;
		if (!*start || first < *start)
			*start = first;
		if (last > *end)
			*end = last;
	}
}

/* 1 when an address looks like a return address: e8 and a 32-bit
   offset, or ff /2 with a register or one of the memory operands
   below (a base register with no, an 8-bit or a 32-bit displacement;
   an index byte; a 32-bit address). The 7 bytes before it are in
   the code span */
static int port_follows_call(unsigned long word, unsigned long code_start, unsigned long code_end)
{
	const unsigned char *at = (const unsigned char *)word;
	if (word < code_start + 7 || word > code_end)
		return 0;
	if (at[-5] == 0xe8)
		return 1; /* call rel32 */
	if (at[-2] == 0xff && ((at[-1] & 0xf8) == 0xd0 || ((at[-1] & 0xf8) == 0x10 && (at[-1] & 7) != 4 &&
		(at[-1] & 7) != 5)))
		return 1; /* call reg, call [reg] */
	if (at[-3] == 0xff && (((at[-2] & 0xf8) == 0x50 && (at[-2] & 7) != 4) || at[-2] == 0x14))
		return 1; /* call [reg+disp8], call [index] */
	if (at[-4] == 0xff && at[-3] == 0x54)
		return 1; /* call [index+disp8] */
	if (at[-6] == 0xff && (at[-5] == 0x15 || ((at[-5] & 0xf8) == 0x90 && (at[-5] & 7) != 4)))
		return 1; /* call [disp32], call [reg+disp32] */
	if (at[-7] == 0xff && at[-6] == 0x94)
		return 1; /* call [index+disp32] */
	return 0;
}

/* "; stack: " and the possible return addresses found on a stack from
   its pointer to its top (the words between are read only when the
   pointer is inside the bounds given), nearest the pointer first;
   nothing when none is found */
static char *port_callers(char *at, const unsigned long *stack, unsigned long stack_low, unsigned long stack_high)
{
	unsigned long code_start, code_end;
	int found = 0;
	port_code_span(&code_start, &code_end);
	if ((unsigned long)stack < stack_low || (unsigned long)stack >= stack_high)
		return at;
	for (; found < PORT_REPORT_CALLERS && (unsigned long)(stack + 1) <= stack_high; stack++)
	{
		if (!port_follows_call(*stack, code_start, code_end))
			continue;
		at = port_text(at, found ? " " : "; stack: ");
		at = port_hex(at, *stack);
		found++;
	}
	return at;
}

/* ---- the threads' places ---- */

/* the thread that crashed, for its line in the list: its id, its
   instruction and stack pointers as the exception left them, and its
   stack's committed part */
struct port_thread_context
{
	unsigned long id, eip, esp, stack_low, stack_top;
};

/* 1 while the list is taken. Wait up to wait_ms sleeps of a millisecond
   each; 1 when the list is the caller's to write. A crash or the time
   limit goes ahead even if the wait runs out */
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

/* how long the threads' places may take before the process ends without
   them (a few milliseconds a thread is the usual) */
#define PORT_PLACES_SECONDS 10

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

/* the fallback's thread (left out of the places, as the time limit's own
   is), and whether the places are done */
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

/* where the main thread is: held still for the moment its registers and
   its callers are read (memory reads only: it may hold any lock), then
   let go before the line is written */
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

/* Only read memory while a thread is suspended. It may hold any lock,
   including the heap's and standard error's. */
static unsigned long port_copy_stack_words(const struct port_thread_context *place, unsigned long *words)
{
	unsigned long at = place->esp, count = 0;
	if (at >= place->stack_low && at < place->stack_top && !(at & 3))
		for (; count < port_place_words && at + 4 <= place->stack_top; at += 4)
			words[count++] = *(const unsigned long *)at;
	return count;
}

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
			at = port_text(at, " none (the stack pointer is outside the thread's stack)");
		for (i = 0; i < got; i++)
		{
			*at++ = ' ';
			at = port_hex(at, words[i]);
		}
	}
	return at;
}

/* The faulting thread waits in the crash filter. Use its saved exception
   context. For other threads read the stack bounds before suspending them
   and resume each thread before formatting its line. */
static void port_thread_place(unsigned long id, const struct port_thread_context *crashed)
{
	static unsigned long words[PORT_PLACE_WORDS_MOST];
	static char text[PORT_PLACE_WORDS_MOST * 11 + 400];
	struct port_thread_context place = {0};
	unsigned long got = 0;
	char *at = text;
	int read = 0;
	at = port_text(at, "port windows: thread ");
	at = port_hex(at, id);
	if (id == port_main_thread_id)
		at = port_text(at, " (the main thread)");
	if (crashed)
	{
		place = *crashed;
		got = port_copy_stack_words(&place, words);
		read = 1;
	}
	else
	{
		/* THREAD_BASIC_INFORMATION gives the information block, with the stack
		   base and limit at offsets 4 and 8. */
		static struct port_registers registers __attribute__((aligned(16)));
		unsigned long basic[7];
		void *thread = OpenThread(0x0000004aul, 0, id);
		if (!thread)
		{
			at = port_text(at, " could not be opened (it may have ended)\n");
			*at = 0;
			port_say(text);
			return;
		}
		if (NtQueryInformationThread(thread, 0, basic, sizeof(basic), 0) == 0 && basic[1])
		{
			place.stack_top = ((const unsigned long *)basic[1])[1];
			place.stack_low = ((const unsigned long *)basic[1])[2];
		}
		if (SuspendThread(thread) != 0xfffffffful)
		{
			registers.parts = PORT_REGISTERS_CONTROL;
			if (GetThreadContext(thread, &registers))
			{
				read = 1;
				place.eip = registers.eip;
				place.esp = registers.esp;
				got = port_copy_stack_words(&place, words);
			}
			ResumeThread(thread);
			if (!read)
				at = port_text(at, " at an unknown place (its registers could not be read)");
		}
		else
			at = port_text(at, " at an unknown place (it could not be held still)");
		NtClose(thread);
	}
	if (read)
		at = port_format_thread_place(at, &place, words, got);
	at = port_text(at, "\n");
	*at = 0;
	port_say(text);
}

/* Reports where the process's threads are at a crash, at the time limit or on request.
   Takes a snapshot of the system's thread list before suspending any thread because the snapshot takes
   the heap's lock. Selects up to PORT_PLACE_THREADS threads of this process, excluding the calling thread.
   A line before the list gives the thread count and one after it gives the number of lines written.

   At a crash, adds the faulting thread first, with the registers saved by the exception.
   At the time limit (CRASHED null and REQUEST zero), also omits the sleeping fallback thread.
   A nonzero REQUEST identifies the request whose thread writes the report. */
static void port_threads_places(const struct port_thread_context *crashed, unsigned long request)
{
	static unsigned long ids[PORT_PLACE_THREADS];
	/* THREADENTRY32: its size, a count, the thread's id, its process's
	   id, two priorities and flags */
	unsigned long entry[7], process, me = port_thread_id(), count = 0, i;
	unsigned long fallback = __atomic_load_n(&port_fallback_thread_id, __ATOMIC_SEQ_CST);
	char text[360], *at = text;
	void *snapshot;
	__asm__ volatile("movl %%fs:0x20, %0" : "=r"(process));
	snapshot = CreateToolhelp32Snapshot(0x4ul, 0);
	if (snapshot == (void *)-1)
	{
		port_say("port windows: the threads' places: the system's list of threads could not be read\n");
		return;
	}
	entry[0] = sizeof(entry);
	if (Thread32First(snapshot, entry))
		do
		{
			if (entry[3] == process && entry[2] != me && (crashed ? entry[2] != crashed->id : entry[2] != fallback) &&
				count < PORT_PLACE_THREADS)
				ids[count++] = entry[2];
			entry[0] = sizeof(entry);
		} while (Thread32Next(snapshot, entry));
	NtClose(snapshot);
	if (request)
	{
		at = port_text(at, "port windows: the threads at request ");
		at = port_decimal(at, request);
		at = port_text(at, ": ");
	}
	else
		at = port_text(at, crashed ? "port windows: the threads at the crash: " :
			"port windows: the threads at the time limit: ");
	at = port_decimal(at, count + (crashed ? 1 : 0));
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
		port_thread_place(ids[i], 0);
	at = text;
	at = port_text(at, "port windows: the threads' places end (lines written: ");
	at = port_decimal(at, count + (crashed ? 1 : 0));
	at = port_text(at, ")\n");
	*at = 0;
	port_say(text);
}

#endif
