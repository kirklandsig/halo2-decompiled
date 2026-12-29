/* port/runtime/windows/start_crash.h: Reports crashes on Windows and reserves stack space for handling them.
   Start at port_crashed, the exception filter that start.c installs. The report gives the exception and its
   possible callers, each thread's location, the callers found by following stack frames, and a final line
   for the player.

   A separate thread lists the thread locations because the thread that crashes may hold any lock.
   After a stack overflow the report thread also writes the first line because the other thread has too
   little space left. See port_windows_stack_room for the stack guarantee and guard page set up in advance. */
#ifndef PORT_WINDOWS_START_CRASH_H
#define PORT_WINDOWS_START_CRASH_H

/* ---- the runtime's list of the memory written code runs in
   (port/runtime/code_memory.c; host_memory.h): a weak name too, null in an
   image without the runtime ---- */

const char *__cdecl port_host_code_memory_name(const void *address, unsigned int *offset) __attribute__((weak));

/* ---- the crash filter ---- */

/* EXCEPTION_RECORD: what happened. For an access violation the words tell what it did
   (0 read, 1 wrote, 8 ran) and at which address */
struct port_exception
{
	unsigned long code, flags;
	struct port_exception *before;
	unsigned long address; /* the instruction's */
	unsigned long word_count;
	unsigned long did, place;
	unsigned long more_words[13];
};
typedef char port_exception_size[sizeof(struct port_exception) == 80 &&
	__builtin_offsetof(struct port_exception, place) == 24 ? 1 : -1];

/* EXCEPTION_POINTERS: what the system gives the filter. The registers are start_places.h's */
struct port_crash
{
	struct port_exception *exception;
	struct port_registers *registers;
};

#define PORT_CRASH_STATUS 3
#define PORT_ACCESS_VIOLATION 0xc0000005ul

/* Returns true if the access violation looks like an attempt to run
   memory that holds no code. Windows reports 8 when it blocks execution.
   Without that protection, we infer the same cause if the address
   accessed is the address of the faulting instruction. */
static int port_crash_ran(const struct port_exception *exception)
{
	return exception->did == 8 || exception->place == exception->address;
}

/* the crash report's line, for the exception given and the faulting
   thread's stack: its lowest committed address and its top. The scan
   stays inside them, so a crash near the top of a stack, or with the
   stack pointer itself bad, does not fault again in here. A function of
   its own, so the filter's own frame stays small: after a stack overflow
   a fresh thread writes the line */
static __attribute__((noinline)) void port_crash_line(const struct port_crash *crash, unsigned long stack_limit,
	unsigned long stack_upper)
{
	const struct port_exception *exception = crash->exception;
	unsigned long *stack = (unsigned long *)crash->registers->esp;
	unsigned long base = (unsigned long)__ImageBase;
	char text[600], *at = text;
	at = port_text(at, "port windows: crash: exception ");
	at = port_hex(at, exception->code);
	at = port_text(at, " at ");
	at = port_hex(at, exception->address);
	at = port_text(at, " (image base ");
	at = port_hex(at, base);
	at = port_text(at, ")");
	if (exception->code == PORT_ACCESS_VIOLATION && exception->word_count >= 2)
	{
		at = port_text(at, port_crash_ran(exception) ? "; running " : exception->did ? "; writing " : "; reading ");
		at = port_hex(at, exception->place);
	}
	/* Possible return addresses, nearest the stack pointer first. */
	at = port_callers(at, stack, stack_limit, stack_upper);
	*at = 0;
	port_say(text);
	port_say("\n");
	/* an address in code the port's host code wrote while the program ran
	   is in no image, so a line of its own says whose code it is */
	if (port_host_code_memory_name)
	{
		unsigned int offset = 0;
		const char *name = port_host_code_memory_name((const void *)exception->address, &offset);
		if (name)
		{
			at = port_text(text, "port windows: the crash is in written code: ");
			at = port_hex(at, exception->address);
			at = port_text(at, " is byte ");
			at = port_hex(at, offset);
			at = port_text(at, " of the block \"");
			at = port_text(at, name);
			at = port_text(at, "\"\n");
			*at = 0;
			port_say(text);
		}
	}
}

