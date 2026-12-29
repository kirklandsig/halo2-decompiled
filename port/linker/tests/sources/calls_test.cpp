/* This program tests stand-ins for missing functions, fault handling and sampling
   (../faults.py, ../samples.py). Start at port_test_main to see how it selects a test.
   With no arguments and returning stand-ins, it calls a missing function of each kind
   the game uses. It checks the stack pointer around the first call of each kind to catch
   a stand-in that removes too many or too few bytes. It then calls port_test_c again so
   check_calls in faults.py can verify that the stand-in reports only its first call.
   With stopping stand-ins, the first call to port_test_c ends the program.

   Other modes trigger faults, read missing globals or run until the time limit.
   In "deep" mode, port_test_scripts sets up a script thread and three scripts.
   The sampler reads them, the call chain and the globals set up for --watch.

   faults.py sets two macros. PORT_TEST_SAME_STATUS is the exit status for two classes'
   functions linked as one. PORT_TEST_FLOAT_RESULT is 1 if the objects have Microsoft
   names. Only those say that port_test_cpp_float returns a float, so only then must its
   stand-in give 0.0.

   Build without optimization. Otherwise the compiler can reuse the space for one
   call's arguments for the next call. */
#include "hs_scheduler.h"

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

   Use the game's records so the sampler has to find the fields in their real places.
   The evaluator gives function 3 a name for the report. It never runs. */
static void __stdcall port_test_evaluate(short, long, bool) { port_test_spin_count++; }
static s_hs_builtin_signature port_test_function_3 = {0, 0, port_test_evaluate};
s_hs_builtin_signature *g_hs_functions_table[4] = {0, 0, 0, &port_test_function_3};
static s_hs_thread port_test_threads[2];
static s_hs_expression_node port_test_nodes[22];
static s_record_pool port_test_thread_pool, port_test_node_pool;
s_record_pool *g_hs_threads = &port_test_thread_pool;
s_record_pool *g_hs_expression_nodes = &port_test_node_pool;

/* Only the fields the sampler reads from s_game_time_globals and s_loaded_scenario.
   Including globals.h here would also require GCC to parse Microsoft inline assembly. */
struct port_test_time { byte unknown00[8]; long game_time; };
struct port_test_scenario_view
{
	byte unknown00[0x1b8];
	long script_count;
	s_hs_script *scripts;
};
static port_test_time port_test_clock;
static port_test_scenario_view port_test_scenario;
port_test_time *g_game_time_globals = &port_test_clock;
port_test_scenario_view *g_scenario = &port_test_scenario;

/* for --watch: four records of three floats, a pointer to them, an index with a salt in
   its high half, the game's "none" as an index, and a double */
float port_test_places[12] = {1.5f, 2.5f, 3.5f, -4.25f, 5.0f, 6.75f, 0.125f, 8.0f, 9.5f, 10.0f, 11.0f, 12.0f};
float *port_test_places_at = port_test_places;
long port_test_place_index = 0x56780001;
long port_test_none_index = NONE;
double port_test_double = 2.25;

/* Give the sampler the size, extent and start of a pool's records. */
template<class Record, int Count>
static void port_test_set_pool(s_record_pool &pool, Record (&records)[Count])
{
	pool.size = sizeof(Record);
	pool.high_water_index = Count;
	pool.data = (byte *)records;
}

/* A global reference is also a value. Calls of built-in functions have no flags. */
enum
{
	node_function_call = 0,
	node_value = _hs_expression_node_flag_primitive,
	node_script_call = _hs_expression_node_flag_script_call,
	node_global = _hs_expression_node_flag_global_reference
};

/* Write one node. A call's value is the index of its name node, whose next node is the
   first argument. The function index, script index and constant type share one field.
   Its salt is 0x70 plus its index. A script's root node has the salt in
   its high half and the index in its low half, so node 2 is 0x00720002 there. */
static void port_test_node(int index, short index_or_type, byte flags, long next, long value)
{
	s_hs_expression_node &node = port_test_nodes[index];
	node.salt = (short)(0x70 + index);
	node.function_index = index_or_type;
	node.flags = flags;
	node.next_node_index = next;
	node.value = value;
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
	port_test_set_pool(port_test_thread_pool, port_test_threads);
	port_test_set_pool(port_test_node_pool, port_test_nodes);
	port_test_clock.game_time = 40;
	s_hs_thread &thread = port_test_threads[1];
	thread.salt = 0x1234;
	thread.script_index = 5;
	thread.sleep_until = 100;
	thread.frame = &thread.stack;
	thread.stack.expression_node_index = 2;

	enum { last_call = 12, last_argument = 13 };
	for (int call = 2; call <= last_call; call += 2)
	{
		int name = call - 1;
		int argument = call == last_call ? last_argument : call + 2;
		port_test_node(call, 3, node_function_call, NONE, name);
		port_test_node(name, 3, node_value, argument, 0);
	}
	port_test_node(last_argument, _hs_type_unparsed, node_value, NONE, 7);

	/* the three scripts, each of which returns void (type 4, include/scripts/hs.h):
	   0 is the calls from node 2; 1 is a call of function 3
	   (its name node 15) with a real 0.5 (type 6), a boolean true (5), a short -2
	   (7), the global 0x8003 and a call of script 0 (its name node 21); 2 has no
	   root node */
	port_test_node(14, 3, node_function_call, NONE, 15);
	port_test_node(15, 3, node_value, 16, 0);
	port_test_node(16, _hs_type_real, node_value, 17, 0x3f000000);
	port_test_node(17, _hs_type_boolean, node_value, 18, 1);
	port_test_node(18, _hs_type_short_integer, node_value, 19, 0xfffe);
	port_test_node(19, 0, node_value | node_global, 20, 0x8003);
	port_test_node(20, 0, node_script_call, NONE, 21);
	port_test_node(21, 0, node_value, NONE, 0);

	static s_hs_script scripts[] = {
		{"", _hs_script_startup, _hs_type_void, 0x00720002},
		{"port_test_one", _hs_script_dormant, _hs_type_void, 0x007e000e},
		{"", _hs_script_continuous, _hs_type_void, NONE}
	};
	port_test_scenario.script_count = NUMBEROF(scripts);
	port_test_scenario.scripts = scripts;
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
   pass "unreachable", "aligned", "refuse", "deep", "chain" or "overflow".
   For any other initial letter, the argument count selects the test.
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
	if (argc > 1)
	{
		switch (argv[1][0])
		{
		case 'u': return port_test_calls(does_unreachable);
		case 'a': return port_test_calls(does_misaligned_store);
		case 'r': return port_test_calls(does_refused_release);
		case 'd':
			port_test_scripts();
			return port_test_calls(does_deep);
		case 'c': return port_test_calls(does_chain);
		case 'o': return port_test_overflow_start(argc > 2);  /* "overflow", or "overflow plain" */
		}
		switch (argc)
		{
		case 2: port_test_calls(does_missing_global); break;
		case 3: port_test_calls(does_spin); break;
		case 4: port_test_calls(does_null_write); break;
		default: port_test_calls(does_wait); break;
		}
		return 0;
	}
	int bad = port_test_calls(does_calls);
	for (int i = 0; i < 16; i++)
		if (bad & (1 << i))
			return i + 1;
	return 0;
}
