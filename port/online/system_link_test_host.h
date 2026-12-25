/* port: the host side of the whole-game tests, as those tests call it
   (system_link_test_host.c): the test programs are built as game files, whose
   functions have another convention, and the game's own headers declare no
   clock, no environment and no end without destructors. */
#ifndef PORT_ONLINE_SYSTEM_LINK_TEST_HOST_H
#define PORT_ONLINE_SYSTEM_LINK_TEST_HOST_H

#define PORT_LINK_TEST_CALL __attribute__((cdecl))

#ifdef __cplusplus
extern "C" {
#endif

void PORT_LINK_TEST_CALL port_link_test_sleep(int milliseconds);
unsigned int PORT_LINK_TEST_CALL port_link_test_milliseconds(void);
/* the clock that every copy on this machine shares, Windows programs under
   Wine too */
unsigned int PORT_LINK_TEST_CALL port_link_test_shared_milliseconds(void);

/* a whole file, which appears at once under its name; 0, or -1 */
int PORT_LINK_TEST_CALL port_link_test_write(const char *path, const void *data, int size);
/* at most size bytes of a file: how many, or -1 when there is none */
int PORT_LINK_TEST_CALL port_link_test_read(const char *path, void *data, int size);

/* a whole number from the environment, or fallback when the name is not set,
   is empty or does not start with a number */
int PORT_LINK_TEST_CALL port_link_test_setting_number(const char *name, int fallback);

/* ends the process without the game's exit-time destructors */
void PORT_LINK_TEST_CALL port_link_test_exit(int status);
/* a fault from now on is reported with the functions on the stack */
void PORT_LINK_TEST_CALL port_link_test_report_faults(void);

#ifdef __cplusplus
}
#endif

#endif
