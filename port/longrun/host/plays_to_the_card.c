/* Play silence through the port's own sound output (port/sound/pulse.c), with
   stand_in_card.c as the sound server's library: HALO2_PORT_SOUND_PULSE_LIBRARY
   names it. Before block 5 (counting from 0), ask the card to disappear. Report
   the failed write's block number and how many milliseconds it takes to reopen.
   With an argument, make no request and leave it to the test. Print "asked"
   after the first successful write, which has read the test's request.
   Return 0 when the card is back, 2 if none opens at the start and 3 if it
   is never lost or does not come back. */
#include "../../sound/pulse.c"

/* Stands in for the function of port/sound/output.c that pulse.c calls. The sound here is always stereo. */
unsigned sound_output_channels(void)
{
	return 2;
}

/* the card asked to go for 0.3 seconds and to come back with two speakers */
static void ask(void)
{
	FILE *file = fopen(getenv("STAND_IN_CARD_ASK"), "w");
	if (file)
	{
		fprintf(file, "300 1,2");
		fclose(file);
	}
}

/* Tries to reopen the lost sound card and reports how long it took.
   Returns 1 on success or 0 when the wait runs out. */
static int comes_back(void)
{
	enum { retry_ns = 20000000, timeout_us = 8000000 };
	const struct timespec pause = {0, retry_ns};
	const uint64_t lost = port_monotonic_us();
	while (port_monotonic_us() < lost + timeout_us)
	{
		nanosleep(&pause, NULL);
		if (sound_pulse_open() > 0)
		{
			printf("back after %.0f\n", (double)(port_monotonic_us() - lost) / 1000);
			return 1;
		}
	}
	return 0;
}

int main(int count, char **words)
{
	enum { max_blocks_before_loss = 800 };
	static const int16_t block[2 * sound_host_period];
	int i;
	(void)words;
	if (sound_pulse_open() <= 0)
		return 2;
	for (i = 0; i < max_blocks_before_loss; i++)
	{
		if (i == 1 && count > 1)
		{
			printf("asked\n");
			fflush(stdout);
		}
		if (i == 5 && count == 1)
			ask();
		if (!sound_pulse_host.play(block, sound_host_period))
		{
			sound_pulse_host.finish(0);
			printf("lost at %d\n", i);
			return comes_back() ? 0 : 3;
		}
	}
	return 3;
}
