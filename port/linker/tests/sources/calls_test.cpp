/* This program tests stand-ins for missing functions, fault handling and sampling
   (../faults.py, ../samples.py). Start at port_test_main to see how it selects a test.
   With no arguments it calls a missing function of each kind the game uses. It checks
   the stack pointer around the first call of each kind to catch a stand-in that
   removes too many or too few bytes. It then calls port_test_c again so check_calls
   in faults.py can verify that the stand-in reports only its first call.

   Other modes trigger faults, read missing globals or run until the time limit.
   In "deep" mode, port_test_scripts sets up a script thread and three scripts.
   The sampler reads them, the call chain and the globals set up for --watch.

   faults.py sets two macros. PORT_TEST_SAME_STATUS is the exit status for two classes'
   functions linked as one. PORT_TEST_FLOAT_RESULT is 1 if the objects have Microsoft
   names. Only those say that port_test_cpp_float returns a float, so only then must its
   stand-in give 0.0.

   Build without optimization. Otherwise the compiler can reuse the space for one
   call's arguments for the next call. */
struct port_test_class
{
	long member(long a, long b, long c);
	long __stdcall std_member(long a, long b);
	long __fastcall fast_member(long a, long b);
};
extern "C" long __cdecl port_test_c(long a);
extern "C" long __stdcall port_test_std(long a, long b, long c);
extern "C" long __fastcall port_test_fast(long a, long b, long c, long d);
long __stdcall port_test_cpp_std(long a, float b, double c);
long __fastcall port_test_cpp_fast(long a, float b, long c, long d);
float port_test_cpp_float(long a, long b, long c);
long __fastcall port_test_wide(__int64 a, long b, long c);
long __stdcall port_test_small(bool a, short b, char c);
extern "C" long __stdcall port_test_make(long a, port_test_class **out, long c);
long __fastcall port_test_cpp_make(long a, long b, void **out);
long __fastcall port_test_reg_make(void **out, long b);
extern long port_test_global;
extern long port_test_array[];

struct port_test_left { long same(); };
struct port_test_right { long same(); };
long port_test_left::same() { return 2; }      /* the other is in faults.py's SECOND */

extern "C" int __cdecl snprintf(char *buffer, unsigned long size, const char *format, ...);
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" void __cdecl abort(void);
extern "C" int __cdecl usleep(unsigned long microseconds);

