/* port/graphics/host/code_test.c: a host C test for test.py that checks how
   graphics_code.c keeps the driver's finished code from run to run, in a
   file and in a folder of the driver's own.

   The file: what is written comes back whole, for the same card and driver
   alone. With a bit of any byte flipped, cut off at any length or a byte too
   long it gives nothing and is gone. Bytes with an invalid driver header,
   too few bytes or too many are not written, and the old file stays when
   a new one cannot be written. With the setting at 0 nothing is read,
   written or deleted.

   The folder: the driver is told of it only under an absolute path
   with a usable cache folder and none of the six Mesa settings below.
   Readers check that CODE_TEST_FOLDER stays nonempty and CODE_TEST_NOWHERE absent.

   Start at main. It sets up the paths and runs file_checks followed by
   folder_checks. Each file check uses what the previous one leaves behind.
   CODE_TEST_FOLDER names the folder the test works in. */

#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <sys/resource.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../graphics.h"

#define TEST_NAME "code"
#include "host_test.h"

/* the port's own folder, the kept file, the file that a new one is written to before it takes the kept
   file's place, and the driver's folder. The reads and child processes are counted for the line
   before test_done. */
static char root[600], path[700], beside[720], folder[700];
static unsigned long tries;

static struct port_code_card const card = {
	0x10de, 0x2684, 0x1234567, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 }
};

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

/* Return the file size in bytes, or -1 if stat fails. */
static long size_of(char const *name)
{
	struct stat what;
	return stat(name, &what) == 0 ? (long)what.st_size : -1;
}

/* whether reading for the card OF gives exactly WANT; with SIZE 0, whether it gives nothing */
static int reads(struct port_code_card const *of, void const *want, size_t size)
{
	size_t got = 1;
	void *bytes = port_code_read(of, &got);
	int const same = size ? bytes && got == size && !memcmp(bytes, want, size) : !bytes && !got;
	free(bytes);
	tries++;
	return same;
}

/* these bytes in the kept file's place, as they are */
static void put(void const *bytes, long size)
{
	FILE *file = fopen(path, "wb");
	fwrite(bytes, 1, (size_t)size, file);
	fclose(file);
}

/* the driver's bytes that the checks below write: SMALL stays the same, for this card. The checks fill OTHER
   anew, for this card or another */
static unsigned char small[1000], other[1000];

/* no file yet, one that is written, and a newer one in its place */
static void written_and_read(void)
{
	test_check("no file: nothing, and none is made", reads(&card, NULL, 0) && size_of(path) < 0);
	bytes_of(small, sizeof(small), &card, 1);
	bytes_of(other, sizeof(other), &card, 77);
	test_check("what was written comes back, twice, and nothing lies beside it",
		port_code_write(&card, small, sizeof(small)) && reads(&card, small, sizeof(small)) &&
		reads(&card, small, sizeof(small)) && size_of(beside) < 0);
	test_check("a new one takes the old one's place", port_code_write(&card, other, 900) && reads(&card, other, 900));
}

/* Write the damaged file and return true if the reader rejects it and removes it. */
static int rejected_and_deleted(void const *bytes, long size)
{
	put(bytes, size);
	return reads(&card, NULL, 0) && size_of(path) < 0;
}

/* a file with a byte changed, cut off or a byte too long: it gives nothing and is deleted */
static void damaged_file(void)
{
	static unsigned char kept[2000], turned[2000];
	long const whole = size_of(path);
	long i, wrong;
	FILE *file = fopen(path, "rb");
	fread(kept, 1, sizeof(kept), file);
	fclose(file);
	for (i = wrong = 0; i < whole; i++)
	{
		memcpy(turned, kept, (size_t)whole);
		turned[i] ^= (unsigned char)(1u << (i & 7));
		wrong += !rejected_and_deleted(turned, whole);
	}
	test_check("with any one of its bytes turned it gives nothing and is gone", !wrong);
	for (i = wrong = 0; i < whole; i++)
		wrong += !rejected_and_deleted(kept, i);
	test_check("cut off at any length it gives nothing and is gone", !wrong);
	test_check("nor does one with a byte too many", rejected_and_deleted(kept, whole + 1));
}

/* Check that changing any part of the card or driver identity invalidates the saved file. */
static void another_card(void)
{
	struct port_code_card second;
	int i, wrong = 0;
	for (i = 0; i < 4; i++)
	{
		second = card;
		if (i == 0)
			second.vendor++;
		if (i == 1)
			second.device++;
		if (i == 2)
			second.driver++;
		if (i == 3)
			second.mark[15]++;
		wrong += !port_code_write(&card, small, sizeof(small)) || !reads(&second, NULL, 0) || size_of(path) >= 0;
	}
	test_check("another maker, card, driver version or driver's mark gets nothing", !wrong);
}

