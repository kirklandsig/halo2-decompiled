/* port/graphics/host/code_test.c: the driver's finished code kept in a file
   and in a folder of the driver's own (graphics_code.c), a host C test of
   test.py's. The file: what is written comes back whole, for the same card
   and driver alone; with any of its bytes turned, cut off at any length or a
   byte too long it gives nothing and is gone; bytes that are not a driver's,
   or are more than the most, are not written, and the old file stays when a
   new one cannot be; with the setting at 0 nothing is read, written or
   deleted. The folder: named to the driver only where the port's own folder
   is and no word of the player's on the driver's store is set, while other
   threads read the environment. Each check prints "PASS code <what>" or
   "FAIL code <what>". The test's own folder is CODE_TEST_FOLDER's. */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../graphics.h"

static char root[600], path[700], beside[720], folder[700];
static int test_failures;
static unsigned long tries;

static void check(int good, char const *what)
{
	test_failures += !good;
	printf("%s code %s\n", good ? "PASS" : "FAIL", what);
}

static struct port_code_card const card = { 0x10de, 0x2684, 0x1234567, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 } };

/* a driver's bytes: its own head and some more */
static void bytes_of(unsigned char *out, size_t size, struct port_code_card const *of, unsigned seed)
{
	uint32_t const head[4] = { PORT_CODE_DRIVER_HEAD, 1, of->vendor, of->device };
	size_t i;
	memcpy(out, head, sizeof(head));
	memcpy(out + sizeof(head), of->mark, sizeof(of->mark));
	for (i = PORT_CODE_DRIVER_HEAD; i < size; i++)
		out[i] = (unsigned char)((i * 31 + seed) >> (i & 3));
}

static long size_of(char const *name)
{
	struct stat what;
	return stat(name, &what) == 0 ? (long)what.st_size : -1;
}

/* whether what is read is this, or (size 0) nothing */
static int reads(struct port_code_card const *of, void const *want, size_t size)
{
	size_t got = 1;
	void *bytes = port_code_read(of, &got);
	int const same = size ? bytes && got == size && !memcmp(bytes, want, size) : !bytes && !got;
	free(bytes);
	tries++;
	return same;
}

static void put(void const *bytes, long size)
{
	FILE *file = fopen(path, "wb");
	fwrite(bytes, 1, (size_t)size, file);
	fclose(file);
}

