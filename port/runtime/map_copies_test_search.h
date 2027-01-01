/* Native game side of map_copies_order_test.py. The generated headers
   bring in the game's records and the code that works on them. */
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#include <unistd.h>
#include <sys/stat.h>

extern "C" {
extern int fault, once, startup_read, held, read_body;
void packs();
void attach(int i, const char *name);
int transfer(int i, int at, void *data, int size, int writing);
long length(int i);
void flush(int i);
int owed(int i);
void port_copies_start();
void port_copy_wait(const volatile bool *done, unsigned ms);
void port_copy_finished();
}

using byte = unsigned char;
using dword = unsigned;
struct FILETIME { unsigned low, high; };
struct s_file_handle { int handle; };
#define NONE (-1)
#define INVALID_HANDLE_VALUE (-1)
#define CHECK_SIZE(...)
#define CHECK_OFFSET(...)
#define CHECK_LAYOUT(...)
#define NUMBEROF(a) (sizeof(a) / sizeof(*(a)))
#define csprintf_256(path, ...) snprintf(path, 256, __VA_ARGS__)
#define string_compare_ignore_case strcasecmp
#include "map_file_path.h"
#include "map_types.h"
#include "cache_copy_requests.h"
#include "cache_copy_state_machine.h"
#include "cache_file_size_limits.h"
#include "records.h"

s_cache_file_table g_cache_file_table;
static auto &table = g_cache_file_table;
static auto &worker = g_cache_copy_globals;
static long now;
static long GetTickCount() { return now; }
static void GetSystemTimeAsFileTime(FILETIME *t) { *t = {(unsigned)now, 0}; }
static void file_ref_clock_time(FILETIME *t) { GetSystemTimeAsFileTime(t); }
static int CompareFileTime(const FILETIME *a, const FILETIME *b) { return (int)a->low - (int)b->low; }

enum { _texture_loan_try_once, _async_file_access_read, _async_file_open_existing,
	_async_file_flag_no_buffering, _async_category_map_copy, _async_category_map_slots,
	k_async_priority_waited_for };
static byte buffer[32];
static const char *g_loading_awaited_map_name;
static int late, copy_attempts;
static void check(bool ok, const char *rule);
static long texture_cache_borrow_memory_with_timeout(int, long size, int, int, long)
{
	assert(size <= (long)sizeof(buffer));
	return (long)buffer;
}
static void texture_cache_take_back_block(long) {}
static dword checksum_buffer_mmx(const void *bytes, int n)
{
	dword sum = 0;
	for (int i = 0; i < n; i++)
		sum ^= ((const byte *)bytes)[i] << ((i % 4) * 8);
	return sum;
}

/* Equal pairs of words let a replacement keep even the original checksum. */
struct map
{
	s_copy_header_view header;
	byte data[32];
};
static_assert(sizeof(map) == 0x820 && offsetof(s_copy_header_view, copy_time) == 0x14c);
static const char *names[] = {"d:\\maps\\a.map", "d:\\maps\\b.map", "d:\\maps\\c.map",
	"t:\\content\\00000001\\x.map", "t:\\content\\00000002\\x.map", "d:\\maps\\mainmenu.map"};
static const char *paths[] = {"d:\\maps\\a.map", "d:\\maps\\b.map", "d:\\maps\\c.map",
	"first\\x.map", "second\\x.map", "d:\\maps\\mainmenu.map"};
static map original[NUMBEROF(names)];
static int number(const char *path)
{
	for (int i = 0; i < NUMBEROF(names); i++)
		if (!strcmp(names[i], path))
			return i;
	abort();
}

static int async_open_queue_task(const char *path, int, int, int, int, int, s_file_handle *file, bool *)
{
	++copy_attempts;
	file->handle = 6 + number(path);
	return 0;
}
static int async_close_queue_task(s_file_handle, int, int, bool *) { return 0; }
static int async_size_queue_task(s_file_handle file, int, int, dword *size, bool *)
{
	*size = length(file.handle);
	return 0;
}
static int async_read_queue_task(s_file_handle file, void *data, int size, int at, int, int, dword *count, bool *)
{
	*count = transfer(file.handle, at, data, size, false);
	return 0;
}
static int async_write_queue_task_no_flush(s_file_handle file, void *data, int size, int at, int, int, dword *count, bool *)
{
	*count = transfer(file.handle, at, data, size, true);
	return 0;
}
static int async_flush_queue_task(s_file_handle file, int, int, bool *)
{
	flush(file.handle);
	return 0;
}
static int async_copy_range_queue_task(s_file_handle from, s_file_handle to, void *data, int n, int a, int b,
	int, int, dword *count, bool *done)
{
	check(to.handle != table.current, "copy overwrote the current map");
	if (late)
		*done = false;
	if (g_loading_awaited_map_name)
		check(from.handle == 6 + number(g_loading_awaited_map_name), "background piece before awaited map");
	*count = transfer(from.handle, a, data, n, false) == n ? transfer(to.handle, b, data, n, true) : 0;
	return 0;
}
#include "worker.h"