/* Check the driver header and both size limits before replacing the saved file. */
static void test_cache_limits(void)
{
	struct port_code_card second = card;
	unsigned char *large;
	int wrong;
	second.mark[15]++;
	port_code_write(&card, small, sizeof(small));
	bytes_of(other, sizeof(other), &second, 5);
	wrong = port_code_write(&card, other, sizeof(other)) || port_code_write(&card, small, PORT_CODE_DRIVER_HEAD) ||
		port_code_write(&card, small, 7) || port_code_write(&card, small, 0);
	test_check("another card's bytes, a head alone and less are not written",
		!wrong && reads(&card, small, sizeof(small)));
	large = malloc(PORT_CODE_BYTES + 1);
	bytes_of(large, PORT_CODE_BYTES + 1, &card, 9);
	test_check("the most is written, one more is not",
		!port_code_write(&card, large, PORT_CODE_BYTES + 1) && reads(&card, small, sizeof(small)) &&
		port_code_write(&card, large, PORT_CODE_BYTES) && reads(&card, large, PORT_CODE_BYTES));
	free(large);
}

/* A size limit or a directory at the temporary path must leave the old file intact. */
static void test_failed_writes(void)
{
	static unsigned char newer[1000];
	struct rlimit before, limit;
	void (*handler)(int);
	int wrong = 0;
	port_code_write(&card, small, sizeof(small));
	bytes_of(newer, sizeof(newer), &card, 11);
	/* Limit the whole file, header included, to half the payload size,
	   even when the actual write happens only as the stream is flushed. */
	handler = signal(SIGXFSZ, SIG_IGN);
	if (getrlimit(RLIMIT_FSIZE, &before) == 0)
	{
		limit = before;
		limit.rlim_cur = sizeof(newer) / 2;
		wrong = setrlimit(RLIMIT_FSIZE, &limit) || port_code_write(&card, newer, sizeof(newer));
		wrong |= setrlimit(RLIMIT_FSIZE, &before);
	}
	else
		wrong = 1;
	signal(SIGXFSZ, handler);
	test_check("on a full disk the old one stays, and nothing beside it",
		!wrong && reads(&card, small, sizeof(small)) && size_of(beside) < 0);
	/* A write interrupted before the rename leaves its work beside the old file. */
	FILE *file = fopen(beside, "wb");
	test_check("the next save reuses the interrupted file",
		file && fwrite(newer, sizeof(newer), 1, file) == 1 && !fclose(file) &&
		port_code_write(&card, small, sizeof(small)) && reads(&card, small, sizeof(small)) && size_of(beside) < 0);
	mkdir(beside, 0700);
	test_check("the old one stays when a new one cannot be written", !port_code_write(&card, NULL, 0) &&
		!port_code_write(&card, newer, sizeof(newer)) && reads(&card, small, sizeof(small)));
	rmdir(beside);
}

/* the setting that leaves the file alone, and the file that is deleted on purpose */
static void setting_and_forgetting(void)
{
	int nothing;
	setenv("HALO2_PORT_DRIVER_CODE", "0", 1);
	bytes_of(other, sizeof(other), &card, 5);
	nothing = reads(&card, NULL, 0) && !port_code_write(&card, other, sizeof(other));
	port_code_forget();
	unsetenv("HALO2_PORT_DRIVER_CODE");
	test_check("with the setting at 0 nothing is read, written or deleted",
		nothing && reads(&card, small, sizeof(small)));
	port_code_forget();
	test_check("one that is forgotten is gone", size_of(path) < 0);
}

/* Check that a nonempty directory in the cache file's place survives a read and a write. */
static void test_directory_in_place(void)
{
	char inside[760];
	mkdir(path, 0700);
	test_check("a read error leaves the folder alone", reads(&card, NULL, 0) && size_of(path) >= 0);
	snprintf(inside, sizeof(inside), "%s/kept", path);
	mkdir(inside, 0700);
	test_check("a folder in its place: nothing, and nothing left beside it",
		reads(&card, NULL, 0) && !port_code_write(&card, small, sizeof(small)) && size_of(inside) >= 0 &&
		size_of(beside) < 0);
	rmdir(inside);
	rmdir(path);
}

/* the file the driver's code is kept in; each step goes on from what the one before it left there */
static void file_checks(void)
{
	written_and_read();
	damaged_file();
	another_card();
	test_cache_limits();
	test_failed_writes();
	setting_and_forgetting();
	test_directory_in_place();
}

/* While port_code_folder updates the environment, count any read that
   loses CODE_TEST_FOLDER or finds CODE_TEST_NOWHERE. */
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

