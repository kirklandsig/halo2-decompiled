/* For the test of stand_in_card.c (its first word is that library): plays
   silence to the stand-in card in blocks, and says at which block a write was
   refused and after how many milliseconds the card opened again. It asks for
   that itself at the fifth block; with a second word it only says "asked" once
   it plays, and the test asks. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* the sound server's calls, as its documentation has them */
struct spec
{
	int format;
	unsigned rate;
	unsigned char channels;
};
typedef void *(*card_new)(const char *server, const char *name, int direction, const char *device, const char *stream,
	const struct spec *spec, const void *map, const void *attributes, int *error);
typedef int (*card_write)(void *card, const void *data, size_t size, int *error);
typedef void (*card_free)(void *card);

static card_new open_card;

static void *opened(void)
{
	static const struct spec spec = {3, 48000, 2};
	int error;
	return open_card(NULL, "x", 1, NULL, "x", &spec, NULL, NULL, &error);
}

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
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

/* waits until the card opens again; whether it did */
static int comes_back(void)
{
	const struct timespec pause = {0, 20000000};
	const double lost = now();
	while (now() < lost + 8000)
	{
		nanosleep(&pause, NULL);
		if (opened())
		{
			printf("back after %.0f\n", now() - lost);
			return 1;
		}
	}
	return 0;
}

int main(int count, char **words)
{
	static const char block[3840];
	void *library = dlopen(words[1], RTLD_NOW), *card;
	card_write write_card = (card_write)dlsym(library, "pa_simple_write");
	card_free free_card = (card_free)dlsym(library, "pa_simple_free");
	int i, error;
	open_card = (card_new)dlsym(library, "pa_simple_new");
	card = opened();
	if (!card)
		return 2;
	for (i = 0; i < 400; i++)
	{
		if (i == 1 && count > 2)
		{
			printf("asked\n");
			fflush(stdout);
		}
		if (i == 5 && count == 2)
			ask();
		if (write_card(card, block, sizeof(block), &error) < 0)
		{
			free_card(card);
			printf("lost at %d\n", i);
			return comes_back() ? 0 : 3;
		}
	}
	return 3;
}
