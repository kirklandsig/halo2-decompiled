/* port/macos/host/language.c: the languages the player's Mac is set to. A program started from the Finder has no variable
   that names one. */
#include <CoreFoundation/CoreFoundation.h>

/* "de-DE:en-DE", the most wanted first, as port/runtime/console.c reads a list; NULL where the system names none */
const char *port_host_language(void)
{
    static char list[1024];
    CFArrayRef languages = CFLocaleCopyPreferredLanguages();
    CFStringRef text = languages ? CFStringCreateByCombiningStrings(NULL, languages, CFSTR(":")) : NULL;
    const bool named = text && CFStringGetCString(text, list, sizeof(list), kCFStringEncodingUTF8);
    if (text)
        CFRelease(text);
    if (languages)
        CFRelease(languages);
    return named ? list : NULL;
}
