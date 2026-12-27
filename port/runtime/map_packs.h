/* port/runtime/map_packs.h: what the search for a player's map packs
   (map_packs.c) and the look into one pack (map_pack_records.c) share.
   Include after the host's declarations. */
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
	PACK_LIST_IS_BAD,
	PACK_LACKS_MAP,
	PACK_MAP_IS_BAD,
	PACK_IS_OF_OTHER_VERSION,
	PACK_IS_OF_OTHER_DISC,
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
/* puts a line behind the others. From the first with no room on they are only counted */
void port_line_end(struct port_lines *lines, const struct port_line *line);
/* the ending of a word for so many */
const char *port_plural(int count);

/* ---- the packages ---- */

/* What the game gets for one map. Its name is made of the map's number, as in
   "t:\content\0001117d", and behind it lie the record, as patch.lvl, and the
   files of the pack's folder. That folder's own name would not do: the game ends
   a map's name at the first dot of the whole path (map_name_from_path,
   src/cache_copy_requests.cpp), and in a system link match the host sends the
   path to the others, where each player names folders as they like */
struct port_package
{
	char name[16];               /* its folder's name for the game */
	char folder[PORT_PATH_SIZE]; /* the pack's folder on the host */
	char patch[PORT_PATH_SIZE];  /* the file there with its record; empty for a package that the game is to refuse */
	long start;                  /* where the record begins in that file */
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

/* one of the shared map files of the player's own copy (port_shared_maps, map_pack_records.c), read once for a whole look */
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

/* a new package for the game, of the pack that is looked at; NULL without memory */
struct port_package *port_package_add(struct port_packs *found, const char *name, const char *folder);
/* Find an exact, case-sensitive match for the first LENGTH bytes of NAME, or return NULL. */
struct port_package *port_package_named(const struct port_packs *found, const char *name, size_t length);

/* Builds the game's packages from a pack's records and checks the bytes between them (map_pack_records.c).
   If the pack has content the search refuses, an extra empty package makes the game's menu report a problem.
   FILES: the names in its FOLDER. FAULT: what is known to be wrong with the folder already, or PACK_IS_GOOD. */
void port_pack_look(struct port_packs *found, const char *folder, const struct port_names *files,
	enum port_pack_fault fault);

#endif