static const char *slots[] = {"z:\\cache000.map", "z:\\cache001.map", "n:\\cache002.map",
	"n:\\cache003.map", "n:\\cache004.map", "n:\\cache005.map"};
static void put(const char *name, const map &m)
{
	FILE *file = fopen(name, "r+b");
	if (!file)
		file = fopen(name, "wb");
	assert(file && fwrite(&m, sizeof(m), 1, file) == 1 && !fclose(file));
}

/* Each letter is a step. The extra steps at the end of an order have
   longer names, such as a load with one failed read. */
static std::string moves;
static std::vector<std::string> extra;
static std::map<std::string, std::string> failures;

/* Show the steps in their order, including the one that failed. */
static std::string order()
{
	std::string text = moves;
	for (const auto &step : extra)
	{
		if (!text.empty())
			text += " / ";
		text += step;
	}
	return text.empty() ? "start" : text;
}

/* The searches overlap. Keep the fewest steps for each broken rule.
   On a tie prefer the shorter description, such as C without an error. */
static void check(bool ok, const char *rule)
{
	if (ok)
		return;
	static std::map<std::string, std::pair<size_t, size_t>> shortest;
	auto text = order();
	auto size = std::make_pair(moves.size() + extra.size(), text.size());
	if (!shortest.count(rule) || size < shortest[rule])
	{
		shortest[rule] = size;
		failures[rule] = text;
	}
}

/* A blank or short slot can still occupy space on disk. */
static off_t disk_size(int slot)
{
	struct stat status;
	assert(!stat(slots[slot], &status));
	return status.st_size;
}

static void restart()
{
	worker = {};
	worker.done = true;
	table = {};
	table.current = NONE;
	read_body = 0;
	port_copies_start();
	check(!read_body, "startup read past a header");
	for (int i = 2; i < 6; i++)
	{
		auto &slot = table.files[i];
		attach(i, slots[i]);
		slot.handle.handle = i;
		if (length(i) != cache_file_size_limit(i) ||
			transfer(i, 0, &slot.header, sizeof(slot.header), false) != sizeof(slot.header) ||
			!cache_header_verify((s_cache_header *)&slot.header))
			slot.header = {};
	}
}

static void reset()
{
	moves.clear();
	extra.clear();
	now = 1;
	copy_attempts = fault = startup_read = 0;
	for (int i = 0; i < NUMBEROF(names); i++)
	{
		map &m = original[i];
		m = {};
		m.header.header_signature = 'head';
		m.header.version = 8;
		m.header.size = sizeof(m);
		m.header.type = i < 3 ? _map_type_campaign : i == 5 ? _map_type_main_menu : _map_type_multiplayer;
		memcpy((byte *)&m.header + 0x7fc, "toof", 4);
		memset(m.data, i + 1, sizeof(m.data));
		put(paths[i], m);
		attach(6 + i, names[i]);
	}
	for (int i = 2; i < 6; i++)
	{
		int id = i == 2 ? 5 : i == 3 ? 3 : i - 4;
		map m = original[id];
		strcpy(m.header.map_file_path, names[id]);
		m.header.copy_time.low = now++;
		put(slots[i], m);
	}
	restart();
	check(!table.files[2].header.header_signature && disk_size(2) >= (long)sizeof(map),
		"menu must load again without shortening its slot");
	check(cache_file_find(names[0]) == 4 && cache_file_find(names[1]) == 5 && cache_file_find(names[3]) == 3,
		"unchanged copies lost");
}

/* One turn through the next disk operation. The check of the count
   belongs to the next turn, so a stop can still come between the two. */
static void advance()
{
	for (int i = 0; i < 24; i++)
	{
		long state = worker.state;
		++now;
		cache_copy_advance();
		port_copy_finished();
		port_copy_wait(&worker.done, 12);
		if (state == _cache_copy_state_read_header || state == _cache_copy_state_choose_slot ||
			state == _cache_copy_state_flush_cleared_header || state == _cache_copy_state_copy_piece ||
			state == _cache_copy_state_flush_data || state == _cache_copy_state_write_header ||
			worker.state == _cache_copy_state_idle)
			return;
	}
	check(false, "worker stuck");
}

