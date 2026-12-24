/* The map cache compares lowercase .map paths. Only a literal t:\ or w:\ prefix keeps the folders.
   Other names resolve to files in d:\maps. After any leading dots, the first dot ends the name. */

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
