/* port/macos/app/stub.c: the application's executable (port/macos/bundle.py). It runs Resources/launch.sh as a child and
   stays, so that the system's permission questions are asked in the application's name, and passes on a quit. */
#include <limits.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>

extern char **environ;
static volatile pid_t child;

static void pass_on(int number)
{
    if (child > 0)
        kill(child, number);
}

int main(int argc, char **argv)
{
    char own[PATH_MAX], real[PATH_MAX], script[PATH_MAX + 32];
    uint32_t size = sizeof(own);
    if (_NSGetExecutablePath(own, &size) || !realpath(own, real))
        return 70;
    *strrchr(real, '/') = 0; /* Contents/MacOS */
    snprintf(script, sizeof(script), "%s/../Resources/launch.sh", real);
    char **words = calloc((size_t)argc + 3, sizeof(*words));
    if (!words)
        return 70;
    words[0] = "sh";
    words[1] = script;
    for (int i = 1; i < argc; ++i)
        words[i + 1] = argv[i];
    signal(SIGTERM, pass_on);
    signal(SIGINT, pass_on);
    signal(SIGHUP, pass_on);
    pid_t made;
    if (posix_spawn(&made, "/bin/sh", NULL, NULL, words, environ))
        return 71;
    child = made;
    int status;
    while (waitpid(made, &status, 0) != made)
        ;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}
