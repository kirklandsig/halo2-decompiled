/* port/runtime/map_packs.h: what the search for a player's map packs
   (map_packs.c) and the look into one pack share. The look has three files:
   map_pack_records.c reads the lists of a pack, map_pack_maps.c a map's own
   file, and map_pack_entries.c a patch_v3.lvl in a form that the game does
   not know. Include after the host's declarations. */
#ifndef PORT_RUNTIME_MAP_PACKS_H
#define PORT_RUNTIME_MAP_PACKS_H

#define PORT_PATH_SIZE 1024
#define PORT_PATCH_NAME "patch.lvl"
#define PORT_PATCHES_NAME "patch_v3.lvl"

/* the menu's list has 50 places, and the disc's own maps take 12 */
#define PACK_PLACES 38

/* what can be wrong with a pack. Of several faults the player hears of the first in this list */
enum port_pack_fault
{
	PACK_IS_TOO_DEEP,
	PACK_IS_PACKED,
	PACK_LACKS_LIST,
	PACK_IS_SHUT,
	PACK_LIST_IS_BAD,     /* patch.lvl or patch_v3.lvl is damaged */
	PACK_LIST_IS_UNKNOWN, /* one of them is in a form that the game does not know, and none was found damaged */
	PACK_LACKS_MAP,
	PACK_MAP_IS_BAD,
	PACK_IS_OF_OTHER_VERSION,
	PACK_IS_OF_OTHER_DISC,
	PACK_MAP_IS_LEFT_OUT, /* there is no record for one of its maps, and none could be made */
	PACK_HAS_NO_PLACE,
	PACK_IS_GOOD
};

/* keeps of two faults the one that the player hears of */
void port_blame(enum port_pack_fault *fault, enum port_pack_fault found);

/* ---- files and folders ---- */

/* the names in a folder, in the order of their letters */
struct port_names
{
	char **names;
	int count;
};

/* Lists the names in a folder in sorted order, leaving out those beginning with a dot.
   Returns an empty list if the folder is missing or cannot be opened. */
struct port_names port_names_in(const char *folder);
/* those of a folder's NAMES that are map files, in a list of their own */
struct port_names port_maps_among(const struct port_names *names, const char *folder);
void port_names_free(struct port_names *names);
/* puts "FOLDER/NAME" into PATH; 0 when it does not fit */
int port_join(char *path, const char *folder, const char *name);
int port_is_folder(const char *path);
/* Finds NAME among NAMES without regard to case. Returns 1 and writes
   the path into PATH with the spelling used in FOLDER if the first match
   fits and is not a folder. Returns 0 otherwise. */
int port_file_among(const struct port_names *names, const char *folder, const char *name, char *path);

/* ---- the log's lines ----

   They have numbers and plain words, so that a player's report answers a
   helper's questions. A folder's name stands at the end of a line alone: a
   report leaves out what follows one (windows/report.c, linux/check-pc.sh,
   android/app/java/Report.java). */

/* whole lines for the log, and how many more there was no room for */
struct port_lines
{
	char text[16384];
	size_t length;
	int left_out;
};

/* one line as it grows; a folder's whole path fits into it */
struct port_line
{
	char text[PORT_PATH_SIZE + 1024];
	size_t length;
};

/* adds words to a line, as far as they fit */
#define LINE_ADD(line, ...) \
	port_line_grown((line), snprintf((line)->text + (line)->length, sizeof((line)->text) - (line)->length, __VA_ARGS__))
void port_line_grown(struct port_line *line, int length);
/* Append a line. Once a line no longer fits, count it and all subsequent lines without storing them. */
void port_line_end(struct port_lines *lines, const struct port_line *line);
/* the ending of a word for so many */
const char *port_plural(int count);

/* ---- the packages ---- */

/* What the game gets for one map. The game uses the map number as a folder name,
   as in "t:\content\0001117d". The game sees the record as patch.lvl in that folder,
   alongside the pack's files. The pack folder's actual name would not do: the game ends
   a map's name at the first dot of the whole path (map_name_from_path,
   src/maps/cache_copy_requests.cpp), and in a system link match the host sends the
   path to the others, where each player names folders as they like */
struct port_package
{
	char name[16];               /* its folder's name for the game */
	char folder[PORT_PATH_SIZE]; /* the pack's folder on the host */
	char patch[PORT_PATH_SIZE];  /* the host file the game opens as patch.lvl. Empty if the game is to refuse the package.
	                                A made record uses the path of patch_v3.lvl because the game needs a path. */
	long start;                  /* the record's byte offset in the file, or zero for a made record */
	unsigned char *made;         /* PATCH_BYTES that the port makes and gives the game in place of the file's bytes.
	                                NULL if the record comes from the file. */
	int pack;                    /* the number of its pack in the log */
	int has_map;                 /* the map's file is there */
	int hidden, placed, no_place; /* what it was counted as in port_packs */
};

/* who looks for packs */
enum port_packs_asker
{
	ASKED_BY_START, /* for the pack of a kept copy: the log hears nothing */
	ASKED_BY_CHECK, /* the look at the player's files, for the log: there is no game yet, and no list of its maps */
	ASKED_BY_GAME   /* the game's own search, with that list at hand */
};