/* Wait up to two seconds for a cut of the log to finish before writing the first crash line. */
static void port_log_crash(const struct port_crash *crash, unsigned long stack_limit, unsigned long stack_upper)
{
	port_log_ready();
	port_crash_line(crash, stack_limit, stack_upper);
}

/* A stack overflow adds five seconds to the wait for the report thread
   because it also writes the first crash line. One wait covers both
   that line and any list of threads. */
#define PORT_STACK_OVERFLOW 0xc00000fdul
#define PORT_OVERFLOW_SECONDS 5
/* the stack of the report's own thread, for the first line after a stack
   overflow and for the list of threads when requested */
#define PORT_REPORT_STACK 0x40000ul

/* Passes the exception, thread ID and stack bounds to the report thread.
   overflow tells it to write the first line because the faulting thread
   has too little stack space. places tells it to list the threads.
   The report thread sets said after writing the first line. It sets
   listed when it finishes trying to list the threads, even if it cannot
   read the system's thread list. */
struct port_crash_report
{
	const struct port_crash *crash;
	unsigned long thread, stack_limit, stack_upper;
	int overflow, places;
	volatile long said, listed;
};

/* the threads' places at a crash: the thread that crashed first, from
   the exception's registers */
static void port_crash_places(const struct port_crash_report *report)
{
	const struct port_registers *registers = report->crash->registers;
	struct port_thread_context crashed;
	crashed.id = report->thread;
	crashed.eip = registers->eip;
	crashed.esp = registers->esp;
	crashed.stack_low = report->stack_limit;
	crashed.stack_top = report->stack_upper;
	/* a request's list that is being written may finish (two seconds at most) */
	port_places_take(2000);
	port_threads_places(&crashed, 0);
}

/* what an exception means, for the report's last line */
static const struct { unsigned long code; const char *words; } port_crash_words[] = {
	{0xc0000006ul, "a file it reads could not be read (its disk, or its folder on a network, has gone)"},
	{PORT_STACK_OVERFLOW, "a thread's stack was full"},
	{0xc000001dul, "it met an instruction this processor does not have"},
	{0xc0000096ul, "it met an instruction no program may run"},
	{0xc0000094ul, "it divided a number by zero"},
	{0xc0000374ul, "its memory was damaged"},
	{0xe06d7363ul, "a library gave up with an error nobody took"},
	{0x80000003ul, "a library stopped it at a check of its own"},
};

/* Write whose code an address lies in: the program's own, a block that the
   port wrote while it ran, a library's (its name without its folder; a letter
   outside ASCII is a "?") or none. Neither query takes a lock: the crash may
   have come under any */
static char *port_text_whose(char *at, unsigned long address)
{
	/* what the memory query gives for information 2, the name of the file that the memory is mapped from: a
	   UNICODE_STRING with its text behind it */
	static struct { unsigned short length, most; unsigned short *text; unsigned short room[600]; } file;
	enum { PE_HEADER_OFFSET = 0x3c, PE_IMAGE_SIZE_OFFSET = 0x50 };
	const unsigned char *pe = (const unsigned char *)__ImageBase + *(const unsigned long *)(__ImageBase + PE_HEADER_OFFSET);
	unsigned long i, first = 0, letters, size = *(const unsigned long *)(pe + PE_IMAGE_SIZE_OFFSET);
	unsigned int offset = 0;
	const char *block;
	if (address - (unsigned long)__ImageBase < size)
		return port_text(at, "in the program itself");
	block = port_host_code_memory_name ? port_host_code_memory_name((const void *)address, &offset) : 0;
	if (block)
	{
		at = port_text(at, "in the written code \"");
		at = port_text(at, block);
		at = port_text(at, "\" + ");
		return port_hex(at, offset);
	}
	if (NtQueryVirtualMemory((void *)-1, (const void *)address, 2, &file, sizeof(file), 0) < 0 || !file.text)
		return port_text(at, "in no library");
	letters = file.length / 2u;
	for (i = 0; i < letters; i++)
		if (file.text[i] == '\\')
			first = i + 1;
	at = port_text(at, "in ");
	for (i = first; i < letters && i < first + 60; i++)
		*at++ = file.text[i] >= 0x20 && file.text[i] < 0x7f ? (char)file.text[i] : '?';
	return at;
}

/* the command file that makes report.txt, the one file a player sends to
   somebody who helps (port/runtime/pc_check.py puts the command file into
   the player's folder) */
