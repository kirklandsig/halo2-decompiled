/* The map cache compares lowercase .map paths. Only a literal t:\ or w:\ prefix keeps the folders.
   Other names resolve to files in d:\maps. After any leading dots, the first dot ends the name. */

#ifndef MAP_FILE_PATH_H
#define MAP_FILE_PATH_H

enum { k_cache_map_path_capacity = 256 };

/* A name or path supplied to the map cache. */
struct s_map_name
{
	char text[k_cache_map_path_capacity];

	/* Writes the lowercase path including the .map extension into a full path buffer. */
	void map_file_path_get(char *path) const;
};

/* The path used to compare a request with the map in a cache slot. */
struct s_map_file_path
{
	char text[k_cache_map_path_capacity];

	void get(char const *map_name)
	{
		((s_map_name const *)map_name)->map_file_path_get(text);
	}
};

#endif