/* Checks whether the driver gets the expected cache folder and size limit.
   The child sets name to value first if name is not NULL. It starts THREADS readers of
   the environment, at most four, that run meanwhile. It calls port_code_folder
   twice in either case. Each case needs its own process because the port
   checks the folder only on the first enabled call.
   Returns 1 if the settings match and CODE_TEST_FOLDER remains present, or 0 otherwise.
   Returns 2 if a reader fails or reports an unexpected environment value and -1 if the child
   ends abnormally. */
static int told(char const *name, char const *value, int threads)
{
	pid_t const child = fork();
	int status = 0;
	if (!child)
	{
		pthread_t thread[4];
		char const *got, *most;
		int i, missed = 0, answer;
		if (name)
			setenv(name, value, 1);
		for (i = 0; i < threads; i++)
			if (pthread_create(&thread[i], NULL, reader, &missed))
				_exit(2);
		if (threads)
			usleep(20000);
		port_code_folder();
		port_code_folder();
		if (threads)
			usleep(20000);
		__atomic_store_n(&readers_end, 1, __ATOMIC_RELEASE);
		for (i = 0; i < threads; i++)
			if (pthread_join(thread[i], NULL))
				_exit(2);
		got = getenv("MESA_SHADER_CACHE_DIR");
		most = getenv("MESA_SHADER_CACHE_MAX_SIZE");
		answer = got && !strcmp(got, folder) && most && !strcmp(most, PORT_CODE_FOLDER_MOST) &&
			getenv("CODE_TEST_FOLDER");
		_exit(missed ? 2 : answer);
	}
	tries++;
	if (child < 0 || waitpid(child, &status, 0) != child)
		return -1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* what a player may have set about the driver's store */
static char const *const mesa_settings[][2] = {
	{ "MESA_SHADER_CACHE_DIR", "/nowhere" }, { "MESA_SHADER_CACHE_MAX_SIZE", "3G" },
	{ "MESA_SHADER_CACHE_DISABLE", "true" }, { "MESA_GLSL_CACHE_DIR", "/nowhere" },
	{ "MESA_GLSL_CACHE_MAX_SIZE", "3G" }, { "MESA_GLSL_CACHE_DISABLE", "1" }
};
enum { MESA_SETTINGS = sizeof(mesa_settings) / sizeof(mesa_settings[0]) };

static void folder_checks(void)
{
	int i, wrong = 0;
	test_check("with the setting at 0 no folder is made or named",
		told("HALO2_PORT_DRIVER_CODE", "0", 0) == 0 && size_of(folder) < 0);
	for (i = 0; i < MESA_SETTINGS; i++)
		wrong += told(mesa_settings[i][0], mesa_settings[i][1], 0) != 0 || size_of(folder) >= 0;
	test_check("nor where the player has a word on the driver's store", !wrong);
	test_check("nor where the port has no folder",
		told("HALO2_PORT_ROOT", "/nowhere/at/all", 0) == 0 && access("/nowhere", F_OK) != 0);
	test_check("nor under a folder that has no whole path", told("HALO2_PORT_ROOT", ".", 0) == 0);
	test_check("else the driver's folder is made and named", told(NULL, NULL, 0) == 1 && size_of(folder) >= 0);
	test_check("and named again at the next start", told(NULL, NULL, 0) == 1);
	for (i = wrong = 0; i < 10; i++)
		wrong += told(NULL, NULL, 4) != 1;
	test_check("other threads read the environment meanwhile and miss nothing", !wrong);
	chmod(folder, 0500);
	test_check("not named where it cannot be written in", geteuid() == 0 || told(NULL, NULL, 0) == 0);
	chmod(folder, 0700);
	rmdir(folder);
	fclose(fopen(folder, "wb"));
	test_check("nor where a file has its name", told(NULL, NULL, 0) == 0);
	remove(folder);
}

int main(void)
{
	char const *value = getenv("CODE_TEST_FOLDER");
	int i;
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!value || !*value)
		return 2;
	for (i = 0; i < MESA_SETTINGS; i++)
		unsetenv(mesa_settings[i][0]);
	unsetenv("HALO2_PORT_DRIVER_CODE");
	snprintf(root, sizeof(root), "%s", value);
	mkdir(root, 0700);
	setenv("HALO2_PORT_ROOT", root, 1);
	snprintf(path, sizeof(path), "%s/" PORT_CODE_FILE, root);
	port_cache_path(beside, sizeof(beside), path);
	snprintf(folder, sizeof(folder), "%s/" PORT_CODE_FOLDER, root);
	remove(path);
	rmdir(folder);
	file_checks();
	folder_checks();
	printf("code tries %lu\n", tries);
	return test_done();
}
