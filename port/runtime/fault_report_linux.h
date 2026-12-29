/* port/runtime/fault_report_linux.h: part of sse_fixup.c: writes a one-line
   report of a crash or stack overflow on Linux. Start at port_fault_crash.
   It also reports where a thread is when the game stops showing new pictures.
   Start at port_fault_thread_place for that.

   port_fault_program, port_fault_put_callers and port_sse_read are in
   sse_fixup.c. port_fault_stack_ends and port_fault_thread_id are in
   fault_stack_linux.h, which sse_fixup.c includes before this file.

   For a fault on a missing or protected page, the handler in sse_fixup.c
   calls port_fault_overflow first. If it returns 0, the handler calls
   port_fault_crash. Other crashes go straight to port_fault_crash.

   Without any fault handler the kernel ends the process and writes nothing.
   A terminal says one word, and a player who starts the game from the file
   manager sees the window disappear. The line says what happened and lists the callers it finds.
   It gives the access for a page fault and skips the instruction for SIGABRT.
   For an instruction in a library it gives the library and the distance from
   its start. For a crash in a library or a call to where there is no code,
   it tries to find the place that made the call. The PC check knows a crash by this line.

   The handler that comes next may write many lines after it (the one in
   port/linker/missing_code.s gives the registers and the stack). It calls port_fault_last_words then, so that
   the end of the log has words too. */
#ifndef PORT_FAULT_REPORT_LINUX_H
#define PORT_FAULT_REPORT_LINUX_H

/* the signals of a crash, with their words. The first is also the one that an
   unaligned instruction raises */
static const struct { int number; const char *words; } port_fault_signals[] = {
	{SIGSEGV, "a bad address"},
	{SIGBUS, "a bus error"},
	{SIGILL, "an instruction the processor does not have"},
	{SIGFPE, "an arithmetic fault"},
	{SIGABRT, "it stopped itself"},
};
#define PORT_FAULT_SIGNALS ((int)(sizeof(port_fault_signals) / sizeof(port_fault_signals[0])))

#define PORT_FAULT_REACH 0x10000u /* how far beyond a stack's bottom (or a stack
                                     pointer) a fault is still its overflow */
#define PORT_FAULT_REPORTS 4      /* the overflow lines a process writes at most */

static volatile unsigned long port_fault_reports;

/* Return 1 if startup found make-report.sh beside the program.
   A test can link without player.c. This weak declaration then resolves
   to NULL, so port_fault_put_help checks the pointer before calling it. */
int port_player_has_report(void) __attribute__((weak));
/* Say which file to send for help, if what makes it is beside the program. */
static void port_fault_put_help(struct port_fault_line *line)
{
	if (port_player_has_report && port_player_has_report())
		port_fault_put(line, ". For help send report.txt, which make-report.sh beside the program makes");
}

/* How the line in words of this run's crash begins, after "port runtime: ". NULL if there is none. */
static const char *port_fault_said;

/* ---- a stack overflow ---- */

/* Write the line of a stack overflow: the thread, the instruction, the address,
   the stack pointer, the thread's stack from low to high (high 0: not known) and
   the callers. */
static void port_fault_say_overflow(const greg_t *r, uint32_t address, int thread, uint32_t low, uint32_t high)
{
	struct port_fault_line line = {{0}, 0};
	port_fault_said = "stack overflow";
	port_fault_put(&line, "port runtime: stack overflow on thread ");
	port_fault_put_number(&line, (unsigned long)thread);
	port_fault_put(&line, thread == (int)getpid() ? " (the main thread): at " : " (not the main thread): at ");
	port_fault_put_hex(&line, (uint32_t)r[REG_EIP]);
	port_fault_put(&line, ", address ");
	port_fault_put_hex(&line, address);
	port_fault_put(&line, ", stack pointer ");
	port_fault_put_hex(&line, (uint32_t)r[REG_ESP]);
	if (high)
	{
		port_fault_put(&line, "; the thread's stack ");
		port_fault_put_hex(&line, low);
		port_fault_put(&line, " to ");
		port_fault_put_hex(&line, high);
		port_fault_put(&line, " (");
		port_fault_put_number(&line, (high - low) / 1024);
		port_fault_put(&line, " KB), the address ");
		port_fault_put_number(&line, address < low ? low - address : address - low);
		port_fault_put(&line, address < low ? " bytes below its bottom" : " bytes above its bottom");
	}
	else
		port_fault_put(&line, "; the thread's stack not kept (no port_host_fault_stack on it)");
	port_fault_put_callers(&line, 0, (uint32_t)r[REG_EBP]);
	port_fault_put_help(&line);
	port_fault_write(&line);
}

