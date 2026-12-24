/* The map cache compares names by their lowercase .map paths. Paths starting with t:\ or w:\ keep
   their folders. All other names resolve to files in d:\maps. */

#ifndef MAP_FILE_PATH_H
#define MAP_FILE_PATH_H

struct s_map_name
{
	char text[256];
	void map_file_path_get(char *path) const;
};

struct s_map_file_path
{
	char text[256];
	void get(char const *map_name) { ((s_map_name const *)map_name)->map_file_path_get(text); }
};

#endif