static void file_checks(void)
{
	static unsigned char small[1000], other[1000], kept[2000], turned[2000];
	unsigned char *large;
	struct port_code_card second;
	char inside[760];
	struct stat full;
	long whole, i, wrong;
	FILE *file;
	check(reads(&card, NULL, 0) && size_of(path) < 0, "no file: nothing, and none is made");
	bytes_of(small, sizeof(small), &card, 1);
	bytes_of(other, sizeof(other), &card, 77);
	check(port_code_write(&card, small, sizeof(small)) && reads(&card, small, sizeof(small)) && reads(&card, small, sizeof(small)) &&
		size_of(beside) < 0, "what was written comes back, twice, and nothing lies beside it");
	check(port_code_write(&card, other, 900) && reads(&card, other, 900), "a new one takes the old one's place");
	whole = size_of(path);
	file = fopen(path, "rb");
	fread(kept, 1, sizeof(kept), file);
	fclose(file);
	for (i = wrong = 0; i < whole; i++)
	{
		memcpy(turned, kept, (size_t)whole);
		turned[i] ^= (unsigned char)(1u << (i & 7));
		put(turned, whole);
		wrong += !reads(&card, NULL, 0) || size_of(path) >= 0;
	}
	check(!wrong, "with any one of its bytes turned it gives nothing and is gone");
	for (i = wrong = 0; i < whole; i++)
	{
		put(kept, i);
		wrong += !reads(&card, NULL, 0) || size_of(path) >= 0;
	}
	check(!wrong, "cut off at any length it gives nothing and is gone");
	put(kept, whole + 1);
	check(reads(&card, NULL, 0) && size_of(path) < 0, "nor does one with a byte too many");
	for (i = wrong = 0; i < 4; i++)
	{
		second = card;
		if (i == 0) second.vendor++;
		if (i == 1) second.device++;
		if (i == 2) second.driver++;
		if (i == 3) second.mark[15]++;
		wrong += !port_code_write(&card, small, sizeof(small)) || !reads(&second, NULL, 0) || size_of(path) >= 0;
	}
	check(!wrong, "another maker, card, driver version or driver's mark gets nothing");
	/* bytes that are no driver's */
	port_code_write(&card, small, sizeof(small));
	bytes_of(other, sizeof(other), &second, 5);
	wrong = port_code_write(&card, other, sizeof(other)) || port_code_write(&card, small, PORT_CODE_DRIVER_HEAD) ||
		port_code_write(&card, small, 7) || port_code_write(&card, small, 0);
	check(!wrong && reads(&card, small, sizeof(small)), "another card's bytes, a head alone and less are not written");
	large = malloc(PORT_CODE_BYTES + 1);
	bytes_of(large, PORT_CODE_BYTES + 1, &card, 9);
	check(!port_code_write(&card, large, PORT_CODE_BYTES + 1) && reads(&card, small, sizeof(small)) &&
		port_code_write(&card, large, PORT_CODE_BYTES) && reads(&card, large, PORT_CODE_BYTES), "the most is written, one more is not");
	free(large);
	/* a disk that is full: each write beside the old one fails there */
	port_code_write(&card, small, sizeof(small));
	bytes_of(kept, 1000, &card, 11);
	wrong = symlink("/dev/full", beside);
	check(!wrong && !port_code_write(&card, kept, 1000) && reads(&card, small, sizeof(small)) && lstat(beside, &full) != 0,
		"on a full disk the old one stays, and nothing beside it");
	/* the new file's place is taken by a folder */
	mkdir(beside, 0700);
	check(!port_code_write(&card, large = NULL, 0) && !port_code_write(&card, kept, 1000) &&
		reads(&card, small, sizeof(small)), "the old one stays when a new one cannot be written");
	rmdir(beside);
	setenv("HALO2_PORT_DRIVER_CODE", "0", 1);
	bytes_of(other, sizeof(other), &card, 5);
	i = reads(&card, NULL, 0) && !port_code_write(&card, other, sizeof(other));
	port_code_forget();
	unsetenv("HALO2_PORT_DRIVER_CODE");
	check(i && reads(&card, small, sizeof(small)), "with the setting at 0 nothing is read, written or deleted");
	port_code_forget();
	check(size_of(path) < 0, "one that is forgotten is gone");
	/* (a folder with something in it, which no deleting takes) */
	mkdir(path, 0700);
	snprintf(inside, sizeof(inside), "%s/kept", path);
	mkdir(inside, 0700);
	check(reads(&card, NULL, 0) && !port_code_write(&card, small, sizeof(small)) && size_of(inside) >= 0 && size_of(beside) < 0,
		"a folder in its place: nothing, and nothing left beside it");
	rmdir(inside);
	rmdir(path);
}

/* readers of the environment beside port_code_folder: the names they look
   for are there from the start */
static int readers_end;
static void *reader(void *missed)
{
	while (!__atomic_load_n(&readers_end, __ATOMIC_ACQUIRE))
	{
		char const *value = getenv("CODE_TEST_FOLDER");
		if (!value || !*value || getenv("CODE_TEST_NOWHERE"))
			__atomic_add_fetch((int *)missed, 1, __ATOMIC_RELAXED);
	}
	return NULL;
}

/* in a process of its own (the folder is asked for once a run): name set to
   value first; whether the driver is told, 2 with a reader that missed */