/* Return 1 if a fault for a page that is not there, or that may not be used so,
   is a stack overflow, and write its line. Only the first PORT_FAULT_REPORTS of a
   process get one.

   Where the thread's stack is known the address lies below its top and not too
   far below its bottom. The stack pointer says less there: a function with a
   large frame touches it page by page, far below the pointer. Elsewhere the
   address lies near the stack pointer. */
static int port_fault_overflow(const siginfo_t *information, const ucontext_t *state)
{
	const greg_t *r = state->uc_mcontext.gregs;
	const uint32_t address = (uint32_t)(uintptr_t)information->si_addr, pointer = (uint32_t)r[REG_ESP];
	const int thread = port_fault_thread_id();
	uint32_t low, high;
	int overflow;
	if (port_fault_stack_ends(thread, &low, &high))
		overflow = address >= low - PORT_FAULT_REACH && address < high;
	else
	{
		low = high = 0;
		overflow = address >= pointer - PORT_FAULT_REACH && address < pointer + PORT_FAULT_REACH;
	}
	if (overflow && __sync_add_and_fetch(&port_fault_reports, 1) <= PORT_FAULT_REPORTS)
		port_fault_say_overflow(r, address, thread, low, high);
	return overflow;
}

/* ---- an address in words ---- */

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

/* one line of the kernel's list of the process's mappings: "from-to rights offset
   device number file". Of the file's path only the name is kept */
struct port_fault_mapping
{
	char text[256];
	unsigned int length;
	unsigned int name; /* where the file's name begins; 0: no file */
};

/* Take in the next letter of such a line. */
static void port_fault_mapping_put(struct port_fault_mapping *line, char letter)
{
	if (letter == '/')
	{
		/* the name begins anew at each folder's end */
		if (!line->name)
			line->name = line->length + 1;
		line->length = line->name;
	}
	else if (line->length < sizeof(line->text) - 1)
		line->text[line->length++] = letter;
}

/* Finds the file that is mapped at the address AT. Returns 1 with the file's
   name, without its folder, in name, and in *start the address where the run of
   mappings of that name begins. Returns 0 if no file is mapped there. The list
   is read a piece at a time, with nothing of the C library's that could wait for
   a lock the crashed thread holds. */
static int port_fault_file(uint32_t at, char *name, size_t size, uint32_t *start)
{
	struct port_fault_mapping line = {{0}, 0, 0};
	char piece[512];
	int found = 0, maps = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
	ssize_t n, i;
	name[0] = 0;
	*start = 0;
	while (!found && maps >= 0 && (n = read(maps, piece, sizeof(piece))) > 0)
		for (i = 0; i < n && !found; i++)
		{
			if (piece[i] != '\n')
			{
				port_fault_mapping_put(&line, piece[i]);
				continue;
			}
			line.text[line.length] = 0;
			if (line.name)
			{
				const char *word = line.text, *file = line.text + line.name;
				const uint32_t from = port_fault_hex(&word);
				uint32_t to;
				word++; /* (the - between the two) */
				to = port_fault_hex(&word);
				if (strncmp(name, file, size - 1) != 0)
				{
					/* another file than the last mapping's */
					strncpy(name, file, size - 1);
					name[size - 1] = 0;
					*start = from;
				}
				found = at >= from && at < to;
			}
			line.length = line.name = 0;
		}
	if (maps >= 0)
		close(maps);
	return found;
}

/* whether an address is in the program's own code */
static int port_fault_own(uint32_t at)
{
	const struct port_program_code program = port_fault_program();
	return at >= program.start && at < program.end;
}

/* code_memory.c's (host_memory.h); a weak name, null in a program without it */
const char *PORT_HOST_CALL port_host_code_memory_name(const void *address, size_t *offset) __attribute__((weak));

/* Append AT, an address in code, to the line. If it is outside the program's
   own code, append where it lies too: the name of its library, or of the
   block that the port wrote it into, and the distance from that one's start.
   If neither is found, append "in no file". */
static void port_fault_put_place(struct port_fault_line *line, uint32_t at)
{
	char name[64];
	const char *block;
	uint32_t start;
	size_t offset = 0;
	port_fault_put_hex(line, at);
	if (port_fault_own(at))
		return;
	block = port_host_code_memory_name ? port_host_code_memory_name((const void *)at, &offset) : NULL;
	if (block)
	{
		port_fault_put(line, " in the written code \"");
		port_fault_put(line, block);
		port_fault_put(line, "\" + ");
		port_fault_put_hex(line, (uint32_t)offset);
		return;
	}
	if (!port_fault_file(at, name, sizeof(name), &start))
	{
		port_fault_put(line, " in no file");
		return;
	}
	port_fault_put(line, " in ");
	port_fault_put(line, name);
	port_fault_put(line, " + ");
	port_fault_put_hex(line, at - start);
}