/* Run the loading loop without its movie or screen. A worker operation
   returns with done set. A signal for another task cannot finish this one. */
#define GAME_BUILD 1
#define PORT_ONLY(code) code
#define PORT_OR_CONSOLE(port, console) port
using real = float;
static struct s_loaded_scenario { int type; } *g_scenario;
static struct { bool intro_movie_pending; } main_globals;
static struct { bool initialized; } g_input_globals;
static struct { bool loader_allows_skip; } g_movie_player_state;
static long g_input_gamepad_change_grace_start_time, deadline;
enum { k_movie_path_length = 256, k_loading_intro_movie_flags };
static bool loading_bink_playing() { return false; }
static bool attract_mode_movie_path(char *, const char *) { return false; }
static void input_update_device_changes() {}
static void bink_playback_open_movie(char *, int) {}
static void bink_playback_poll_frame_and_skip(bool) {}
static void input_update_all() {}
static void loading_screen_idle() {}
static void loading_progress_frame_draw(real) {}
static void cache_copy_is_pending(real *) {}
/* Offer another level on each turn, as when the player leaves the
   selected level in the menu and loads a save for a different map. */
static bool map_load_request_get(s_map_load_request *request)
{
	*request = {names[number(g_loading_awaited_map_name) == 2 ? 4 : 2], _map_copy_priority_next_level, true};
	return true;
}
static void SwitchToThread()
{
	if (++now > deadline)
	{
		fprintf(stderr, "%s   loading screen stuck\n", order().c_str());
		exit(1);
	}
	/* Delay the completion flag across one turn of the loading loop.
	   The first signal belongs to another task. */
	if (!worker.done && !--late)
		worker.done = true;
	port_copy_finished();
}
#include "wait.h"

static void load(int id)
{
	table.current = NONE;
	deadline = now + 100;
	bool loaded = map_copy_request_by_mode(names[id], _map_request_wait_required);
	table.current = cache_file_find(names[id]);
	check(loaded == (table.current != NONE), "load disagrees with slot");
	check(loaded || cache_copy_has_failed(names[id]), "gave up before the retry limit");
}

/* A, B and C are campaign maps. X and Y are namesakes in two packs. M is the menu.
   Lowercase requests run ahead, uppercase ones block. A dot advances
   through one operation. R, W and D fail its read, write or disk flush.
   A dash stops work and | quits and restarts. The error search also
   tries source changes at restart and failures during required loads. */
static void step(char action)
{
	const char *ids = "abcxymABCXYM";
	if (const char *p = strchr(ids, action))
	{
		if (p - ids < 6)
			map_copy_request_by_mode(names[p - ids], _map_request_in_background);
		else
		{
			load(p - ids - 6);
			if (moves.find_first_of("RWD") == moves.find_last_of("RWD"))
				check(table.current != NONE, "lost a level after at most one error");
		}
	}
	else if (action == '-')
		cache_copy_abort();
	else if (action == '|')
	{
		restart();
		for (int i = 3; i < 6; i++)
			if (!table.files[i].header.map_file_path[0])
				check(disk_size(i) <= (long)sizeof(s_cache_header), "unused data left after restart");
	}
	else
	{
		once = 1;
		fault = action == '.' ? 0 : action;
		advance();
		if (!fault && (action == 'R' || action == 'W'))
			check(!worker.transfer_size, "failed transfer reported success");
		if (!fault && action == 'D')
			check(owed(worker.slot), "flush failure forgotten");
		fault = 0;
	}
}

/* Even when startup kept an old map, the slot must hold that whole map.
   Always check the player's file against the new bytes. */