#define PORT_REPORT_FILE "make-report.cmd"
/* whether that file is beside the program: looked for at the start, since
   the report of a crash asks the system for as little as it can */
static int port_report_there;

/* Finds the callers of a thread that is held still, or of the one that crashed: puts up to PORT_REPORT_FRAMES return
   addresses into CALLERS and returns how many. crash_frames.h follows the thread's stack frames. For a thread inside a
   library, port_library_caller looks for the program's call into that library. If it finds the return address, that one
   comes first.
   REGISTERS belong to that thread. STACK_LIMIT is the stack pointer for a thread held still and the lowest committed
   address for the thread that crashed. STACK_UPPER is the top of the stack, or zero if unknown. */
#define PORT_REPORT_FRAMES 32
static int port_thread_callers(const struct port_registers *registers, unsigned long stack_limit,
	unsigned long stack_upper, uint32_t callers[PORT_REPORT_FRAMES])
{
	const struct port_program_code *program = port_program();
	const uint32_t stack = registers->esp, frame = registers->ebp;
	int found = 0;
	port_walked_low = stack_limit;
	port_walked_high = stack_upper;
	if (registers->eip < program->start || registers->eip >= program->end)
	{
		callers[0] = port_library_caller(program, stack, frame);
		found = callers[0] != 0;
	}
	return found + port_crash_callers(program, stack, frame, callers + found, PORT_REPORT_FRAMES - found);
}

/* Write COUNT addresses, each after a space. Return the end of the text. */
static char *port_text_addresses(char *at, const uint32_t *addresses, int count)
{
	int i;
	for (i = 0; i < count; i++)
	{
		*at++ = ' ';
		at = port_hex(at, addresses[i]);
	}
	return at;
}

/* Write the callers of the thread that crashed on a line of their own.
   Without any caller there is no line. */
static void port_crash_frames(const struct port_registers *registers, unsigned long stack_limit,
	unsigned long stack_upper)
{
	char text[64 + PORT_REPORT_FRAMES * 11], *at = port_text(text, "port windows: the frames at the crash:");
	uint32_t callers[PORT_REPORT_FRAMES];
	const int found = port_thread_callers(registers, stack_limit, stack_upper, callers);
	at = port_text_addresses(at, callers, found);
	at = port_text(at, "\n");
	*at = 0;
	if (found)
		port_say(text);
}

/* Writes the end of the report, once: the callers' line (port_crash_frames),
   then the last line, which says in words what the crash was. The threads'
   places come after the crash's own line and are thousands of words, and
   whoever opens the log is told to look at its end; the launcher shows
   the last line to the player (launch_windows.c looks for its first words).
   That line ends with the file to send, where the program's folder has what
   makes it. STACK_LIMIT and STACK_UPPER as for port_crash_line */
static void port_crash_in_words(const struct port_crash *crash, unsigned long stack_limit, unsigned long stack_upper)
{
	static volatile long said;
	static char text[500];
	const struct port_exception *exception = crash->exception;
	const unsigned long stack = crash->registers->esp;
	char *at = text;
	const char *words = "a fault";
	size_t i;
	if (__atomic_exchange_n(&said, 1, __ATOMIC_SEQ_CST) != 0)
		return;
	port_crash_frames(crash->registers, stack_limit, stack_upper);
	for (i = 0; i < sizeof(port_crash_words) / sizeof(port_crash_words[0]); i++)
		if (port_crash_words[i].code == exception->code)
			words = port_crash_words[i].words;
	at = port_text(at, "port windows: the program crashed: ");
	if (exception->code == PORT_ACCESS_VIOLATION && exception->word_count >= 2)
	{
		const int ran = port_crash_ran(exception);
		at = port_text(at, ran ? "it ran memory that holds no code, at " : exception->did ?
			"it wrote to memory it does not have, at " : "it read memory it does not have, at ");
		at = port_hex(at, exception->place);
		if (ran && stack >= stack_limit && stack <= stack_upper - 4)
		{
			/* The top of the stack may hold the caller's return address. */
			const unsigned long caller = *(const unsigned long *)stack;
			at = port_text(at, ", called from ");
			at = port_hex(at, caller);
			at = port_text(at, " ");
			at = port_text_whose(at, caller);
		}
	}
	else
		at = port_text(at, words);
	at = port_text(at, "; ");
	at = port_text_whose(at, exception->address);
	at = port_text(at, ", exception ");
	at = port_hex(at, exception->code);
	at = port_text(at, " at ");
	at = port_hex(at, exception->address);
	at = port_text(at, " (the line \"port windows: crash:\" further up has its callers)");
	if (port_report_there)
		at = port_text(at, ". For help send report.txt, which " PORT_REPORT_FILE " beside the program makes");
	at = port_text(at, "\n");
	*at = 0;
	port_say(text);
}

