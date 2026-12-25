/* port/macos/app/xiso.c: copy the files out of an Xbox disc image (XDVDFS) the player owns.
 *   xiso IMAGE FOLDER
 * Takes a plain image of the game partition or a whole-disc one. */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SECTOR 2048

static FILE *image;
static uint64_t partition;

static void fail(const char *what)
{
    fprintf(stderr, "xiso: %s\n", what);
    exit(1);
}

static void read_at(uint64_t at, void *to, size_t size)
{
    if (fseeko(image, (off_t)at, SEEK_SET) != 0 || fread(to, 1, size, image) != size)
        fail("the image is cut short");
}

static uint32_t le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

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

static void directory(uint32_t sector, uint32_t size, const char *folder, int depth);

/* one node of a directory's tree; `left` and `right` count in four bytes from the directory's start */
static void entry(const unsigned char *table, uint32_t size, uint32_t at, const char *folder, int depth, int *nodes)
{
    if (at + 14 > size || ++*nodes > 4096)
        fail("a directory is damaged");
    const unsigned char *e = table + at;
    unsigned left = e[0] | e[1] << 8, right = e[2] | e[3] << 8, length = e[13];
    if (left == 0xffff)
        return;
    if (at + 14 + length > size)
        fail("a directory is damaged");
    char name[256], path[2048];
    memcpy(name, e + 14, length);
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
    if (left)
        entry(table, size, left * 4, folder, depth, nodes);
    if (e[12] & 0x10) {
        if (mkdir(path, 0755) != 0 && errno != EEXIST)
            fail("cannot make a folder");
        directory(le32(e + 4), le32(e + 8), path, depth + 1);
    } else {
        printf("%s\n", path);
        copy_file(partition + (uint64_t)le32(e + 4) * SECTOR, le32(e + 8), path);
    }
    if (right)
        entry(table, size, right * 4, folder, depth, nodes);
}

static void directory(uint32_t sector, uint32_t size, const char *folder, int depth)
{
    if (!size)
        return;
    if (depth > 16 || size > 1 << 20)
        fail("a directory is damaged");
    unsigned char *table = malloc(size);
    int nodes = 0;
    if (!table)
        fail("out of memory");
    read_at(partition + (uint64_t)sector * SECTOR, table, size);
    entry(table, size, 0, folder, depth, &nodes);
    free(table);
}

int main(int argc, char **argv)
{
    static const uint64_t places[] = {0, 0x18300000, 0xfd90000, 0x2080000};
    unsigned char volume[28];
    if (argc != 3)
        fail("usage: xiso IMAGE FOLDER");
    if (!(image = fopen(argv[1], "rb")))
        fail("cannot open the image");
    for (unsigned i = 0; i < 4; i++) {
        if (fseeko(image, (off_t)(places[i] + 32 * SECTOR), SEEK_SET) != 0 ||
            fread(volume, 1, sizeof volume, image) != sizeof volume ||
            memcmp(volume, "MICROSOFT*XBOX*MEDIA", 20))
            continue;
        partition = places[i];
        if (mkdir(argv[2], 0755) != 0 && errno != EEXIST)
            fail("cannot make the folder");
        directory(le32(volume + 20), le32(volume + 24), argv[2], 0);
        return 0;
    }
    fail("this is not an Xbox disc image");
}