static std::string inspect(int kept = NONE, const map *previous = nullptr)
{
	std::string key;
	for (int i = 0; i < NUMBEROF(names); i++)
	{
		map m;
		check(length(i + 6) == sizeof(m) && transfer(i + 6, 0, &m, sizeof(m), false) == sizeof(m) &&
			!memcmp(&m, &original[i], sizeof(m)), "player file changed");
		auto *failure = cache_copy_find_failure(names[i]);
		key += char(failure ? failure->failure_count : 0);
	}
	for (int i = 2; i < 6; i++)
	{
		map m = {};
		transfer(i, 0, &m, sizeof(m), false);
		auto &header = table.files[i].header;
		if (*header.map_file_path)
		{
			int id = number(header.map_file_path);
			map expected = id == kept ? *previous : original[id];
			expected.header.copy_time = header.copy_time;
			strcpy(expected.header.map_file_path, header.map_file_path);
			check(!memcmp(&header, &expected.header, sizeof(header)) &&
				!memcmp(&m, &expected, sizeof(m)), "wrong or incomplete map");
		}
		key += char(owed(i));
		key += char(*header.map_file_path ? number(header.map_file_path) + 1 : 0);
		key += char(*m.header.map_file_path ? number(m.header.map_file_path) + 1 : 0);
		key.append((char *)m.data, sizeof(m.data));
	}
	/* Only the order of the two campaign times affects replacement. */
	key += char(table.files[4].header.copy_time.low > table.files[5].header.copy_time.low);
	key += char(table.current);
	key += char(worker.state);
	key += char(worker.result);
	key += char(worker.slot);
	key += char(worker.progress.completed);
	key += char(worker.transfer_size / 16);
	key += char(worker.chunk_size);
	for (auto &r : worker.requests)
	{
		key += r.map_name;
		key += char(r.priority);
	}
	return key;
}

static void boundaries()
{
	reset();
	extra = {"load C over the older copy"};
	load(2);
	check(table.current == 4 && cache_file_find(names[1]) == 5, "lost the newer campaign copy");

	/* A difference far beyond the header must cost no extra reads at startup. */
	reset();
	extra = {"extend X and its copy"};
	const int size = sizeof(map) + 256 * 1024;
	assert(!truncate(paths[3], size) && !truncate(slots[3], size));
	restart();
	check(cache_file_find(names[3]) == 3, "lost an unchanged long copy");
	extra = {"change last byte of long X", "restart"};
	FILE *file = fopen(paths[3], "r+b");
	assert(file && !fseek(file, size - 1, SEEK_SET) && fputc(1, file) == 1 && !fclose(file));
	restart();
	check(cache_file_find(names[3]) == NONE, "last byte differs");
}

/* Shortest orders left for a decision, starting with A, B and X cached.
   A replacement of just the body keeps the length, header and checksum. */
static const std::map<std::string, std::string> left = {
	{"old campaign map", "change A body / restart"}, // Reading all copies and sources can cost 3 GB per start.
	{"old pack map", "change X body / restart"}, // An exchanged pack map would have to match even the checksum.
	{"last byte differs", "change last byte of long X / restart"}, // Startup stops at the header even on a long map.
	{"removed pack", "remove X / restart"}, // X is off the list and Y can take its slot.
	{"copy read failed", "replace X and miss copy header / restart"}, // This needs a replacement and a read error together.
	{"source read failed", "replace X and miss source header / restart"}, // The same coincidence can affect the source.
	{"held slot", "replace X / hold slot / restart / release / load X"}, // The game does not check again after release.
	{"unused data left after restart", "c..|"}, // Keeping the length lets the game keep later slots.
	{"short copy still occupies space", "shorten X copy / restart"}, // The length check already prevents its use.
	{"short source accepted", "shorten C by two equal words / load C"}, // The game's checksum still matches.
	{"retry limit", "C with persistent R / repair / C"}, // The game stops after three failures until it forgets the record.
};

/* Report new failures, changed orders and limits which no longer apply. */
static int report()
{
	if (failures == left)
	{
		printf("All %zu shortest orders match.\n", left.size());
		return 0;
	}
	for (auto &item : failures)
		if (!left.count(item.first) || left.at(item.first) != item.second)
			fprintf(stderr, "%s   %s\n", item.second.c_str(), item.first.c_str());
	for (auto &item : left)
		if (!failures.count(item.first))
			fprintf(stderr, "%s   no longer seen: %s\n", item.second.c_str(), item.first.c_str());
	return 1;
}

static void limits()
{
	reset();
	extra = {"C", "unrelated signal", "completion"};
	late = 2;
	load(2);
	check(!late && table.current != NONE, "wait for a delayed piece");
	inspect();

	for (int error : {'R', 'W', 'D', 'F'})
	{
		reset();
		extra = {std::string("C with persistent ") + char(error)};
		once = 0;
		fault = error;
		load(2);
		check(table.current == NONE && cache_copy_has_failed(names[2]) && copy_attempts == 3,
			"persistent error missed");
		fault = 0;
		extra.insert(extra.end(), {"repair", "C"});
		load(2);
		check(table.current != NONE, "retry limit");
		check(copy_attempts == 3, "retried after the failure limit");
		extra.insert(extra.end(), {"restart", "C"});
		restart();
		load(2);
		check(table.current != NONE, "level lost after restart");
		inspect();
	}
	reset();
	extra = {"replace X", "hold slot", "restart", "release", "load X"};
	map previous = original[3];
	original[3].header.build_version[0]++;
	put(paths[3], original[3]);
	held = 1;
	restart();
	held = 0;
	load(3);
	check(table.current == 3, "lost X after release");
	bool kept = table.files[3].header.build_version[0] == previous.header.build_version[0];
	check(!kept, "held slot");
	inspect(kept ? 3 : NONE, &previous);

	reset();
	extra = {"shorten C by two equal words", "load C"};
	assert(!truncate(paths[2], sizeof(map) - 8));
	load(2);
	check(table.current == NONE, "short source accepted");
}

