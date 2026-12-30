/* port/runtime/disc_files.c: the files of the player's own copy of the game,
   drive d:, in a folder or in the image of the disc (disc_files.h).

   Start at disc_behind: it says whether a path lies in the image that
   HALO2_PORT_DRIVE_D names. The first path that does has the image's list of
   files read (disc_image.c), which is kept. Where the setting names a folder,
   each call here is the host's own.

   Each file that is opened gets a descriptor of its own on the image. A new
   open by name fails if the image's length or the checksum of the sector
   that names its root folder changes. So a drive that was
   pulled out and put back works again, as with a folder, and threads that
   read different files do not wait for each other. */

#ifdef _WIN32
#include "host_windows.h" /* the same calls on Windows */
#else
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
#define _TIME_BITS 64 /* a file may have a date after 2038 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "disc_files.h"
#include "disc_image.h"
#include "host_settings.h"

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 0
#endif

#define DRIVE_SETTING "HALO2_PORT_DRIVE_D"

/* ---- the disc in the drive ---- */

struct disc
{
	struct port_disc_image image;
	char name[]; /* as the setting has it, without slashes at its end */
};

/* Under the lock: the last name cached and its image, or NULL if no image
   opened. A failed stat leaves the cache unchanged.
   An image is kept for as long as the program runs: another
   thread may still read its list after the setting has changed. */
static pthread_mutex_t drive_lock = PTHREAD_MUTEX_INITIALIZER;
static char *drive_name;
static struct disc *drive_disc;

#ifdef _WIN32
static int is_slash(char letter) { return letter == '/' || letter == '\\'; }
#else
static int is_slash(char letter) { return letter == '/'; }
#endif

/* whether a path begins with these letters, either kind of slash for the other on Windows */
static int begins_with(const char *path, const char *start, size_t length)
{
	size_t i;
	for (i = 0; i < length && path[i] && (path[i] == start[i] || (is_slash(path[i]) && is_slash(start[i]))); i++)
		;
	return i == length;
}

/* A name with this prefix refers to a descriptor the app has already opened. */
static int is_handed_over(const char *name)
{
	return strncmp(name, PORT_DISC_DESCRIPTOR, sizeof(PORT_DISC_DESCRIPTOR) - 1) == 0;
}

/* The disc of an image of this name; NULL where it names none. known tells
   whether that will stay so: something that is not there may still come. */
static struct disc *read_disc(const char *name, int *known)
{
	static char why[PORT_DISC_WHY]; /* (under the lock; port/link/first_start.c tells the player) */
	struct stat status;
	struct disc *disc;
	const int handed_over = is_handed_over(name);
	*known = 1;
	if (!handed_over && stat(name, &status) != 0)
		*known = 0;
	if (!handed_over && (!*known || !S_ISREG(status.st_mode)))
		return NULL;
	disc = malloc(sizeof(*disc) + strlen(name) + 1);
	if (disc && port_disc_image_open(&disc->image, name, why, sizeof(why)) == PORT_DISC_IS)
	{
		strcpy(disc->name, name);
		return disc;
	}
	free(disc);
	return NULL;
}

/* the disc of the image that the drive's setting names in its first LENGTH letters, or NULL */
static struct disc *disc_in_drive(const char *setting, size_t length)
{
	struct disc *disc = NULL;
	pthread_mutex_lock(&drive_lock);
	if (drive_name && strlen(drive_name) == length && memcmp(drive_name, setting, length) == 0)
		disc = drive_disc;
	else
	{
		char *name = malloc(length + 1);
		int known = 0;
		if (name)
		{
			memcpy(name, setting, length);
			name[length] = 0;
			disc = read_disc(name, &known);
		}
		if (known)
		{
			free(drive_name);
			drive_name = name;
			drive_disc = disc;
		}
		else
			free(name);
	}
	pthread_mutex_unlock(&drive_lock);
	return disc;
}

/* Return the image configured for d: if PATH names it or a file within it,
   otherwise NULL. For a path under the configured drive, set *REST to the
   suffix after the drive path before checking whether the drive is an image. */
