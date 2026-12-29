/* Check the Windows report's text matching and log reads on 64-bit Linux.
   Stand in for the file and the Windows uppercase call.

   clang -std=c99 -O1 -fms-extensions -fshort-wchar -Wno-ignored-attributes -Iport/platform \
       -ffunction-sections -fdata-sections -Wl,--gc-sections port/runtime/windows/report_test.c \
       -o build/report_test && build/report_test
*/
#define port_host_snprintf snprintf
#include "report.c"

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)
/* A line of text as two arguments: its wide letters and how many they are. */
#define WIDE_TEXT(text) L##text, sizeof(L##text) / sizeof(port_wide) - 1

port_wide RtlUpcaseUnicodeChar(port_wide letter)
{
	return letter == 0xe9 ? 0xc9 : letter;
}

/* A log of two-byte lines. Stop at a chosen byte, even if the file size
   promised more. The last read can end in either EOF or an error. */
enum { line_bytes = 2 };
static size_t position, file_size, stop;
static int last_read;
int port_host_open(const char *path, int flags, int mode) { position = 0; return 1; }
int _close(int file) { return 0; }
int port_host_fstat(int file, struct stat *status)
{
	status->st_size = file_size;
	status->st_mtim.tv_sec = 0;
	return 0;
}
time_t port_host_time(time_t *now) { return 60; }
long long _lseeki64(int file, long long offset, int origin) { return position = offset; }
int port_host_io_failed(int flush) { return -1; }

int _read(int file, void *data, unsigned int size)
{
	enum { chunk_bytes = 513 }; /* Split two-byte lines across reads. */
	if (position >= stop)
		return last_read;
	if (size > chunk_bytes)
		size = chunk_bytes;
	if (size > stop - position)
		size = (unsigned int)(stop - position);
	for (unsigned i = 0; i < size; i++)
		((char *)data)[i] = position++ % line_bytes ? '\n' : 'x';
	return (int)size;
}

/* Check that a full table still recognizes old entries and hides new ones. */
static int test_replacement_labels(void)
{
	struct wide_text out = {0};
	port_wide id[] = L"XYZABCD000";
	const size_t length = sizeof(id) / sizeof(id[0]) - 1;
	const port_wide expected[] = L"(map file 1)(number 1)(number)";

	CHECK(clean_identifier_at(&out, WIDE_TEXT("test.map"), 0, 1) == 8);
	for (unsigned i = 0; i < MAX_REPLACEMENTS - 1; ++i)
	{
		id[length - 3] = '0' + i / 100;
		id[length - 2] = '0' + i / 10 % 10;
		id[length - 1] = '0' + i % 10;
		CHECK(clean_identifier_at(&out, id, length, 0, 1) == length);
	}
	out.length = 0;
	CHECK(clean_identifier_at(&out, WIDE_TEXT("TEST.map"), 0, 1) == 8);
	CHECK(clean_identifier_at(&out, L"XYZABCD000", length, 0, 1) == length);
	CHECK(clean_identifier_at(&out, L"XYZABCD999", length, 0, 1) == length);
	CHECK(!out.failed && out.length == sizeof(expected) / sizeof(expected[0]) - 1);
	CHECK(!memcmp(out.at, expected, out.length * sizeof(*out.at)));
	free(out.at);
	return 0;
}

int main(void)
{
	size_t first, last, omitted;
	long age;
	char *bytes;
	CHECK(folded('/') == '\\' && folded('a') == 'A' && folded('z') == 'Z' && folded('[') == '[');
	CHECK(folded(0xe9) == 0xc9);
	CHECK(serial_words(WIDE_TEXT("serial :=# 7"), 0) == 11);
	CHECK(serial_words(WIDE_TEXT("serial is 7"), 0) == 10);
	CHECK(serial_words(WIDE_TEXT("serial 7"), 0) == 0 && serial_words(WIDE_TEXT("sn 7"), 0) == 3);
	CHECK(capitals_number(WIDE_TEXT("XYZABCD123"), 0) == 10 && capitals_number(WIDE_TEXT("XYZABC123"), 0) == 0);
	CHECK(capitals_number(WIDE_TEXT("XYZABCDE12"), 0) == 0 && capitals_number(WIDE_TEXT("R32G32B32A32"), 0) == 0);
	CHECK(ipv6_or_mac_length(WIDE_TEXT("00:11:22:33:44:55:"), 0) == 17);
	CHECK(ipv6_or_mac_length(WIDE_TEXT("00:11:22:33:44:55a"), 0) == 0);
	CHECK(ipv6_or_mac_length(WIDE_TEXT("00-11_22-33_44-55."), 0) == 17);
	CHECK(ipv6_or_mac_length(WIDE_TEXT("00-11_22-33_44-55z"), 0) == 0);
	CHECK(ipv6_or_mac_length(WIDE_TEXT("00-11-22-33-44-5"), 0) == 0);
	CHECK(ipv6_or_mac_length(WIDE_TEXT("00:11:22:33:44:55:66:77"), 0) == 23);

	bytes = file_parts("", &first, &last, &omitted, &age);
	CHECK(bytes && !first && !last && !omitted && age == 1);
	free(bytes);
	/* The tail reader discards the first line after the seek. */
	enum { gap = 20, unread = 6 };
	file_size = stop = FIRST_PART + LAST_PART + gap;
	bytes = file_parts("", &first, &last, &omitted, &age);
	CHECK(bytes && first == FIRST_PART && last == LAST_PART - line_bytes && omitted == gap + line_bytes);
	CHECK(bytes[first] == 'x' && bytes[first + last - 1] == '\n');
	free(bytes);

	/* A failed read keeps every byte already obtained, in either part. */
	last_read = -1;
	stop -= unread;
	bytes = file_parts("", &first, &last, &omitted, &age);
	CHECK(bytes && first == FIRST_PART && last == LAST_PART - line_bytes - unread);
	CHECK(omitted == gap + line_bytes + unread);
	free(bytes);
	stop = 500 * line_bytes + 1;
	bytes = file_parts("", &first, &last, &omitted, &age);
	CHECK(bytes && first == stop && !last && !omitted && bytes[first - 1] == 'x');
	free(bytes);
	return test_replacement_labels();
}
