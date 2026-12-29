/* title_rate reads the frame rate from the window's title for
   window_test.cpp and window_test_windows.c. */
#include <string.h>

/* Read the frame rate from the window title and store it in *rate.
   The caller must supply a valid rate pointer. Return 1 if the title has
   exactly the form "Halo 2 (native port), 59.9 frames a second", with
   one decimal place. Return 0 if title is null or has any other form.
   Leave *rate unchanged on failure. */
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
