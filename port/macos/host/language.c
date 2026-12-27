/* port/macos/host/language.c: the languages the player's Mac is set to. A program started from the Finder has no variable
   that names one. */
#include <CoreFoundation/CoreFoundation.h>

/* Return the Mac's preferred languages in order, separated by colons, as port/runtime/console.c expects.
   For example, "de-DE:en-DE" puts German first. The next call reuses the buffer.
   Return NULL if the list cannot be obtained or converted to UTF-8 in that buffer. */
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
