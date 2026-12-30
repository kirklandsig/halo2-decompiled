/* The port loads the physics library's start-up values from the player's own executable.
   Start at load_startup_values, at the end of the file, which runs before main. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#include <strings.h>
#endif
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../runtime/disc_files.h"

/* A Windows build takes the C headers above from port/runtime/windows. They lead to the runtime's host layer. */

/* The values, under the names that the game's code has for them (src/physics_library/base/physlib_solver_startup.cpp and
   src/physics_library/base/physlib_solver_startup_values.cpp). The number in a name is the value's address in the player's executable.
   The physics library checks the text at g_46fbf0 when its solver first runs. It uses g_415440, g_415444, g_415448 and
   g_445470 for the check. g_415460 and g_4154d8 are its two error messages. */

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

/* The length in bytes of the game's own executable, and of one row of its section table.
   read_table refuses a file of any other length. */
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

/* Opens a file of the player's copy, which is a folder or the image of the disc. The letters' case does not matter in the
   name, as in the runtime's mapping of the game's own names (port/runtime/paths.c): a copy on a file system that tells them
   apart may have DEFAULT.XBE. Returns 0, or -1 with errno set. */
static int open_in_copy(const char *copy, const char *name, struct port_disc_file *file)
{
    size_t length = strlen(copy);
    char *path = malloc(length + strlen(name) + 2);
    struct port_disc_folder *folder;
    const char *entry;
    int answer, error;
    if (!path)
        return -1;
    memcpy(path, copy, length);
    path[length] = '/';
    strcpy(path + length + 1, name);
    answer = port_disc_open(path, file);
    error = errno;
    folder = answer != 0 && error == ENOENT ? port_disc_folder_open(copy) : NULL;
    while (folder && answer != 0 && (entry = port_disc_folder_next(folder)) != NULL)
        if (strcasecmp(entry, name) == 0) {
            strcpy(path + length + 1, entry); /* as long as the name */
            answer = port_disc_open(path, file);
            error = errno;
        }
    if (folder)
        port_disc_folder_close(folder);
    free(path);
    errno = error;
    return answer;
}

static int open_executable(struct port_disc_file *file)
{
    const char *path = getenv("HALO2_PORT_XBE");
    const char *copy;
    if (path)
        return port_disc_open(path, file);
    copy = getenv("HALO2_PORT_DRIVE_D");
    if (!copy || !*copy) {
        errno = ENOENT;
        return -1;
    }
    return open_in_copy(copy, "default.xbe", file);
}

static int read_at(const struct port_disc_file *file, uint32_t offset, void *out, size_t size)
{
    if (offset > executable_size || size > executable_size - offset)
        return 0;
    return port_disc_read(file, offset, out, size) == (long)size;
}

/* Reads the executable's section table into *table, which has to be empty before.
   Returns 1, or 0 if the file is not one this loader can read: it has another length or signature, or a place in it
   does not fit the headers, the file or the loaded program. The caller frees table->rows in both cases.
   The numbers added to header and row are offsets in bytes. image_header is held against the least size that an image
   header has. */
static int read_table(const struct port_disc_file *file, struct section_table *table)
{
    unsigned char header[0x124];
    if (file->size != executable_size ||
        !read_at(file, 0, header, sizeof header) || memcmp(header, "XBEH", 4))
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
    if (!table->rows || !read_at(file, offset, table->rows, bytes))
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

/* Finds where an address of the loaded program lies in the file, and how many bytes can be read from there.
   A read must fit both the virtual range and the stored part of one section, and end before another section begins.
   Returns 1 with the place in *span, or 0 if no section stores the address or two sections hold it. */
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

static int read_value(const struct port_disc_file *file, const struct section_table *table, uint32_t address, void *out, size_t size)
{
    struct file_span span;
    return file_span(table, address, &span) && size <= span.size && read_at(file, span.offset, out, size);
}

static char *read_text(const struct port_disc_file *file, const struct section_table *table, uint32_t address)
{
    struct file_span span;
    unsigned char block[256];
    if (!file_span(table, address, &span))
        return NULL;
    for (uint32_t pos = 0; pos < span.size;) {
        size_t n = span.size - pos;
        if (n > sizeof block)
            n = sizeof block;
        if (!read_at(file, span.offset + pos, block, n))
            return NULL;
        const unsigned char *end = memchr(block, 0, n);
        if (end) {
            size_t length = pos + (size_t)(end - block) + 1;
            char *text = malloc(length);
            if (text && read_at(file, span.offset, text, length) && memchr(text, 0, length) == text + length - 1)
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

/* Runs before main. Reads all the values and sets them only if every one was read.
   Otherwise leaves them alone, sets values_missing and writes a line to standard error.
   Priority 200 puts it before data_folder_start in port/link/data_folder.c, which has 210 and asks for the result. */
static void __attribute__((constructor(200))) load_startup_values(void)
{
    unsigned char fixed[sizeof g_415440 + sizeof g_415444 + sizeof g_415448 +
                        sizeof g_415460 + sizeof g_4154d8 + sizeof g_445470];
    unsigned char pointer[4];
    struct section_table table = {0};
    size_t used = 0;
    char *text = NULL;
    struct port_disc_file file;
    int opened = open_executable(&file) == 0, error = errno;
    int ok = opened && read_table(&file, &table);
    for (size_t i = 0; ok && i < sizeof fields / sizeof fields[0]; ++i) {
        ok = read_value(&file, &table, fields[i].address, fixed + used, fields[i].size);
        used += fields[i].size;
    }
    if (ok && read_value(&file, &table, 0x46fbf0, pointer, sizeof pointer))
        text = read_text(&file, &table, word(pointer));
    free(table.rows);
    if (opened)
        port_disc_close(&file);
    if (!text) {
        values_missing = opened ? 3 : error == ENOENT || error == ENOTDIR ? 1 : 2;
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