/* Finishes the crash report and ends the process.
   After a stack overflow, this thread writes the first line and stops
   the motors because the faulting thread has too little stack space.
   If asked to list the threads, it stops the motors after the list too.
   A game thread may have started them again. It then writes the same
   final explanation as the filter does when it needs no list. */
static long __stdcall port_crash_report_thread(void *argument)
{
	struct port_crash_report *report = (struct port_crash_report *)argument;
	if (report->overflow)
	{
		port_log_crash(report->crash, report->stack_limit, report->stack_upper);
		__atomic_store_n(&report->said, 1, __ATOMIC_SEQ_CST);
		port_motors_off();
	}
	if (report->places)
	{
		port_crash_places(report);
		__atomic_store_n(&report->listed, 1, __ATOMIC_SEQ_CST);
		port_motors_off();
	}
	port_crash_in_words(report->crash, report->stack_limit, report->stack_upper);
	/* should a stream's lock be held, the thread that crashed ends the
	   process after its wait */
	_flushall();
	port_end_process(PORT_CRASH_STATUS);
}

/* the thread whose crash is being reported; 0 while none is */
static volatile unsigned long port_crash_thread;

/* Starts a thread to report a stack overflow, list the threads, or both.
   A stack overflow leaves little room on the faulting thread, so the
   report gets its own stack. The wait has a time limit in case the new
   thread cannot run or finish. If this function returns, the faulting
   thread takes over and ends the process. */
static void port_wait_for_crash_report(struct port_crash_report *report)
{
	int overflow = report->overflow;
	void *thread = 0;
	/* from now, in units of 100 ns */
	long long wait = -10000000ll * ((overflow ? PORT_OVERFLOW_SECONDS : 0) + (report->places ? PORT_PLACES_SECONDS : 0));
	/* (void *)-1: this process */
	if (RtlCreateUserThread((void *)-1, 0, 0, 0, PORT_REPORT_STACK, 0, port_crash_report_thread, report,
		&thread, 0) >= 0 && thread)
	{
		char text[160], *at = text;
		NtWaitForSingleObject(thread, 0, &wait);
		if (overflow)
			port_say("port windows: crash: the stack overflow's own thread did not end the program in time; the "
				"thread that overflowed ends it\n");
		else if (__atomic_load_n(&report->listed, __ATOMIC_SEQ_CST))
			/* The attempt to list the threads is over. The report thread
			   has yet to end the process. It may be flushing streams. */
			port_say("port windows: crash: the report's own thread did not end the program in time; the thread "
				"that crashed ends it\n");
		else
		{
			at = port_text(at, "port windows: the threads' places were not done in ");
			at = port_decimal(at, PORT_PLACES_SECONDS);
			at = port_text(at, " s; the process ends at once\n");
			*at = 0;
			port_say(text);
		}
	}
	else if (overflow)
		port_say("port windows: crash: no thread could be started for the stack overflow's report; the "
			"thread that overflowed writes it\n");
	else
		port_say("port windows: the threads' places: no thread could be started to write them\n");
}

/* Reports a crash and ends the process. The system calls this filter on the thread that crashed. It never returns.
   When another thread crashes during the report, it writes its own first line, unless its stack is full, and waits for
   the first report to end the program. */