static const struct disc *disc_behind(const char *path, const char **rest)
{
	const char *setting = port_setting(DRIVE_SETTING);
	size_t length = setting ? strlen(setting) : 0;
	while (length > 1 && is_slash(setting[length - 1]))
		length--;
	if (!length || !begins_with(path, setting, length) || (path[length] && !is_slash(path[length])))
		return NULL;
	*rest = path + length;
	return disc_in_drive(setting, length);
}

int port_disc_in_image(const char *path)
{
	const char *rest;
	return disc_behind(path, &rest) != NULL;
}

#ifdef PORT_APP
/* Lets the image go when an app stops the game. All its threads have ended, and the next start reads the image anew. */
void port_app_disc_close(void)
{
	if (drive_disc)
		port_disc_image_close(&drive_disc->image);
}
#endif

/* ---- the names in an image ---- */

/* The rest of a path as the image writes a name: with one slash between two
   parts, none at an end, and "." and ".." followed, never above the disc's
   top. 0 for one that is longer than any name there. */
static int name_within(const char *rest, char *name)
{
	size_t length = 0;
	while (*rest)
	{
		size_t part = 0;
		if (is_slash(*rest))
		{
			rest++;
			continue;
		}
		while (rest[part] && !is_slash(rest[part]))
			part++;
		if (part == 2 && rest[0] == '.' && rest[1] == '.')
			while (length && name[--length] != '/')
				;
		else if (part != 1 || rest[0] != '.')
		{
			if (length + 1 + part >= PORT_DISC_NAME)
				return 0;
			if (length)
				name[length++] = '/';
			memcpy(name + length, rest, part);
			length += part;
		}
		rest += part;
	}
	name[length] = 0;
	return 1;
}

/* Return the path relative to FOLDER ("" for the disc root), or NULL if FILE is outside it. */
static const char *name_behind(const char *file, const char *folder)
{
	const size_t length = strlen(folder);
	if (!length)
		return file;
	return strncasecmp(file, folder, length) == 0 && file[length] == '/' ? file + length + 1 : NULL;
}

/* A folder is either the root or the start of at least one file's path. */
static int is_folder_within(const struct port_disc_image *image, const char *name)
{
	size_t i;
	for (i = 0; i < image->count && !name_behind(image->files[i].name, name); i++)
		;
	return i < image->count || !*name;
}

/* Return the file or NULL and tell the caller whether the path names a folder.
   Keep the normalized name for directory searches. If it does not fit, leave
   the caller's folder flag as it was. */
static const struct port_disc_image_file *find_within(const struct port_disc_image *image,
	const char *rest, char *name, int *is_folder)
{
	const struct port_disc_image_file *file;
	if (!name_within(rest, name))
		return NULL;
	file = port_disc_image_find(image, name);
	*is_folder = !file && is_folder_within(image, name);
	return file;
}

/* the status of the image's own file: 0, or -1 with errno set where it is gone */
static int image_status(const struct disc *disc, struct stat *status)
{
	if (is_handed_over(disc->name))
		return fstat(disc->image.descriptor, status);
	return stat(disc->name, status);
}

/* ---- files ---- */

/* opens a file that lies in a folder */
static int open_plain(const char *path, struct port_disc_file *file)
{
	struct stat status;
	int error;
	file->descriptor = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK); /* (no wait for a pipe of that name) */
	if (file->descriptor < 0)
		return -1;
	error = fstat(file->descriptor, &status) != 0 ? errno : S_ISDIR(status.st_mode) ? EISDIR : 0;
	if (!error)
	{
		file->size = status.st_size;
		return 0;
	}
	port_disc_close(file);
	errno = error;
	return -1;
}

int port_disc_open(const char *path, struct port_disc_file *file)
{
	char name[PORT_DISC_NAME];
	const char *rest;
	const struct disc *disc = disc_behind(path, &rest);
	const struct port_disc_image_file *found;
	int is_folder = 0;
	memset(file, 0, sizeof(*file));
	file->descriptor = -1;
	if (!disc)
		return open_plain(path, file);
	found = find_within(&disc->image, rest, name, &is_folder);
	if (!found)
	{
		errno = is_folder ? EISDIR : ENOENT;
		return -1;
	}
	file->descriptor = port_disc_image_again(&disc->image, disc->name);
	if (file->descriptor < 0)
		return -1;
	file->in_image = 1;
	file->start = port_disc_image_place(&disc->image, found);
	file->size = (long long)found->size;
	return 0;
}