static int told(char const *name, char const *value, int threads)
{
	pid_t const child = fork();
	int status = 0;
	if (!child)
	{
		pthread_t thread[4];
		char want[720];
		char const *got, *most;
		int i, missed = 0, answer;
		if (name)
			setenv(name, value, 1);
		for (i = 0; i < threads; i++)
			pthread_create(&thread[i], NULL, reader, &missed);
		if (threads)
			usleep(20000);
		port_code_folder();
		port_code_folder();
		if (threads)
			usleep(20000);
		__atomic_store_n(&readers_end, 1, __ATOMIC_RELEASE);
		for (i = 0; i < threads; i++)
			pthread_join(thread[i], NULL);
		snprintf(want, sizeof(want), "%s", folder);
		got = getenv("MESA_SHADER_CACHE_DIR");
		most = getenv("MESA_SHADER_CACHE_MAX_SIZE");
		answer = got && !strcmp(got, want) && most && !strcmp(most, PORT_CODE_FOLDER_MOST) && getenv("CODE_TEST_FOLDER");
		_exit(missed ? 2 : answer);
	}
	waitpid(child, &status, 0);
	tries++;
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void folder_checks(void)
{
	static char const *const own[][2] = {
		{ "MESA_SHADER_CACHE_DIR", "/nowhere" }, { "MESA_SHADER_CACHE_MAX_SIZE", "3G" }, { "MESA_SHADER_CACHE_DISABLE", "true" },
		{ "MESA_GLSL_CACHE_DIR", "/nowhere" }, { "MESA_GLSL_CACHE_MAX_SIZE", "3G" }, { "MESA_GLSL_CACHE_DISABLE", "1" }
	};
	int i, wrong = 0;
	check(told("HALO2_PORT_DRIVER_CODE", "0", 0) == 0 && size_of(folder) < 0, "with the setting at 0 no folder is made or named");
	for (i = 0; i < 6; i++)
		wrong += told(own[i][0], own[i][1], 0) != 0 || size_of(folder) >= 0;
	check(!wrong, "nor where the player has a word on the driver's store");
	check(told("HALO2_PORT_ROOT", "/nowhere/at/all", 0) == 0 && access("/nowhere", F_OK) != 0, "nor where the port has no folder");
	check(told("HALO2_PORT_ROOT", ".", 0) == 0, "nor under a folder that has no whole path");
	check(told(NULL, NULL, 0) == 1 && size_of(folder) >= 0, "else the driver's folder is made and named");
	check(told(NULL, NULL, 0) == 1, "and named again at the next start");
	for (i = wrong = 0; i < 10; i++)
		wrong += told(NULL, NULL, 4) != 1;
	check(!wrong, "other threads read the environment meanwhile and miss nothing");
	chmod(folder, 0500);
	check(geteuid() == 0 || told(NULL, NULL, 0) == 0, "not named where it cannot be written in");
	chmod(folder, 0700);
	rmdir(folder);
	fclose(fopen(folder, "wb"));
	check(told(NULL, NULL, 0) == 0, "nor where a file has its name");
	remove(folder);
}

int main(void)
{
	char const *value = getenv("CODE_TEST_FOLDER");
	unsigned i;
	static char const *const names[] = { "MESA_SHADER_CACHE_DIR", "MESA_SHADER_CACHE_MAX_SIZE", "MESA_SHADER_CACHE_DISABLE",
		"MESA_GLSL_CACHE_DIR", "MESA_GLSL_CACHE_MAX_SIZE", "MESA_GLSL_CACHE_DISABLE", "HALO2_PORT_DRIVER_CODE" };
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!value || !*value)
		return 2;
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
		unsetenv(names[i]);
	snprintf(root, sizeof(root), "%s", value);
	mkdir(root, 0700);
	setenv("HALO2_PORT_ROOT", root, 1);
	snprintf(path, sizeof(path), "%s/" PORT_CODE_FILE, root);
	snprintf(beside, sizeof(beside), "%s.new", path);
	snprintf(folder, sizeof(folder), "%s/" PORT_CODE_FOLDER, root);
	remove(path);
	rmdir(folder);
	file_checks();
	folder_checks();
	printf("code tries %lu\n", tries);
	printf("done %d failures\n", test_failures);
	return test_failures != 0;
}
