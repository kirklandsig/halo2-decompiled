/* Reads and describes the mappings below 4 GB (low_map.h). */
#define _GNU_SOURCE
#include "low_map.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FOUR_GB 0x100000000ul
/* Smaller parts of the Java runtime go without their names in the list of all ranges. */
#define NAMED_BYTES (16ul << 20)

/* Tells whether a file's name is the system's or the app's, so that it says nothing about the player. */
static int known_file(const char *path)
{
	static const char *const folders[] = {"/memfd:", "/dev/", "/system/", "/system_ext/", "/apex/", "/vendor/",
		"/product/", "/data/dalvik-cache/", "/data/misc/"};
	for (size_t i = 0; i < sizeof(folders) / sizeof(*folders); i++)
		if (!strncmp(path, folders[i], strlen(folders[i])))
			return 1;
	return 0;
}

/* Gives a mapping its name from the length bytes at from, cut to fit. "dalvik-" at the front marks a part of the Java
   runtime and is left out of the name. Letters that the report's filter would refuse become dashes. */
static void set_name(struct low_mapping *mapping, const char *from, size_t length)
{
	static const char java[] = "dalvik-";
	mapping->java = length >= sizeof(java) - 1 && !strncmp(from, java, sizeof(java) - 1);
	if (mapping->java)
	{
		from += sizeof(java) - 1;
		length -= sizeof(java) - 1;
	}
	if (length >= sizeof(mapping->name))
		length = sizeof(mapping->name) - 1;
	for (size_t i = 0; i < length; i++)
		mapping->name[i] = isalnum((unsigned char)from[i]) || strchr(" ()._", from[i]) ? from[i] : '-';
	mapping->name[length] = 0;
}

/* Names a mapping after the last column of its line: "[anon:NAME]", "[heap]", a file's path or nothing.
   Ignore a trailing " (deleted)". Memory files have this suffix in the mapping list.
   It tells us nothing about the name to show in the report.
   The length of NAME is that of the label less sizeof(anonymous): its closing zero counts for the bracket at the end. */
static void name_mapping(struct low_mapping *mapping, char *label)
{
	static const char anonymous[] = "[anon:", memory_file[] = "/memfd:", deleted[] = " (deleted)";
	static const char no_name[] = "memory without a name", some_file[] = "a file";
	size_t length = strlen(label), tail = sizeof(deleted) - 1;
	if (length > tail && !strcmp(label + length - tail, deleted))
		label[length -= tail] = 0;
	if (!length)
		set_name(mapping, no_name, sizeof(no_name) - 1);
	else if (!strncmp(label, anonymous, sizeof(anonymous) - 1))
		set_name(mapping, label + sizeof(anonymous) - 1, length - sizeof(anonymous));
	else if (label[0] == '[')
		set_name(mapping, label + 1, length - 2);
	else if (!known_file(label))
		set_name(mapping, some_file, sizeof(some_file) - 1);
	else if (!strncmp(label, memory_file, sizeof(memory_file) - 1))
		set_name(mapping, label + sizeof(memory_file) - 1, length - (sizeof(memory_file) - 1));
	else
	{
		const char *file = strrchr(label, '/') + 1;
		set_name(mapping, file, strlen(file));
	}
}

struct low_map low_map_read(void)
{
	struct low_map map = {NULL, 0};
	FILE *file = fopen("/proc/self/maps", "re");
	char *line = NULL;
	size_t size = 0;
	while (file && getline(&line, &size, file) > 0)
	{
		struct low_mapping mapping = {0};
		int label = 0;
		line[strcspn(line, "\n")] = 0;
		/* A line has the start and the end, the rights, three columns that are skipped, and the name, if there is one.
		   label is where the name begins in the line. */
		if (sscanf(line, "%lx-%lx %4s %*s %*s %*s %n", &mapping.start, &mapping.end, mapping.rights, &label) != 3 ||
			!label || mapping.start >= FOUR_GB)
			continue;
		struct low_mapping *more = realloc(map.mappings, (map.count + 1) * sizeof(*more));
		if (!more)
		{
			low_map_free(&map);
			break;
		}
		if (mapping.end > FOUR_GB)
			mapping.end = FOUR_GB;
		name_mapping(&mapping, line + label);
		map.mappings = more;
		map.mappings[map.count++] = mapping;
	}
	free(line);
	if (file)
		fclose(file);
	return map;
}

void low_map_free(struct low_map *map)
{
	free(map->mappings);
	*map = (struct low_map){NULL, 0};
}

static int shows_java_name(const struct low_mapping *mapping)
{
	return mapping->java && mapping->end - mapping->start >= NAMED_BYTES;
}

/* Tells whether the second mapping continues the range of the first in the list. */
static int same_range(const struct low_mapping *first, const struct low_mapping *second)
{
	if (first->end != second->start)
		return 0;
	if (!shows_java_name(first) && !shows_java_name(second))
		return 1;
	return first->java && second->java && !strcmp(first->name, second->name);
}

char *low_map_line(const struct low_map *map)
{
	char *text = NULL;
	size_t size = 0;
	FILE *out = open_memstream(&text, &size);
	if (!out)
		return NULL;
	fprintf(out, "port app: memory below 4 GB:");
	for (size_t i = 0; i < map->count; i++)
	{
		uintptr_t start = map->mappings[i].start;
		const char *name = shows_java_name(&map->mappings[i]) ? map->mappings[i].name : NULL;
		for (; i + 1 < map->count && same_range(&map->mappings[i], &map->mappings[i + 1]); i++)
			if (shows_java_name(&map->mappings[i + 1]))
				name = map->mappings[i + 1].name;
		fprintf(out, " %lx+%lx", (unsigned long)start, (unsigned long)(map->mappings[i].end - start));
		if (name)
			fprintf(out, "(%s)", name);
	}
	fprintf(out, "%s\n", map->count ? "" : " unknown");
	if (fclose(out))
	{
		free(text);
		return NULL;
	}
	return text;
}