long port_disc_read(const struct port_disc_file *file, long long place, void *bytes, size_t size)
{
	if (place < 0)
	{
		errno = EINVAL;
		return -1;
	}
	if (file->in_image)
	{
		/* the next file's bytes follow this one's */
		if (place >= file->size)
			return 0;
		if ((unsigned long long)(file->size - place) < size)
			size = (size_t)(file->size - place);
	}
	return port_disc_read_at(file->descriptor, file->start + place, bytes, size);
}

void port_disc_close(struct port_disc_file *file)
{
	if (file->descriptor >= 0)
		close(file->descriptor);
	file->descriptor = -1;
}

int port_disc_look(const char *path, struct port_disc_status *status)
{
	char name[PORT_DISC_NAME];
	const char *rest;
	const struct disc *disc = disc_behind(path, &rest);
	const struct port_disc_image_file *found;
	struct stat host;
	if ((disc ? image_status(disc, &host) : stat(path, &host)) != 0)
		return -1;
	memset(status, 0, sizeof(*status));
	status->is_folder = S_ISDIR(host.st_mode);
	status->is_file = S_ISREG(host.st_mode);
	status->size = host.st_size;
	status->seconds = host.st_mtim.tv_sec;
	status->nanoseconds = host.st_mtim.tv_nsec;
	if (!disc)
		return 0;
	found = find_within(&disc->image, rest, name, &status->is_folder);
	status->is_file = found != NULL;
	status->size = found ? (long long)found->size : 0;
	if (status->is_file || status->is_folder)
		return 0;
	errno = ENOENT;
	return -1;
}

/* ---- folders ---- */

struct port_disc_folder
{
	DIR *directory;                /* the host's, or NULL for a folder in an image: */
	const struct port_disc_image *image;
	char inner[PORT_DISC_NAME];    /* the folder's name there */
	int dots;                      /* how many of "." and ".." were given */
	size_t next;                   /* the file to look at next */
	char name[PORT_DISC_NAME];     /* the name given last */
};

/* whether the image has this folder, with errno set where it does not; the folder's name there goes to inner */
static int find_folder(const struct disc *disc, const char *rest, char *inner)
{
	struct stat status;
	const struct port_disc_image_file *file;
	int is_folder = 0;
	if (image_status(disc, &status) != 0)
		return 0;
	file = find_within(&disc->image, rest, inner, &is_folder);
	if (is_folder)
		return 1;
	errno = file ? ENOTDIR : ENOENT;
	return 0;
}

struct port_disc_folder *port_disc_folder_open(const char *path)
{
	const char *rest;
	const struct disc *disc = disc_behind(path, &rest);
	struct port_disc_folder *folder = calloc(1, sizeof(*folder));
	int error;
	if (!folder)
		return NULL;
	if (disc)
		folder->image = &disc->image;
	else
		folder->directory = opendir(path);
	if (disc ? find_folder(disc, rest, folder->inner) : folder->directory != NULL)
		return folder;
	error = errno;
	free(folder);
	errno = error;
	return NULL;
}

/* the next name of a folder in an image. The files are in the order of their names, so those of a folder in it stand
   together, and its name is given once. */
static const char *next_in_image(struct port_disc_folder *folder)
{
	if (folder->dots < 2)
		return folder->dots++ ? ".." : ".";
	while (folder->next < folder->image->count)
	{
		const char *name = name_behind(folder->image->files[folder->next++].name, folder->inner);
		const size_t length = name ? strcspn(name, "/") : 0;
		if (!name || (strncasecmp(name, folder->name, length) == 0 && !folder->name[length]))
			continue;
		memcpy(folder->name, name, length);
		folder->name[length] = 0;
		return folder->name;
	}
	return NULL;
}

const char *port_disc_folder_next(struct port_disc_folder *folder)
{
	struct dirent *entry;
	if (folder->image)
		return next_in_image(folder);
	entry = readdir(folder->directory);
	return entry ? entry->d_name : NULL;
}

void port_disc_folder_close(struct port_disc_folder *folder)
{
	if (folder->directory)
		closedir(folder->directory);
	free(folder);
}
