/* This is the game's main program for the thread stack tests in ThreadStacks
   (../endings.py). It checks the environment in this order.

   - PORT_TEST_EXIT_FAULT registers a function that crashes at exit and waits
     for the time limit. "null" writes through a null pointer. "deep" uses up
     the stack.
   - PORT_TEST_CENSUS starts threads that wait until the time limit. If
     PORT_TEST_LIBRARY_THREAD names a library, the census includes its thread.
   - Otherwise a thread uses up its stack. It comes from the library named by
     PORT_TEST_LIBRARY_THREAD or from threadstack_host_test.c if that is unset. */
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" int __cdecl atexit(void (__cdecl *function)(void));
extern "C" char *__cdecl getenv(const char *name);
extern "C" unsigned int __cdecl sleep(unsigned int seconds);
extern "C" void __cdecl port_test_thread_overflow(void);
extern "C" void __cdecl port_test_library_thread(const char *library);
extern "C" void __cdecl port_test_deep_stack(void);
extern "C" void __cdecl port_test_null_write(void);
extern "C" void __cdecl port_test_census(const char *library);
static void __cdecl port_test_exit_fault(void)
{
	const char *how = getenv("PORT_TEST_EXIT_FAULT");
	write(2, "port test: exit-time function ran\n", 34);
	if (how && how[0] == 'd')
		port_test_deep_stack();
	else
		port_test_null_write();
	write(2, "port test: exit-time function came back\n", 40);
}
void program_run()
{
	if (getenv("PORT_TEST_EXIT_FAULT"))
	{
		atexit(port_test_exit_fault);
		write(2, "port test: ready\n", 17);
		for (;;)
			sleep(1);
	}
	if (getenv("PORT_TEST_CENSUS"))
	{
		port_test_census(getenv("PORT_TEST_LIBRARY_THREAD"));
		for (;;)
			sleep(1);
	}
	if (getenv("PORT_TEST_LIBRARY_THREAD"))
		port_test_library_thread(getenv("PORT_TEST_LIBRARY_THREAD"));
	else
		port_test_thread_overflow();
	write(2, "port test: thread came back\n", 28);
}
