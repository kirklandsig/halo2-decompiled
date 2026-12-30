/* port/checks/promises_test.cpp: for port/checks/test.py, promises of the game's kind (__assume), kept and broken.
   Built as a game file is, with port/checks/promises.c beside it. The program's exit status is 0 when every function
   went on after a broken promise as the port says it does; the test reads the reports besides. */

extern "C" int __cdecl printf(const char *format, ...);

static int asked;

static int test_ask(int value)
{
	asked++;
	return value;
}

int promise_pointer(const int *value)
{
	__assume(value != 0);
	return value ? *value : -1;
}

int promise_case(int kind)
{
	int result = 7;
	switch (kind)
	{
	case 0: result = 1; break;
	case 1: result = 2; break;
	default: __assume(0);
	}
	return result;
}

struct s_promise_test
{
	int count;
	int promise_member(int least) { __assume(count >= least); return count; }
};

/* A stand-in for the function by which the port's runtime reports an __assume(0) that is reached
   (port/compat/runtime/checks.h). test.py counts its lines */
extern "C" void __cdecl port_assume_reached(const char *, int, const char *function) __asm__("port_assume_reached");
extern "C" void __cdecl port_assume_reached(const char *, int, const char *function)
{
	printf("reached in %s\n", function);
}

extern "C" int __cdecl main(void) __asm__("main");
extern "C" int __cdecl main(void)
{
	static const int three = 3;
	s_promise_test test = {4};
	int wrong = 0;
	wrong += promise_pointer(&three) != 3;
	wrong += promise_case(0) != 1 || promise_case(1) != 2;
	wrong += test.promise_member(4) != 4;
	__assume(test_ask(1));
	printf("kept\n");
	/* each promise is broken three times: test.py wants one report of each, and three lines of port_assume_reached */
	for (int i = 0; i < 3; i++)
	{
		wrong += promise_pointer(0) != -1;
		wrong += promise_case(5) != 7;
		wrong += test.promise_member(5) != 4;
	}
	wrong += asked != 1; /* the macro names its expression more than once, and works it out once each time */
	return wrong;
}
