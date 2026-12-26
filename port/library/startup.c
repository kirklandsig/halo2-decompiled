/* The port loads the physics library's start-up values from the player's own executable. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64 /* a file may have a date after 2038 */
#include <dirent.h>
#include <strings.h>
#endif
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* A Windows build reads these headers as the runtime's host layer (port/runtime/windows), which has
   open, pread and fstat over the C library, O_NONBLOCK and S_ISREG, and memchr. It has no open
   relative to a folder, so open_in_folder below has a Windows form of its own. */

#define g_415440 __identifier("?g_415440@@3JA")
#define g_415444 __identifier("?g_415444@@3PADA")
#define g_415448 __identifier("?g_415448@@3PADA")
#define g_415460 __identifier("?g_415460@@3PADA")
#define g_4154d8 __identifier("?g_4154d8@@3PADA")
#define g_445470 __identifier("?g_445470@@3KA")
#define g_46fbf0 __identifier("?g_46fbf0@@3PADA")

extern int32_t g_415440;
extern char g_415444[4], g_415448[64], g_415460[120], g_4154d8[64];
extern uint32_t g_445470;
extern char *g_46fbf0;

enum { executable_size = 4861952, section_size = 56 };
struct section_table {
    unsigned char *rows;
    uint32_t count;
};

struct file_span {
    uint32_t offset;
    uint32_t size;
};

