/* port/macos/host/metal_source.c: the shaders' sums and products inlined, in the Metal source MoltenVK makes.

   The backend marks every sum and product to be done as it is written (SPIR-V's NoContraction, which
   port/graphics/docs/shaders.md explains). MoltenVK writes each of those as a call of a helper, spvFAdd, spvFSub or
   spvFMul, that it keeps the compiler away from with [[clang::optnone]]. That word also forbids inlining, so a pixel
   shader makes some hundreds of calls for a sum each. Here the three helpers keep their one fma, which is what
   rounds, and lose the word: they are inlined, and the compiler is told in each to do the sum as written (strict
   mode, nothing contracted).

   MoltenVK hands the text to the device's newLibraryWithSource:options:completionHandler:, which is replaced by one that
   changes the text and passes it on. A text without the helpers as they are known here goes through as it is.
   MoltenVK's own cache holds the text from before the change, so the file of the driver's code serves both ways.

   spvMulExtended, the two halves of a product of whole numbers (six in a pixel shader, for the weighing of the
   corners), loses the word too. It has no rounding to keep.

   HALO2_PORT_MACOS_INLINE_SUMS=0 turns it all off, HALO2_PORT_MACOS_INLINE_WIDE=0 the last one alone. */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void (*metal_compile)(void *device, void *name, CFStringRef text, void *options, void *done);
static metal_compile metal_compile_before;

/* Replace every occurrence of from in text with to. */
static void metal_text_replace(CFMutableStringRef text, const char *from, const char *to)
{
    CFStringRef old = CFStringCreateWithCString(NULL, from, kCFStringEncodingUTF8);
    CFStringRef new = CFStringCreateWithCString(NULL, to, kCFStringEncodingUTF8);
    if (old && new)
        CFStringFindAndReplace(text, old, new, CFRangeMake(0, CFStringGetLength(text)), 0);
    if (old)
        CFRelease(old);
    if (new)
        CFRelease(new);
}

/* Return a copy of the shader source with matching helpers marked for inlining. The caller releases the copy.
   Return NULL if the copy cannot be allocated. If a replacement string cannot be allocated,
   that replacement is skipped. */
static CFStringRef metal_text_inlined(CFStringRef text)
{
    static const char *const heads[3] = {"T spvFMul(T l, T r)\n{\n", "T spvFAdd(T l, T r)\n{\n", "T spvFSub(T l, T r)\n{\n"};
    CFMutableStringRef changed = CFStringCreateMutableCopy(NULL, 0, text);
    for (int i = 0; changed && i < 3; i++) {
        char from[96], to[256];
        snprintf(from, sizeof(from), "[[clang::optnone]] %s", heads[i]);
        snprintf(to, sizeof(to), "inline __attribute__((always_inline)) %s#pragma METAL fp math_mode(safe)\n"
                 "#pragma METAL fp contract(off)\n", heads[i]);
        metal_text_replace(changed, from, to);
    }
    const char *wide = getenv("HALO2_PORT_MACOS_INLINE_WIDE");
    if (changed && !(wide && !strcmp(wide, "0")))
        metal_text_replace(changed, "[[clang::optnone]] T spvMulExtended(V l, V r)",
                           "inline __attribute__((always_inline)) T spvMulExtended(V l, V r)");
    return changed;
}

/* Pass the shader source with the helpers inlined to the device's original compiler method.
   Pass the original source if there is no source to copy or the copy fails. */
static void metal_compile_inlined(void *device, void *name, CFStringRef text, void *options, void *done)
{
    CFStringRef changed = text ? metal_text_inlined(text) : NULL;
    metal_compile_before(device, name, changed ? changed : text, options, done);
    if (changed)
        CFRelease(changed);  /* (the device keeps what it still needs) */
}

/* Replace the default Metal device class's shader compiler method with metal_compile_inlined.
   Save the original method so the replacement can call it. compat.c calls this before it opens MoltenVK. */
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
