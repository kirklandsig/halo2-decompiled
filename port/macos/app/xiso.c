/* port/macos/app/xiso.c: copies every file out of the player's own Xbox disc image (XDVDFS) into a folder.
 *   xiso IMAGE FOLDER
 * IMAGE is the whole disc, or the game's partition alone. The name of each file goes to the standard output as its copy
 * begins. Files of the same name are overwritten. When something is wrong the last line says what and the status is 1. */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SECTOR 2048
#define VOLUME_SECTOR 32 /* the partition's description, counted from its start */
#define LARGEST_DIRECTORY (1 << 20)
#define DEEPEST_FOLDER 16

/* an entry of a directory: two links (2 bytes each), the first sector and the size in bytes (4 each), the attributes, the
   name's length, and the name */
#define ENTRY_SIZE 14
#define ENTRY_IS_FOLDER 0x10
#define NO_ENTRY 0xffff /* in the first link: the directory's unused end */

static FILE *image;
static uint64_t partition; /* where it starts in the image, in bytes */

static void fail(const char *what)
{
    fflush(stdout); /* the names so far, so that the reason is the last line where both go to one file */
    fprintf(stderr, "xiso: %s\n", what);
    exit(1);
}

static void read_at(uint64_t at, void *to, size_t size)
{
    if (fseeko(image, (off_t)at, SEEK_SET) != 0 || fread(to, 1, size, image) != size)
        fail("the image is cut short");
}

static unsigned le16(const unsigned char *p) { return p[0] | p[1] << 8; }
static uint32_t le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* Convert a sector within the partition to a byte offset in the image. */
static uint64_t sector_offset(uint32_t sector)
{
    return partition + (uint64_t)sector * SECTOR;
}

static void copy_file(uint64_t at, uint32_t size, const char *path)
{
    static unsigned char block[1 << 20];
    FILE *out = fopen(path, "wb");
    if (!out)
        fail("cannot write a file (is the disk full?)");
    while (size) {
        uint32_t part = size < sizeof block ? size : sizeof block;
        read_at(at, block, part);
        if (fwrite(block, 1, part, out) != part)
            fail("cannot write a file (is the disk full?)");
        at += part;
        size -= part;
    }
    if (fclose(out) != 0)
        fail("cannot write a file (is the disk full?)");
}

static void copy_directory(uint32_t sector, uint32_t size, const char *folder, int depth);

/* copies the file or the folder an entry stands for; room: the bytes of the directory from the entry on */
static void copy_entry(const unsigned char *entry, uint32_t room, const char *folder, int depth)
{
    char name[256], path[2048];
    unsigned length = entry[13];
    if (ENTRY_SIZE + length > room)
        fail("a directory is damaged");
    memcpy(name, entry + ENTRY_SIZE, length);
    name[length] = 0;
    if (!length || strlen(name) != length || strchr(name, '/') || !strcmp(name, ".") || !strcmp(name, ".."))
        fail("the image holds a name that is not a file name");
    /* the game and the app look for these in lower case */
    if (!strcasecmp(name, "maps") || !strcasecmp(name, "default.xbe") || !strcasecmp(name, "bink"))
        for (char *c = name; *c; c++)
            if (*c >= 'A' && *c <= 'Z')
                *c += 'a' - 'A';
    if ((size_t)snprintf(path, sizeof path, "%s/%s", folder, name) >= sizeof path)
        fail("a path is too long");

    uint32_t sector = le32(entry + 4), size = le32(entry + 8);
    if (entry[12] & ENTRY_IS_FOLDER) {
        if (mkdir(path, 0755) != 0 && errno != EEXIST)
            fail("cannot make a folder");
        copy_directory(sector, size, path, depth + 1);
    } else {
        printf("%s\n", path);
        copy_file(sector_offset(sector), size, path);
    }
}

/* Copy the directory and its contents into folder. Each entry in the directory tree has two links,
   one to names before its own and one to names after it. A link counts four-byte units from the start
   of the directory. Zero means no link. Reject a repeated link because a damaged tree can lead back
   to an entry we have already seen. */
static void copy_directory(uint32_t sector, uint32_t size, const char *folder, int depth)
{
    if (!size)
        return;
    if (depth > DEEPEST_FOLDER || size > LARGEST_DIRECTORY)
        fail("a directory is damaged");
    uint32_t units = size / 4, waiting_count = 0;
    unsigned char *table = malloc(size), *met = calloc(units + 1, 1);
    uint32_t *waiting = malloc((units + 1) * sizeof(*waiting)); /* links still to follow; each is met once, so all fit */
    if (!table || !met || !waiting)
        fail("out of memory");
    read_at(sector_offset(sector), table, size);

    met[0] = 1;
    waiting[waiting_count++] = 0;
    while (waiting_count) {
        uint32_t at = waiting[--waiting_count] * 4;
        const unsigned char *entry = table + at;
        if (at + ENTRY_SIZE > size)
            fail("a directory is damaged");
        if (le16(entry) == NO_ENTRY)
            continue;
        for (int side = 0; side < 2; side++) {
            unsigned link = le16(entry + 2 * side);
            if (!link)
                continue;
            if (link > units || met[link])
                fail("a directory is damaged");
            met[link] = 1;
            waiting[waiting_count++] = link;
        }
        copy_entry(entry, size - at, folder, depth);
    }
    free(waiting);
    free(met);
    free(table);
}

int main(int argc, char **argv)
{
    /* where the game's partition starts: an image of it alone, then the layouts of a whole disc */
    static const uint64_t places[] = {0, 0x18300000, 0xfd90000, 0x2080000};
    unsigned char volume[28]; /* the mark, then the first directory's sector and size */
    if (argc != 3)
        fail("usage: xiso IMAGE FOLDER");
    if (!(image = fopen(argv[1], "rb")))
        fail("cannot open the image");
    for (size_t i = 0; i < sizeof places / sizeof places[0]; i++) {
        if (fseeko(image, (off_t)(places[i] + VOLUME_SECTOR * SECTOR), SEEK_SET) != 0 ||
            fread(volume, 1, sizeof volume, image) != sizeof volume ||
            memcmp(volume, "MICROSOFT*XBOX*MEDIA", 20))
            continue;
        partition = places[i];
        if (mkdir(argv[2], 0755) != 0 && errno != EEXIST)
            fail("cannot make the folder");
        copy_directory(le32(volume + 20), le32(volume + 24), argv[2], 0);
        return 0;
    }
    fail("this is not an Xbox disc image");
}