#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))
static volatile long port_test_spin_count;
static long *volatile port_test_null;      /* a pointer the program holds as zero */
static char port_test_bytes[64] __attribute__((aligned(16)));
/* globals of two alignments, after a byte: each keeps its object's in the image */
char port_test_byte = 1;
long port_test_aligned[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
long port_test_plain[3] = {5, 6, 7};

/* stops the program as the port's operator delete does for an address that its operator
   new did not return (port/compat/runtime/operators.h), with a shorter message */
static void __attribute__((noinline)) port_test_refuse(void *block)
{
	char message[192];
	int n = snprintf(message, sizeof(message), "port runtime: operator delete of 0x%08lX, called from 0x%08lX: "
	                 "operator new did not return this address. Stopping.\n",
	                 (unsigned long)block, (unsigned long)__builtin_return_address(0));
	write(2, message, (unsigned long)n);
	usleep(600000);                     /* the run's memory map is read meanwhile */
	abort();
}

/* the runtime's last line of a crash (port/runtime/fault_report_linux.h), which the report of a fault asks for at its end */
extern "C" void __cdecl port_fault_last_words(void) __asm__("port_fault_last_words");
extern "C" void __cdecl port_fault_last_words(void)
{
	write(2, "port test: last words\n", 22);
}

extern "C" int __cdecl port_test_main(int argc, char **argv) __asm__("main");

/* ---- what port/link.py reads from a running program (--sample, --script-body, --watch) ----

   The game's script runtime, laid out as its headers have it (include/scripts/hs_scheduler.h,
   include/base/data_array.h, include/main/globals.h, include/scripts/hs.h). The places in bytes:
   - a pool of records: a record's size at 0x24, the high-water index at 0x38, the records
     at 0x44;
   - a script's thread, 0x418 bytes: salt 0, script 4, the tick it sleeps until 8, top
     frame 0x10, bottom frame 0x18; a frame: next 0, node 4;
   - a node, 0x14 bytes: salt 0, function 2, flags 6, next 8, value 0x10. A call's value is
     its name's node, and the next of that is the first argument. */
struct port_test_pool
{
	char name[0x20];
	long maximum_count;
	long size;
	char unknown28[0x10];
	long high_water;
	char unknown3c[8];
	unsigned char *data;
	long bitmap;
};
struct port_test_time { char unknown00[8]; long game_time; };
struct port_test_function { short return_type; unsigned short flags; void (*evaluate)(void); };
static void __attribute__((noinline)) port_test_evaluate(void) { port_test_spin_count++; }
static port_test_function port_test_function_3 = {0, 0, port_test_evaluate};
port_test_function *g_hs_functions_table[4] = {0, 0, 0, &port_test_function_3};
static unsigned char port_test_threads[2 * 0x418];
static unsigned char port_test_nodes[22 * 0x14];
static port_test_pool port_test_thread_pool, port_test_node_pool;
static port_test_time port_test_clock;
port_test_pool *g_hs_threads = &port_test_thread_pool;
port_test_pool *g_hs_expression_nodes = &port_test_node_pool;
port_test_time *g_game_time_globals = &port_test_clock;
/* s_loaded_scenario holds the script count at 0x1b8 and the records at 0x1bc.
   Each 0x28-byte s_hs_script has its name at 0, type at 0x20, return type at 0x22
   and root node at 0x24. */
static unsigned char port_test_scenario[0x240];
static unsigned char port_test_script_block[3 * 0x28];
void *g_scenario = port_test_scenario;

/* for --watch: four records of three floats, a pointer to them, an index with a salt in
   its high half, the game's "none" as an index, and a double */
float port_test_places[12] = {1.5f, 2.5f, 3.5f, -4.25f, 5.0f, 6.75f, 0.125f, 8.0f, 9.5f, 10.0f, 11.0f, 12.0f};
float *port_test_places_at = port_test_places;
long port_test_place_index = 0x56780001;
long port_test_none_index = -1;
double port_test_double = 2.25;

/* Flags of s_hs_expression_node. A global reference is also a value. */
enum { node_function_call = 0, node_value = 1, node_script_call = 2, node_global = 4 };

/* Write one node. Its salt is 0x70 plus its index. A script's root node has the salt in
   its high half and the index in its low half, so node 2 is 0x00720002 there. */
static void port_test_node(int index, short index_or_type, unsigned char flags, long next, long value)
{
	unsigned char *n = port_test_nodes + index * 0x14;
	*(short *)n = (short)(0x70 + index);
	*(short *)(n + 2) = index_or_type;
	n[6] = flags;
	*(long *)(n + 8) = next;
	*(long *)(n + 0x10) = value;
}
/* Set up a sleeping script thread and three scripts for the sampler.
   The thread occupies the second record. It names script 5, which is outside
   the scenario's three scripts. The sampler must report the thread but find
   no script body for 5.
   Game time is 40 and the thread sleeps until tick 100. Its only frame points
   to node 2. This starts six nested calls to function 3. Each call takes the
   next call as its only argument. The last takes the value 7. The node before
   each call holds its name. */
static void port_test_scripts(void)
{
	port_test_thread_pool.size = 0x418;
	port_test_thread_pool.high_water = 2;
	port_test_thread_pool.data = port_test_threads;
	port_test_node_pool.size = 0x14;
	port_test_node_pool.high_water = 22;
	port_test_node_pool.data = port_test_nodes;
	port_test_clock.game_time = 40;
	unsigned char *t = port_test_threads + 0x418;
	*(short *)t = 0x1234;
	*(long *)(t + 4) = 5;
	*(long *)(t + 8) = 100;
	*(unsigned char **)(t + 0x10) = t + 0x18;
	*(long *)(t + 0x1c) = 2;
	for (int level = 0; level < 6; level++)
	{
		port_test_node(2 + 2 * level, 3, node_function_call, -1, 1 + 2 * level); /* a call; its name node */
		port_test_node(1 + 2 * level, 3, node_value, level < 5 ? 4 + 2 * level : 13, 0); /* the name; the argument */
	}
	port_test_node(13, 0, node_value, -1, 7);     /* a value, the last argument */
	/* the three scripts, each of which returns void (type 4, include/scripts/hs.h):
	   0 is the calls from node 2; 1 is a call of function 3
	   (its name node 15) with a real 0.5 (type 6), a boolean true (5), a short -2
	   (7), the global 0x8003 and a call of script 0 (its name node 21); 2 has no
	   root node */
	port_test_node(14, 3, node_function_call, -1, 15);
	port_test_node(15, 3, node_value, 16, 0);
	port_test_node(16, 6, node_value, 17, 0x3f000000);
	port_test_node(17, 5, node_value, 18, 1);
	port_test_node(18, 7, node_value, 19, 0xfffe);
	port_test_node(19, 0, node_value | node_global, 20, 0x8003);
	port_test_node(20, 0, node_script_call, -1, 21);
	port_test_node(21, 0, node_value, -1, 0);
	*(long *)(port_test_scenario + 0x1b8) = 3;
	*(unsigned char **)(port_test_scenario + 0x1bc) = port_test_script_block;
	static const long roots[3] = {0x00720002, 0x007e000e, -1};
	for (int i = 0; i < 3; i++)
	{
		unsigned char *script = port_test_script_block + i * 0x28;
		*(short *)(script + 0x20) = (short)i;
		*(short *)(script + 0x22) = 4;
		*(long *)(script + 0x24) = roots[i];
	}
	/* script 1's name (s_hs_script::name); the others' are empty */
	static const char name[] = "port_test_one";
	for (int i = 0; i < (int)sizeof(name); i++)
		port_test_script_block[0x28 + i] = (unsigned char)name[i];
}

/* ---- what the program does with an argument ---- */

/* three frames deep, and still going at the time limit (--sample) */
static void __attribute__((noinline)) port_test_deep_b(int n)
{
	for (;;)
		port_test_spin_count += n;
}
static int __attribute__((noinline)) port_test_deep_a(int n)
{
	port_test_deep_b(n + 1);
	return n;
}

/* a write through a null pointer under a function whose frame is larger than the part of
   the stack in the report: the callers come from the chain of frame pointers */
static int __attribute__((noinline)) port_test_chain_inner(int n)
{
	port_test_null[5] = n;
	return n;
}
static int __attribute__((noinline)) port_test_chain_outer(int n)
{
	volatile char block[0x800];     /* under a page: no stack probe is called */
	block[0] = (char)n;
	block[sizeof(block) - 1] = (char)n;
	return port_test_chain_inner(n) + block[0];
}

/* a stack overflow: the main thread's stack is limited to 1 MB and gets a stack for
   signals, as the runtime gives each thread one (none with "plain"). Then a function with
   1,000 bytes of local storage calls itself until the stack is used up */
struct port_test_alt_stack
{
	void *base;
	int flags;
	unsigned long size;
};
struct port_test_limit
{
	unsigned long now, most;
};
extern "C" int __cdecl sigaltstack(const port_test_alt_stack *stack, port_test_alt_stack *old);
enum { port_test_limit_stack = 3 };     /* RLIMIT_STACK */
extern "C" int __cdecl getrlimit(int resource, port_test_limit *limit);
extern "C" int __cdecl setrlimit(int resource, const port_test_limit *limit);
static char port_test_alt[0x10000];
volatile char *port_test_frame_seen;
static int __attribute__((noinline)) port_test_overflow(int n)
{
	volatile char frame[1000];
	frame[0] = (char)n;
	port_test_frame_seen = frame;
	return port_test_overflow(n + 1) + frame[0];
}
static int __attribute__((noinline)) port_test_overflow_start(int plain)
{
	port_test_limit limit;
	if (getrlimit(port_test_limit_stack, &limit) == 0 && limit.now > 0x100000)
	{
		limit.now = 0x100000;
		setrlimit(port_test_limit_stack, &limit);
	}
	if (!plain)
	{
		port_test_alt_stack alt = { port_test_alt, 0, sizeof(port_test_alt) };
		sigaltstack(&alt, 0);
	}
	return port_test_overflow(1);
}

/* what port_test_calls does */
enum
{
	does_calls,             /* the calls of what nobody has written */
	does_missing_global,    /* reads a global that nobody defines */
	does_spin,              /* goes on until the time limit */
	does_null_write,
	does_wait,              /* waits in a system call until the time limit */
	does_unreachable,       /* the compiler's trap for a place that is never reached */
	does_misaligned_store,
	does_refused_release,   /* imitates the runtime's refusal to release an address */
	does_deep,              /* goes on until the time limit, three frames deeper */
	does_chain              /* writes through a null pointer under a large frame */
};

/* Run the test selected by what. In does_calls mode, return a mask with one bit set
   for each call that moves the stack pointer or fails the float result check.
   does_missing_global returns the sum of two reads. The other modes trigger a fault,
   stop the program or keep it running until the time limit. */
static int __attribute__((noinline)) port_test_calls(int what)
{
	int bad = 0;
	long before, after;
	port_test_class object;
	if (what == does_spin)
		for (;;)
			port_test_spin_count++;
	if (what == does_wait)
		for (;;)
			__asm__ __volatile__("int $0x80" : : "a"(29));   /* the system call pause */
	if (what == does_deep)
		return port_test_deep_a(what);
	if (what == does_chain)
		return port_test_chain_outer(what);
	if (what == does_null_write)
	{
		port_test_null[5] = 7;          /* a write 0x14 bytes past a null pointer */
		return 0;
	}
	if (what == does_unreachable)
		__asm__ __volatile__("ud2");
	if (what == does_refused_release)
	{
		port_test_refuse(port_test_bytes + 16);
		return 0;
	}
	if (what == does_misaligned_store)
	{
		/* an aligned SSE store 4 bytes past a 16-byte boundary */
		__asm__ __volatile__("xorps %%xmm0, %%xmm0\n\tmovaps %%xmm0, (%0)" : : "r"(port_test_bytes + 4) : "memory");
		return 0;
	}
	if (what != does_calls)
		return (int)(port_test_global + port_test_array[5]);

#define PORT_TEST_STACK_CALL(bit, call) \
	do { \
		PORT_TEST_SP(before); \
		call; \
		PORT_TEST_SP(after); \
		bad |= (before != after) << (bit); \
	} while (0)
	PORT_TEST_STACK_CALL(0, port_test_c(1));
	PORT_TEST_STACK_CALL(1, port_test_std(1, 2, 3));
	PORT_TEST_STACK_CALL(2, port_test_fast(1, 2, 3, 4));
	PORT_TEST_STACK_CALL(3, port_test_cpp_std(1, 2.0f, 3.0));
	PORT_TEST_STACK_CALL(4, port_test_cpp_fast(1, 2.0f, 3, 4));
	PORT_TEST_SP(before);
	float f = port_test_cpp_float(1, 2, 3);
	PORT_TEST_SP(after);
	bad |= (before != after || (PORT_TEST_FLOAT_RESULT && f != 0.0f)) << 5;
	PORT_TEST_STACK_CALL(6, object.member(1, 2, 3));
	PORT_TEST_STACK_CALL(7, object.std_member(1, 2));
	PORT_TEST_STACK_CALL(8, object.fast_member(1, 2));
	PORT_TEST_STACK_CALL(9, port_test_wide(1, 2, 3));
	PORT_TEST_STACK_CALL(10, port_test_small(true, 2, 3));
	void *made = 0;
	PORT_TEST_STACK_CALL(11, port_test_make(1, (port_test_class **)&made, 3));
	PORT_TEST_STACK_CALL(12, port_test_cpp_make(1, 2, &made));
	PORT_TEST_STACK_CALL(13, port_test_reg_make(&made, 2));
#undef PORT_TEST_STACK_CALL
	port_test_c(2);
	return bad;
}

/* Select a test by the first letter of the first argument. faults.py and samples.py
   pass the whole word. For any other word, the argument count selects the test.
   faults.py passes "fault" to read the missing globals, "fault spin" to go on until the
   time limit, "fault null write" to write past a null pointer and "fault wait in a call"
   to wait in a system call until the time limit.
   First return PORT_TEST_SAME_STATUS if the two classes' same methods do not give
   their separate results. With no arguments, then return the number of the first
   call that fails the stack or float check, or 0 if all pass. */
extern "C" int __cdecl port_test_main(int argc, char **argv)
{
	port_test_left left;
	port_test_right right;
	if (left.same() != 2 || right.same() != 3)
		return PORT_TEST_SAME_STATUS;    /* the two functions became one */
	if (argc > 1 && argv[1][0] == 'u')      /* "unreachable" */
		return port_test_calls(does_unreachable);
	if (argc > 1 && argv[1][0] == 'a')      /* "aligned" */
		return port_test_calls(does_misaligned_store);
	if (argc > 1 && argv[1][0] == 'r')      /* "refuse" */
		return port_test_calls(does_refused_release);
	if (argc > 1 && argv[1][0] == 'd')      /* "deep" */
	{
		port_test_scripts();
		return port_test_calls(does_deep);
	}
	if (argc > 1 && argv[1][0] == 'c')      /* "chain" */
		return port_test_calls(does_chain);
	if (argc > 1 && argv[1][0] == 'o')
		return port_test_overflow_start(argc > 2);  /* "overflow", or "overflow plain" */
	int bad = port_test_calls(argc > 4 ? does_wait : argc > 3 ? does_null_write : argc > 2 ? does_spin :
		argc > 1 ? does_missing_global : does_calls);
	if (argc > 1)
		return 0;
	for (int i = 0; i < 16; i++)
		if (bad & (1 << i))
			return i + 1;
	return 0;
}
