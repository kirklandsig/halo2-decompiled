/* Call a console or port function with arguments in chosen registers and stack slots.
   Recover if the call faults or runs past two timer ticks.
   Part of test.c. */

enum { ARGUMENTS = 16, VECTOR_REGISTERS = 8 };
enum { EAX, ECX, EDX, EBX, ESI, EDI, REGISTERS };

struct call
{
	void *at;
	unsigned registers[REGISTERS];
	float vectors[VECTOR_REGISTERS];
	int count;
	unsigned stack[ARGUMENTS];
	unsigned whole; /* result in eax */
	float vector;   /* result in xmm0 */
	double unit;    /* result on the x87 stack */
};

/* Call the function at call->at and save all three possible results.
   The byte offsets below follow struct call. Push the stack arguments in reverse
   order and load the registers before the call. On return, restore the x87
   control word 0x27f for 53-bit precision with all exceptions masked.
   After a fault or timeout, calls restores it instead. */
void __attribute__((naked, cdecl)) make_call(struct call *call)
{
	__asm__("push %ebp\n mov %esp, %ebp\n push %ebx\n push %esi\n push %edi\n"
		"mov 8(%ebp), %eax\n mov 60(%eax), %ecx\n"
		"1: test %ecx, %ecx\n jz 2f\n pushl 60(%eax,%ecx,4)\n dec %ecx\n jmp 1b\n"
		"2: mov (%eax), %ecx\n mov %ecx, called\n"
		"movss 28(%eax), %xmm0\n movss 32(%eax), %xmm1\n movss 36(%eax), %xmm2\n movss 40(%eax), %xmm3\n"
		"movss 44(%eax), %xmm4\n movss 48(%eax), %xmm5\n movss 52(%eax), %xmm6\n movss 56(%eax), %xmm7\n"
		"mov 8(%eax), %ecx\n mov 12(%eax), %edx\n mov 16(%eax), %ebx\n"
		"mov 20(%eax), %esi\n mov 24(%eax), %edi\n mov 4(%eax), %eax\n"
		"call *called\n"
		"mov 8(%ebp), %ecx\n mov %eax, 128(%ecx)\n movss %xmm0, 132(%ecx)\n fstpl 136(%ecx)\n fninit\n fldcw control\n"
		"lea -12(%ebp), %esp\n pop %edi\n pop %esi\n pop %ebx\n pop %ebp\n ret\n"
		".bss\n .p2align 2\n called: .long 0\n .text\n .data\n .globl control\n control: .word 0x27f\n .text\n");
}

static sigjmp_buf out_of_the_call;
static volatile sig_atomic_t call_state;
enum { IDLE, IN_CALL, ONE_TICK };
enum { WRITTEN_OVER = 3 };         /* exit status for a fault outside a call */
enum { CALL_TIMED_OUT = 0xffffffffu };
static volatile unsigned fault_at; /* fault address or CALL_TIMED_OUT */

static void faulted(int number, siginfo_t *about, void *state)
{
	(void)state;
	if (call_state == IDLE)
		_exit(WRITTEN_OVER);
	fault_at = (unsigned)about->si_addr;
	siglongjmp(out_of_the_call, number);
}

/* Stops a call that is still running at its second tick of the user CPU timer.
   test_one in test.c starts the timer, with a tick every 10 ms. */
static void looked_at_the_clock(int number)
{
	if (call_state == ONE_TICK)
	{
		fault_at = CALL_TIMED_OUT;
		siglongjmp(out_of_the_call, number);
	}
	if (call_state == IN_CALL)
		call_state = ONE_TICK;
}

/* Run the function described by call. Return 1 if it finishes normally.
   Return 0 on a fault or timeout. fault_at holds the fault address or the timeout marker. */
static int calls(struct call *call)
{
	if (sigsetjmp(out_of_the_call, 0))
	{
		call_state = IDLE;
		__asm__("fninit\n fldcw control");
		return 0;
	}
	call_state = IN_CALL;
	make_call(call);
	call_state = IDLE;
	return 1;
}

/* Install the fault and timer handlers on a separate stack. Return 0 if setup fails. */
static int catch_faults(void)
{
	static char room[65536];
	static int const signals[] = {SIGSEGV, SIGFPE, SIGILL, SIGBUS, SIGTRAP};
	const stack_t own = {room, 0, sizeof(room)};
	struct sigaction act = {0};
	unsigned i;
	if (sigaltstack(&own, NULL))
		return 0;
	act.sa_flags = SA_ONSTACK | SA_NODEFER | SA_SIGINFO;
	act.sa_sigaction = faulted;
	for (i = 0; i < sizeof(signals) / sizeof(signals[0]); i++)
		if (sigaction(signals[i], &act, NULL))
			return 0;
	act.sa_flags = SA_ONSTACK | SA_NODEFER;
	act.sa_handler = looked_at_the_clock;
	return !sigaction(SIGVTALRM, &act, NULL);
}