/* one of the shared map files of the player's own copy (port_shared_maps, map_pack_maps.c).
   The search reads its timestamp at most once and compares it with each map's requirements. */
#define SHARED_MAPS 3
struct port_shared_map
{
	int asked, there; /* THERE: it can be read */
	uint64_t made;    /* when it was made */
};

/* one look for packs: the packages for the game, and the log's lines on them */
struct port_packs
{
	struct port_package *packages;
	int count, room;
	enum port_packs_asker asker;
	int packs, refused;               /* total packs and packs that need an extra package for the game to refuse.
                                      The game still gets their qualifying maps. */
	int maps, good, hidden, no_place; /* the maps passed to the game, and what becomes of them */
	int placed;                       /* how many of the menu's free places they take */
	struct port_shared_map shared[SHARED_MAPS];
	struct port_lines faults, facts;
};

/* a file's length in bytes; 0 if it cannot be looked at */
unsigned long long port_file_length(const char *path);

/* a new package for the game, of the pack that is looked at; NULL without memory */
struct port_package *port_package_add(struct port_packs *found, const char *name, const char *folder);
/* Find an exact, case-sensitive match for the first LENGTH bytes of NAME, or return NULL. */
struct port_package *port_package_named(const struct port_packs *found, const char *name, size_t length);

/* ---- a pack's lists (map_pack_records.c) ---- */

/* a pack's patch.lvl or patch_v3.lvl */
struct port_pack_list
{
	char path[PORT_PATH_SIZE];
	unsigned char *bytes;
	long length;    /* -1: allocation fails or the file cannot be opened */
	int is_later;   /* it is patch_v3.lvl, which may have several records */
	const char *log_prefix; /* what the log says in front of a place in it */
};

static inline unsigned long port_word_at(const unsigned char *bytes)
{
	return bytes[0] | (unsigned long)bytes[1] << 8 | (unsigned long)bytes[2] << 16 | (unsigned long)bytes[3] << 24;
}

/* Builds the game's packages from a pack's records, and makes records for the maps of a patch_v3.lvl that the game cannot
   read. An extra empty package makes the game's menu report a problem in three cases: the pack gives no record, a record in
   patch_v3.lvl names a map file that is missing and the map has no package yet, or a damaged list leaves a map without a
   record.
   FILES: the names in its FOLDER. FAULT: what is known to be wrong with the folder already, or PACK_IS_GOOD. */
void port_pack_look(struct port_packs *found, const char *folder, const struct port_names *files,
	enum port_pack_fault fault);
/* Checks the words and the numbers of a record that the port makes: the map's number, the names and descriptions, the
   flags and the teams. Returns NULL if all are as the game has them, else which is not, for the log. */
const char *port_record_wrong(const unsigned char *record);
/* gives such a record the type, the kind and the sum that the game checks */
void port_record_finish(unsigned char *record);

/* ---- a map's own file (map_pack_maps.c) ---- */

/* Adds the results of checking the map file and its header to the log line.
   Returns PACK_IS_GOOD if the checks pass or the highest-priority fault
   otherwise. As on the console, the menu can list an unplayable map. */
enum port_pack_fault port_say_map(struct port_packs *found, struct port_line *line, const char *path);
/* the map's number, as its own file says it; 0 where it does not */
unsigned long port_map_number(const char *path);
/* Makes a map's record of what its own file says for the menu. RECORD has room for PATCH_BYTES. Returns NULL, or for the
   log the check that failed. */
const char *port_record_of_map(const char *path, unsigned char *record);

/* ---- a patch_v3.lvl in a form that the game does not know (map_pack_entries.c) ---- */

/* one of the map files in a pack's folder */
struct port_pack_map
{
	const char *name;     /* the file's */
	int has_record;       /* a record of the pack names it, or one was made for it */
	unsigned long number; /* the map's own number, or 0 if unchecked or unavailable */
	long place;           /* where its path begins in patch_v3.lvl; -1: no path there leads to it */
	long number_offset;   /* byte offset of the map number from the start of the path, or 0 if not found */
};

/* Looks for the path and the number of each map in the list, fills in PLACE and NUMBER_OFFSET of each map, and says them in
   the log with the list's first numbers. The caller has filled in NAME and NUMBER. Whoever reads a player's report can tell
   the file's form from these lines. Returns 1 if the nearest occurrence of a map's number after the start of
   its selected path is at the expected offset and the list ends before the record is complete. Otherwise returns 0. */
int port_entries_find(struct port_packs *found, const struct port_pack_list *list, struct port_pack_map *maps, int count);
/* How many bytes of a map's entry in the list are those of the map's own RECORD, from the names on up to the first that
   differs. A whole record has PATCH_BYTES - PATCH_NAMES of them. -1 without an entry. For the log. */
long port_entry_same(const struct port_pack_list *list, const struct port_pack_map *map, const unsigned char *record);
/* Makes a record from the list entry for the map at the given array index.
   Call port_entries_find first. RECORD has room for PATCH_BYTES.
   Returns NULL on success or the failed check for the log. */
const char *port_record_of_entry(const struct port_pack_list *list, const struct port_pack_map *maps, int count, int map_index,
	unsigned char *record);

#endif
