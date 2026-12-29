/* Declares the host services that the whole-game tests use from system_link_test_host.c.
   The tests build as game files. The game's GetTickCount counts milliseconds
   from its first call. The game's headers provide no access to the environment
   and no way to exit without running destructors.
   These declarations specify cdecl because the game build can default to fastcall. */
#ifndef PORT_ONLINE_SYSTEM_LINK_TEST_HOST_H
#define PORT_ONLINE_SYSTEM_LINK_TEST_HOST_H

#define PORT_LINK_TEST_CALL __attribute__((cdecl))

#ifdef __cplusplus
extern "C" {
#endif

void PORT_LINK_TEST_CALL port_link_test_sleep(int milliseconds);
/* a steady clock, for waits; it comes round after 49.7 days */
unsigned int PORT_LINK_TEST_CALL port_link_test_milliseconds(void);
/* the clock that every copy on this machine shares, Windows programs under
   Wine too */
unsigned int PORT_LINK_TEST_CALL port_link_test_shared_milliseconds(void);

/* Writes the whole file so it appears at once under its name.
   Returns 0 on success or -1 on failure. */
int PORT_LINK_TEST_CALL port_link_test_write(const char *path, const void *data, int size);
/* at most size bytes of a file: how many, or -1 when it cannot be opened */
int PORT_LINK_TEST_CALL port_link_test_read(const char *path, void *data, int size);

/* a whole number from the environment, or fallback when the name is not set,
   is empty or does not start with a number */
int PORT_LINK_TEST_CALL port_link_test_setting_number(const char *name, int fallback);

/* ends the process without the game's exit-time destructors */
void PORT_LINK_TEST_CALL port_link_test_exit(int status);
/* Installs the report of a fault. A fault then prints the registers and the
   code addresses found on the stack to the standard error and ends the process.
   The status is 99, or 3 on Windows where the start-up has a crash report of
   its own. On Windows, exit also skips the game's destructors from then on. */
void PORT_LINK_TEST_CALL port_link_test_report_faults(void);

#ifdef __cplusplus
}
#endif

#endif
