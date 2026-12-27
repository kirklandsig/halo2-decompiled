/* Read the frame rate from the title in both window test programs. */
#include <string.h>

/* Accept exactly one decimal place. Leave the rate alone on failure. */
static int title_rate(const char *title, double *rate)
{
	static const char head[] = "Halo 2 (native port), ";
	const char *at;
	double value = 0;
	if (!title || strncmp(title, head, sizeof(head) - 1) != 0)
		return 0;
	at = title + sizeof(head) - 1;
	if (*at < '0' || *at > '9')
		return 0;
	for (; *at >= '0' && *at <= '9'; at++)
		value = value * 10 + (*at - '0');
	if (at[0] != '.' || at[1] < '0' || at[1] > '9' || strcmp(at + 2, " frames a second") != 0)
		return 0;
	*rate = value + (at[1] - '0') / 10.0;
	return 1;
}
