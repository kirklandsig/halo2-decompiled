/* Clock controls for the film tests. See movie_clock_test.c. */
#ifndef PORT_LIBRARY_MOVIE_CLOCK_TEST_H
#define PORT_LIBRARY_MOVIE_CLOCK_TEST_H

/* The host's own clock and threads from here on. To be called before any film. */
void film_clock_host(void);
/* Advance the simulated clock by ms milliseconds to mimic a sleeping PC. */
void film_clock_ahead(unsigned ms);
/* Sleep for ms milliseconds of real time even when the test clock is in use. */
void film_host_sleep(unsigned ms);

#endif
