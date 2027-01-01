/* Mesa reads the environment at load time. Included by graphics_code.c. */
#include <unistd.h>

#define PORT_CODE_FOLDER_PREFIX "MESA_SHADER_CACHE_DIR="
extern char **environ;

/* Adds both cache settings to a copy of the environment and publishes it in one step.
   Other threads may still be reading the old list, so it leaves that list allocated
   and keeps the new one for the life of the process. */
static void port_code_settings(char *first, char *second)
{
	size_t count = 0;
	char **list;
	while (environ && environ[count])
		count++;
	list = malloc((count + 3) * sizeof(*list));
	if (!list)
		return;
	if (count)
		memcpy(list, environ, count * sizeof(*list));
	list[count] = first;
	list[count + 1] = second;
	list[count + 2] = NULL;
	__atomic_store_n(&environ, list, __ATOMIC_RELEASE);
}

void port_code_folder(void)
{
	static char const *const own[] = {
		"MESA_SHADER_CACHE_DIR", "MESA_SHADER_CACHE_MAX_SIZE", "MESA_SHADER_CACHE_DISABLE",
		"MESA_GLSL_CACHE_DIR", "MESA_GLSL_CACHE_MAX_SIZE", "MESA_GLSL_CACHE_DISABLE"
	};
	static char folder[PORT_CODE_PATH + 32] = PORT_CODE_FOLDER_PREFIX,
		most[] = "MESA_SHADER_CACHE_MAX_SIZE=" PORT_CODE_FOLDER_MOST;
	static int asked;
	size_t const name = sizeof(PORT_CODE_FOLDER_PREFIX) - 1;
	struct stat folder_info;
	unsigned i;
	if (asked || !port_code_wanted())
		return;
	asked = 1;
	for (i = 0; i < sizeof(own) / sizeof(own[0]); i++)
		if (getenv(own[i]))
			return;
	/* (the whole path: the driver may read it after the program has gone to
	   another folder. And a folder that cannot be written in would leave the
	   driver with no store at all) */
	if (!port_own_file(folder + name, sizeof(folder) - name, PORT_CODE_FOLDER) || folder[name] != '/')
		return;
	if ((mkdir(folder + name, 0700) != 0 && errno != EEXIST) ||
		stat(folder + name, &folder_info) != 0 || !S_ISDIR(folder_info.st_mode) ||
		access(folder + name, R_OK | W_OK | X_OK) != 0)
		return;
	port_code_settings(folder, most);
}

/* Ask the disk for errors before replacing the previous cache. */
static int port_code_sync(FILE *file)
{
	return fsync(fileno(file)) == 0 || errno == EINVAL || errno == EBADF || errno == ENOSYS;
}