static uint32_t word(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

#ifdef _WIN32
/* The name joined to the folder's: a folder that is missing, or is a file, opens nothing either way. */
static int open_in_folder(const char *folder, const char *name)
{
    size_t length = strlen(folder), size = strlen(name) + 1;
    char *path = malloc(length + 1 + size);
    int fd;
    if (!path)
        return -1;
    memcpy(path, folder, length);
    path[length] = '/';
    memcpy(path + length + 1, name, size);
    fd = open(path, O_RDONLY | O_CLOEXEC);
    free(path);
    return fd;
}
#else
/* The letters' case does not matter in a name, as in the runtime's mapping of the game's own names
   (port/runtime/paths.c): a copy on a file system that tells them apart may have DEFAULT.XBE. */
static int open_in_folder(const char *folder, const char *name)
{
    int fd, error, dir = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR *list;
    if (dir < 0)
        return -1;
    fd = openat(dir, name, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    error = errno;
    list = fd < 0 && error == ENOENT ? fdopendir(dir) : NULL;
    if (!list) {
        close(dir);
        errno = error;
        return fd;
    }
    for (struct dirent *entry; fd < 0 && (entry = readdir(list)) != NULL;)
        if (strcasecmp(entry->d_name, name) == 0) {
            fd = openat(dir, entry->d_name, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
            error = errno;
        }
    closedir(list);
    errno = error;
    return fd;
}
#endif

static int open_executable(void)
{
    const char *path = getenv("HALO2_PORT_XBE");
    const char *drive;
    if (path)
        return open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    drive = getenv("HALO2_PORT_DRIVE_D");
    if (!drive || !*drive) {
        errno = ENOENT;
        return -1;
    }
    return open_in_folder(drive, "default.xbe");
}

static int read_at(int fd, uint32_t offset, void *out, size_t size)
{
    unsigned char *p = out;
    if (offset > executable_size || size > executable_size - offset)
        return 0;
    while (size) {
        ssize_t n = pread(fd, p, size, (off_t)offset);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return 0;
        offset += (uint32_t)n;
        p += n;
        size -= (size_t)n;
    }
    return 1;
}

static int read_table(int fd, struct section_table *table)
{
    struct stat info;
    unsigned char header[0x124];
    if (fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_size != executable_size ||
        !read_at(fd, 0, header, sizeof header) || memcmp(header, "XBEH", 4))
        return 0;

    uint32_t base = word(header + 0x104), headers = word(header + 0x108);
    uint32_t image = word(header + 0x10c), count = word(header + 0x11c);
    uint32_t image_header = word(header + 0x110), address = word(header + 0x120);
    if (image_header < 0x178 || image_header > headers || headers > executable_size || headers > image ||
        (uint64_t)base + image > (UINT64_C(1) << 32) || address < base)
        return 0;
    uint32_t offset = address - base;
    if (offset < image_header || offset > headers || !count || count > (headers - offset) / section_size)
        return 0;

    size_t bytes = count * section_size;
    table->rows = malloc(bytes);
    if (!table->rows || !read_at(fd, offset, table->rows, bytes))
        return 0;
    table->count = count;
    for (uint32_t i = 0; i < count; ++i) {
        const unsigned char *row = table->rows + i * section_size;
        uint32_t va = word(row + 4), memory = word(row + 8);
        uint32_t raw = word(row + 12), stored = word(row + 16);
        if (raw > executable_size || stored > executable_size - raw || (stored && raw < headers) ||
            (memory && (va < base || va - base < headers || (uint64_t)(va - base) + memory > image)))
            return 0;
    }
    return 1;
}

/* A read must fit both the virtual range and the stored part of one section. */
static int file_span(const struct section_table *table, uint32_t address, struct file_span *span)
{
    uint64_t next = UINT64_C(1) << 32;
    span->size = 0;
    for (uint32_t i = 0; i < table->count; ++i) {
        const unsigned char *row = table->rows + i * section_size;
        uint32_t start = word(row + 4), memory = word(row + 8);
        if (!memory)
            continue;
        if (start > address) {
            if (start < next)
                next = start;
            continue;
        }
        uint32_t delta = address - start;
        if (delta < memory) {
            uint32_t stored = word(row + 16);
            if (span->size || delta >= stored)
                return 0;
            span->offset = word(row + 12) + delta;
            span->size = (stored < memory ? stored : memory) - delta;
        }
    }
    if (span->size > next - address)
        span->size = (uint32_t)(next - address);
    return span->size != 0;
}

static int read_value(int fd, const struct section_table *table, uint32_t address, void *out, size_t size)
{
    struct file_span span;
    return file_span(table, address, &span) && size <= span.size && read_at(fd, span.offset, out, size);
}

static char *read_text(int fd, const struct section_table *table, uint32_t address)
{
    struct file_span span;
    unsigned char block[256];
    if (!file_span(table, address, &span))
        return NULL;
    for (uint32_t pos = 0; pos < span.size;) {
        size_t n = span.size - pos;
        if (n > sizeof block)
            n = sizeof block;
        if (!read_at(fd, span.offset + pos, block, n))
            return NULL;
        const unsigned char *end = memchr(block, 0, n);
        if (end) {
            size_t length = pos + (size_t)(end - block) + 1;
            char *text = malloc(length);
            if (text && read_at(fd, span.offset, text, length) && memchr(text, 0, length) == text + length - 1)
                return text;
            free(text);
            return NULL;
        }
        pos += (uint32_t)n;
    }
    return NULL;
}

struct field {
    uint32_t address;
    void *destination;
    size_t size;
};

#define FIELD(id) { 0x##id, &g_##id, sizeof g_##id }
static const struct field fields[] = {
    FIELD(415440), FIELD(415444), FIELD(415448), FIELD(415460), FIELD(4154d8), FIELD(445470)
};
#undef FIELD

/* Why the values were not found, 0 when they were: 1, the file is not there; 2, it cannot be opened;
   3, it is not one this loader can read. Every level and match then stops as it begins, long after the
   start, so port/link/data_folder.c asks this and tells the player before the game's menus come. */
static int values_missing;

int port_startup_values_missing(void);
int port_startup_values_missing(void)
{
    return values_missing;
}

static void __attribute__((constructor(200))) load_startup_values(void)
{
    unsigned char fixed[sizeof g_415440 + sizeof g_415444 + sizeof g_415448 +
                        sizeof g_415460 + sizeof g_4154d8 + sizeof g_445470];
    unsigned char pointer[4];
    struct section_table table = {0};
    size_t used = 0;
    char *text = NULL;
    int fd = open_executable(), error = errno;
    int ok = fd >= 0 && read_table(fd, &table);
    for (size_t i = 0; ok && i < sizeof fields / sizeof fields[0]; ++i) {
        ok = read_value(fd, &table, fields[i].address, fixed + used, fields[i].size);
        used += fields[i].size;
    }
    if (ok && read_value(fd, &table, 0x46fbf0, pointer, sizeof pointer))
        text = read_text(fd, &table, word(pointer));
    free(table.rows);
    if (fd >= 0 && close(fd) != 0) {
        free(text);
        text = NULL;
    }
    if (!text) {
        values_missing = fd >= 0 ? 3 : error == ENOENT || error == ENOTDIR ? 1 : 2;
        fputs("Physics library start-up values were not found. Set HALO2_PORT_XBE.\n", stderr);
        return;
    }
    used = 0;
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; ++i) {
        memcpy(fields[i].destination, fixed + used, fields[i].size);
        used += fields[i].size;
    }
    g_46fbf0 = text;
}
