/* port/macos/host/table.h declares the Mac functions the image can call by the game's names.
   build_host.py writes the table in table.c. The last entry has a NULL name and a NULL function pointer. */
struct host_function {
    const char *name;
    void *function;
};
extern const struct host_function host_functions[];
