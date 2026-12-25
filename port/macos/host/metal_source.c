/* port/macos/host/metal_source.c: the shaders' sums and products inlined, in the Metal source MoltenVK makes.

   The backend marks every sum and product to be done as it is written (SPIR-V's NoContraction: port/graphics/README.md,
   "What the shaders keep to"). MoltenVK writes each of those as a call of a helper, spvFAdd, spvFSub or spvFMul, that it
   keeps the compiler away from with [[clang::optnone]]. That word also forbids inlining, so a pixel shader makes some
   hundreds of calls for a sum each. Here the three helpers keep their one fma, which is what rounds, and lose the word:
   they are inlined, and the compiler is told in each to do the sum as written (strict mode, nothing contracted).

   MoltenVK hands the text to the device's newLibraryWithSource:options:completionHandler:, which is replaced by one that
   changes the text and passes it on. A text without the helpers as they are known here goes through as it is.
   MoltenVK's own cache holds the text from before the change, so the file of the driver's code serves both ways.

   HALO2_PORT_MACOS_INLINE_SUMS=0 turns it off. */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void (*metal_compile)(void *device, void *name, CFStringRef text, void *options, void *done);
static metal_compile metal_compile_before;

static CFStringRef metal_text_inlined(CFStringRef text)
{
    static const char *const heads[3] = {"T spvFMul(T l, T r)\n{\n", "T spvFAdd(T l, T r)\n{\n", "T spvFSub(T l, T r)\n{\n"};
    CFMutableStringRef changed = CFStringCreateMutableCopy(NULL, 0, text);
    for (int i = 0; changed && i < 3; i++) {
        char from[96], to[256];
        snprintf(from, sizeof(from), "[[clang::optnone]] %s", heads[i]);
        snprintf(to, sizeof(to), "inline __attribute__((always_inline)) %s#pragma METAL fp math_mode(safe)\n"
                 "#pragma METAL fp contract(off)\n", heads[i]);
        CFStringRef old = CFStringCreateWithCString(NULL, from, kCFStringEncodingUTF8);
        CFStringRef new = CFStringCreateWithCString(NULL, to, kCFStringEncodingUTF8);
        if (old && new)
            CFStringFindAndReplace(changed, old, new, CFRangeMake(0, CFStringGetLength(changed)), 0);
        if (old)
            CFRelease(old);
        if (new)
            CFRelease(new);
    }
    return changed;
}

static void metal_compile_inlined(void *device, void *name, CFStringRef text, void *options, void *done)
{
    CFStringRef changed = text ? metal_text_inlined(text) : NULL;
    metal_compile_before(device, name, changed ? changed : text, options, done);
    if (changed)
        CFRelease(changed);  /* (the device keeps what it still needs) */
}

/* before MoltenVK is opened (compat.c) */
void port_mac_metal_inline(void)
{
    const char *asked = getenv("HALO2_PORT_MACOS_INLINE_SUMS");
    if (metal_compile_before || (asked && !strcmp(asked, "0")))
        return;
    void *metal = dlopen("/System/Library/Frameworks/Metal.framework/Metal", RTLD_NOW);
    void *objc = dlopen("/usr/lib/libobjc.A.dylib", RTLD_NOW);
    if (!metal || !objc)
        return;
    void *(*device_of)(void) = (void *(*)(void))dlsym(metal, "MTLCreateSystemDefaultDevice");
    void *(*name_of)(const char *) = (void *(*)(const char *))dlsym(objc, "sel_registerName");
    void *(*class_of)(void *) = (void *(*)(void *))dlsym(objc, "object_getClass");
    void *(*method_of)(void *, void *) = (void *(*)(void *, void *))dlsym(objc, "class_getInstanceMethod");
    void *(*code_of)(void *) = (void *(*)(void *))dlsym(objc, "method_getImplementation");
    const char *(*types_of)(void *) = (const char *(*)(void *))dlsym(objc, "method_getTypeEncoding");
    void *(*replace)(void *, void *, void *, const char *) =
        (void *(*)(void *, void *, void *, const char *))dlsym(objc, "class_replaceMethod");
    if (!device_of || !name_of || !class_of || !method_of || !code_of || !types_of || !replace)
        return;
    void *device = device_of();   /* (kept: the system has one, and MoltenVK is given the same) */
    void *name = name_of("newLibraryWithSource:options:completionHandler:");
    void *class = device ? class_of(device) : NULL, *method = class ? method_of(class, name) : NULL;
    if (!method)
        return;
    metal_compile_before = (metal_compile)code_of(method);
    replace(class, name, (void *)metal_compile_inlined, types_of(method));
    fprintf(stderr, "graphics: the shaders' sums are inlined in the Metal source\n");
}

#ifdef PORT_METAL_SOURCE_ALONE
/* for the drawing code's own tests, which open MoltenVK without compat.c: a library put before them
   (DYLD_INSERT_LIBRARIES) */
__attribute__((constructor)) static void metal_source_alone(void) { port_mac_metal_inline(); }
#endif
