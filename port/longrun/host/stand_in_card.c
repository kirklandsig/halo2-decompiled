/* port/longrun/host/stand_in_card.c: the sound test's stand-in for the
   sound server's library (port/sound/outputs_test_library.c), whose card is
   taken away when somebody asks for it: a file named by STAND_IN_CARD_ASK
   with the milliseconds it is gone and, after a space, the speakers it has
   when it is back (the test library's SOUND_STAND_IN_SPEAKERS). The file is
   looked for at each write and removed once it is read. */
#define pa_simple_write card_write
#include "../../sound/outputs_test_library.c"
#undef pa_simple_write
int unlink(const char *name);

int pa_simple_write(struct stand_in_connection *c, const void *data, size_t bytes, int *error)
{
	const char *ask = getenv("STAND_IN_CARD_ASK");
	FILE *file = ask ? fopen(ask, "r") : NULL;
	if (file)
	{
		char speakers[80] = "";
		if (fscanf(file, "%lu %79s", &lose_ms, speakers) >= 1)
		{
			lose_read = 1;
			lose_how = lose_write;
			lose_after = lose_writes = 0;
			gone = 0;
			gone_until = 0;
			if (*speakers)
				setenv("SOUND_STAND_IN_SPEAKERS", speakers, 1);
		}
		fclose(file);
		unlink(ask);
	}
	return card_write(c, data, bytes, error);
}
