/* What the film checks' fixture asks of their clock (movie_clock_test.c). */
#ifndef PORT_LIBRARY_MOVIE_CLOCK_TEST_H
#define PORT_LIBRARY_MOVIE_CLOCK_TEST_H

/* The host's own clock and threads from here on. To be called before any film. */
void film_clock_host(void);
/* The clock jumps ahead, as after a PC that slept. */
void film_clock_ahead(unsigned ms);
/* Sleeps by the host's clock, for what the host does in its own time. */
void film_host_sleep(unsigned ms);

#endif