static void play(const std::string &prefix)
{
	reset();
	for (char move : prefix)
	{
		moves += move;
		step(move);
	}
}

/* The first occupied slot is X. A single read error can affect
   either header. A changed body can reach the last pair of words. */
static void starts(const std::string &prefix)
{
	enum action { replace, body_only, remove_file, shorten };
	static const struct
	{
		const char *change, *rule;
		int id, fail_read;
		action what;
	} cases[] = {
		{"replace A", "changed campaign header kept", 0, 0, replace},
		{"replace X", "changed pack header kept", 3, 0, replace},
		{"change A body", "old campaign map", 0, 0, body_only},
		{"change X body", "old pack map", 3, 0, body_only},
		{"remove X", "removed pack", 3, 0, remove_file},
		{"shorten X copy", "short copy accepted", 3, 0, shorten},
		{"replace X and miss copy header", "copy read failed", 3, 1, replace},
		{"replace X and miss source header", "source read failed", 3, 2, replace}
	};
	for (auto &test : cases)
	{
		play(prefix);
		/* A request for Y may already have cleared X's header. */
		if (test.fail_read && cache_file_find(names[test.id]) == NONE)
			continue;
		extra = {test.change, "restart"};
		const int id = test.id;
		map previous = original[id];
		if (test.what == remove_file)
			assert(!unlink(paths[id]));
		else if (test.what == shorten)
			assert(!truncate(slots[3], sizeof(map) - 1));
		else
		{
			startup_read = test.fail_read;
			if (test.what == replace)
				original[id].header.build_version[0]++;
			original[id].data[24]++;
			original[id].data[28]++;
			put(paths[id], original[id]);
		}
		restart();
		check(!startup_read, "did not reach the failing read");
		bool kept = cache_file_find(names[id]) != NONE;
		check(!kept, test.rule);
		if (test.what == shorten)
			check(disk_size(3) <= (long)sizeof(s_cache_header), "short copy still occupies space");
		inspect(kept ? id : NONE, &previous);
		/* A removed pack is no longer offered. Its namesake needs the same slot. */
		int wanted = test.what == remove_file ? 4 : id;
		extra.push_back(std::string("load ") + "ABCXYM"[wanted]);
		load(wanted);
		check(table.current != NONE, "could not replace copy");
		inspect(kept ? id : NONE, &previous);
	}
}

static void waits(const std::string &prefix, int id)
{
	for (char error : std::string("RWDF"))
		for (int single = 0; single <= 1; single++)
		{
			play(prefix);
			once = single;
			extra = {std::string(once ? "once " : "always ") + error + " in " + "ABCXYM"[id]};
			fault = error;
			load(id);
			if (prefix.empty() && single)
				check(copy_attempts == 2, "one error should cost one retry");
			fault = 0;
			check(!once || table.current != NONE, "lost a level after a transient error");
			inspect();
		}
}

static void search(const char *choices, int depth, bool errors)
{
	std::vector<std::string> pending(1);
	std::unordered_set<std::string> seen;
	for (size_t at = 0; at < pending.size(); at++)
	{
		std::string prefix = pending[at];
		play(prefix);
		auto key = inspect();
		if ((int)prefix.size() == depth || !seen.insert(key).second)
			continue;
		for (char move : std::string(choices))
			pending.push_back(prefix + move);
		if (errors && prefix.find_first_of("RWD") == std::string::npos)
		{
			waits(prefix, 2);
			starts(prefix);
		}
	}
	printf("%zu states, %zu prefixes through %d steps with %s\n", seen.size(), pending.size(), depth, choices);
}

int main()
{
	packs();
	search("cC.RWD-|", 10, true);
	search("cyACXYM.-|", 7, false);
	search("c.CY|", 9, false);
	limits();
	boundaries();
	return report();
}
