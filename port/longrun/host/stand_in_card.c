/* port/longrun/host/stand_in_card.c: the sound test's stand-in for the
   host's sound library (port/sound/outputs_test_library.c), whose card is
   taken away when somebody asks for it: a file named by STAND_IN_CARD_ASK
   with the milliseconds it is gone and, after a space, the speakers it has
   when it is back (the test library's SOUND_STAND_IN_SPEAKERS). The file is
   looked for at each write and removed once it is read. Built as the Linux
   sound server's library, or with STAND_IN_WAVE as the wave library of the
   Windows program (trouble.py builds both). */
#ifdef STAND_IN_WAVE
#define stand_in_write card_write
#else
#define pa_simple_write card_write
#endif
#include "../../sound/outputs_test_library.c"
#undef stand_in_write
#undef pa_simple_write

#ifdef STAND_IN_WAVE
int __cdecl _putenv(const char *text);
#else
int unlink(const char *name);
#endif

static void look_for_the_ask(void)
{
	const char *ask = getenv("STAND_IN_CARD_ASK");
	FILE *file = ask ? fopen(ask, "r") : NULL;
	char text[120] = "", *speakers;
	size_t length;
	if (!file)
		return;
	length = fread(text, 1, sizeof(text) - 1, file);
	fclose(file);
	unlink(ask);
	while (length && (text[length - 1] == '\n' || text[length - 1] == '\r' || text[length - 1] == ' '))
		length--;
	text[length] = 0;
	lose_ms = strtoul(text, &speakers, 10);
	if (speakers == text)
		return;
	lose_read = 1;
	lose_how = lose_write;
	lose_after = lose_writes = 0;
	gone = 0;
	gone_until = 0;
	if (*speakers == ' ')
	{
#ifdef STAND_IN_WAVE
		char setting[160];
		snprintf(setting, sizeof(setting), "SOUND_STAND_IN_SPEAKERS=%s", speakers + 1);
		_putenv(setting);
#else
		setenv("SOUND_STAND_IN_SPEAKERS", speakers + 1, 1);
#endif
	}
}

#ifdef STAND_IN_WAVE
unsigned __stdcall stand_in_write(void *device, struct stand_in_block *block, unsigned size)
{
	look_for_the_ask();
	return card_write(device, block, size);
}
#else
int pa_simple_write(struct stand_in_connection *c, const void *data, size_t bytes, int *error)
{
	look_for_the_ask();
	return card_write(c, data, bytes, error);
}
#endif