/* Append the callers to the report. If AT lies outside the program's own
   code, first look on the stack for a return address from a call into a
   library. Append that address if found. */
static void port_fault_put_called_from(struct port_fault_line *line, uint32_t at, uint32_t stack, uint32_t frame)
{
	const struct port_program_code program = port_fault_program();
	const uint32_t caller = port_fault_own(at) ? 0 : port_library_caller(&program, stack, frame);
	if (caller)
	{
		port_fault_put(line, ", called from ");
		port_fault_put_hex(line, caller);
	}
	port_fault_put_callers(line, stack, frame);
}

/* ---- a game that shows no new picture ---- */

/* Write where the calling thread was when a signal interrupted it. */
void PORT_HOST_CALL port_fault_thread_place(const void *context)
{
	const greg_t *r = ((const ucontext_t *)context)->uc_mcontext.gregs;
	const int thread = port_fault_thread_id(), error = errno;
	struct port_fault_line line = {{0}, 0};
	port_fault_put(&line, "port runtime: at the standstill thread ");
	port_fault_put_number(&line, (unsigned long)thread);
	port_fault_put(&line, thread == (int)getpid() ? " (the main thread) was at " : " was at ");
	port_fault_put_place(&line, (uint32_t)r[REG_EIP]);
	port_fault_put_called_from(&line, (uint32_t)r[REG_EIP], (uint32_t)r[REG_ESP], (uint32_t)r[REG_EBP]);
	port_fault_write(&line);
	errno = error;
}

/* ---- a crash ---- */

/* Write one line that says in words what crashed and where. which is the signal's row in port_fault_signals. */
static void port_fault_crash(int which, const siginfo_t *information, const ucontext_t *state)
{
	enum { PAGE_FAULT_TRAP = 14, PAGE_WRITE = 2, PAGE_FETCH = 16 };
	const greg_t *r = state->uc_mcontext.gregs;
	const uint32_t at = (uint32_t)r[REG_EIP], address = (uint32_t)(uintptr_t)information->si_addr;
	const int aborted = port_fault_signals[which].number == SIGABRT;
	/* Without execute protection the processor omits PAGE_FETCH.
	   A fault at the instruction's own address still suggests a code fetch. */
	const int page_fault = r[REG_TRAPNO] == PAGE_FAULT_TRAP && information->si_code > 0;
	const int code_fetch = page_fault && (r[REG_ERR] & PAGE_FETCH || address == at);
	const uint32_t stack = (uint32_t)r[REG_ESP], frame = (uint32_t)r[REG_EBP];
	/* If a call landed where there is no code, its return address is
	   on top of the stack. The callee has no frame yet. */
	uint32_t caller = 0;
	const int caller_read = code_fetch && port_sse_read(stack, &caller, sizeof(caller));
	struct port_fault_line line = {{0}, 0};
	port_fault_said = "the game crashed";
	port_fault_put(&line, "port runtime: the game crashed: ");
	port_fault_put(&line, port_fault_signals[which].words);
	port_fault_put(&line, " (signal ");
	port_fault_put_number(&line, (unsigned long)port_fault_signals[which].number);
	port_fault_put(&line, ")");
	if (page_fault)
	{
		port_fault_put(&line, code_fetch ? ", a call to " :
			r[REG_ERR] & PAGE_WRITE ? ", a write to " : ", a read of ");
		port_fault_put_hex(&line, address);
	}
	/* (a program that stops itself does so in the kernel's own page, which
	   says nothing) */
	if (!aborted)
	{
		port_fault_put(&line, caller_read ? ", where there is no code, called from " : ", at ");
		port_fault_put_place(&line, caller_read ? caller : at);
	}
	if (caller_read)
		port_fault_put_callers(&line, stack, frame);
	else
		port_fault_put_called_from(&line, at, stack, frame);
	port_fault_put_help(&line);
	port_fault_write(&line);
}

/* Write a crash's last line, which says where to find its report.
   Name the file to send if the runtime finds a readable make-report.sh beside the program at startup.
   Write nothing if the runtime has reported no crash. */
void PORT_HOST_CALL port_fault_last_words(void)
{
	struct port_fault_line line = {{0}, 0};
	if (!port_fault_said)
		return;
	port_fault_put(&line, "port runtime: the game has ended at a fault. The line further up that begins \"port runtime: ");
	port_fault_put(&line, port_fault_said);
	port_fault_put(&line, "\" says at which");
	port_fault_put_help(&line);
	port_fault_write(&line);
}

#endif