static long __stdcall port_crashed(void *information)
{
	/* the faulting thread's stack (the filter runs on that thread): its
	   top and its lowest committed address, from the thread information
	   block (NT_TIB: StackBase at 4, StackLimit at 8) */
	unsigned long stack_upper, stack_limit, me = port_thread_id(), first = 0;
	const struct port_crash *crash = (const struct port_crash *)information;
	int overflow = crash->exception->code == PORT_STACK_OVERFLOW;
	struct port_crash_report report;
	__asm__ volatile("movl %%fs:4, %0" : "=r"(stack_upper));
	__asm__ volatile("movl %%fs:8, %0" : "=r"(stack_limit));
	if (!__atomic_compare_exchange_n(&port_crash_thread, &first, me, 0, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST))
	{
		if (first == me)
		{
			/* a fault in the report itself, on the thread that crashed
			   first: no more of it */
			port_say("port windows: crash: a second fault on the thread that crashed, while its report was "
				"written; the process ends at once\n");
			port_motors_off();
			port_end_process(PORT_CRASH_STATUS);
		}
		/* another thread crashed while the first one's report is being
		   written: its line (a stack overflow's has no room here), and
		   the first report ends the program */
		if (!overflow)
			port_log_crash(crash, stack_limit, stack_upper);
		for (;;)
			SleepEx(0xfffffffful, 0);
	}
	if (!overflow)
	{
		port_log_crash(crash, stack_limit, stack_upper);
		port_motors_off();
	}
	/* the run's last list of threads: this report's, unless the time
	   limit's has begun. port_places_owner goes from 0 (nobody) to 2 (a
	   crash's report) */
	first = 0;
	report.places = __atomic_compare_exchange_n(&port_places_owner, (long *)&first, 2, 0, __ATOMIC_SEQ_CST,
		__ATOMIC_SEQ_CST);
	if (!overflow && !report.places)
	{
		port_crash_in_words(crash, stack_limit, stack_upper);
		port_end_process(PORT_CRASH_STATUS);
	}
	report.crash = crash;
	report.thread = me;
	report.stack_limit = stack_limit;
	report.stack_upper = stack_upper;
	report.overflow = overflow;
	report.said = 0;
	report.listed = 0;
	port_wait_for_crash_report(&report);
	/* The report thread could not finish. Write directly without another wait. */
	if (overflow && !__atomic_load_n(&report.said, __ATOMIC_SEQ_CST))
		port_crash_line(crash, stack_limit, stack_upper);
	port_motors_off();
	port_crash_in_words(crash, stack_limit, stack_upper);
	port_end_process(PORT_CRASH_STATUS);
}

/* ---- room for a stack overflow's report ---- */

/* Reserve space for exception handling and starting the report thread
   only on stacks large enough to spare it. */
#define PORT_STACK_ROOM 0x4000ul
#define PORT_STACK_ROOM_LEAST 0x40000ul

/* a place in memory, as ntdll.dll's query (information 0) gives it */
struct port_memory_place
{
	char *base;
	char *reservation;
	unsigned long first_protection;
	unsigned long size;
	unsigned long state;
	unsigned long protection;
	unsigned long kind;
};

/* committed memory; no access; a guard page */
#define PORT_MEMORY_COMMITTED 0x1000ul
#define PORT_PAGE_NO_ACCESS 0x01ul
#define PORT_PAGE_GUARD 0x100ul

/* Asks Windows to reserve stack space for handling an overflow on the
   calling thread. Skip stacks smaller than PORT_STACK_ROOM_LEAST.
   If the page just above the reserved space is already committed and
   accessible, mark it as a guard page unless it already is one. */
void __cdecl port_windows_stack_room(void)
{
	struct port_memory_place place;
	unsigned long room = PORT_STACK_ROOM, top, old;
	char *bottom;
	__asm__ volatile("movl %%fs:4, %0" : "=r"(top));
	/* the stack's bottom: the start of the reservation this frame is in */
	if (NtQueryVirtualMemory((void *)-1, &place, 0, &place, sizeof(place), 0) < 0)
		return;
	bottom = place.reservation;
	if (top - (unsigned long)bottom < PORT_STACK_ROOM_LEAST || !SetThreadStackGuarantee(&room))
		return;
	if (NtQueryVirtualMemory((void *)-1, bottom + PORT_STACK_ROOM, 0, &place, sizeof(place), 0) < 0 ||
		place.state != PORT_MEMORY_COMMITTED || (place.protection & (PORT_PAGE_NO_ACCESS | PORT_PAGE_GUARD)))
		return;
	VirtualProtectEx(GetCurrentProcess(), bottom + PORT_STACK_ROOM, 0x1000, place.protection | PORT_PAGE_GUARD, &old);
}

#endif
