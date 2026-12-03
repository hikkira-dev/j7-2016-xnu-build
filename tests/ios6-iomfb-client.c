#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

extern void *probe_dlopen(const char *path, int mode);
extern void *probe_dlsym(void *handle, const char *name);

typedef void *CFRef;
typedef uint32_t Port;
typedef int32_t Status;
typedef struct { float x, y, width, height; } Rect;

static int (*write_fd)(int, const void *, size_t);
static unsigned (*sleep_seconds)(unsigned);
static int (*pause_process)(void);

static bool
same(const char *a, const char *b)
{
    while (*a != 0 && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}

static void
report(const char *step, uint32_t result)
{
    static const char digits[] = "0123456789abcdef";
    char line[64] = "J7PROBE ";
    size_t i = sizeof("J7PROBE ") - 1;
    while (*step != 0 && i < sizeof(line) - 12) {
        line[i++] = *step++;
    }
    line[i++] = '=';
    line[i++] = '0';
    line[i++] = 'x';
    for (unsigned shift = 32; shift != 0; shift -= 4) {
        line[i++] = digits[(result >> (shift - 4)) & 15];
    }
    line[i++] = '\n';
    (void)write_fd(2, line, i);
}

#define LOAD(handle, type, name) ((type)probe_dlsym(handle, name))
#define RESOLVE(handle, binding) ((binding) = (__typeof__(binding))probe_dlsym(handle, #binding))

static void
unblank(void)
{
    void *bks = probe_dlopen(
        "/System/Library/PrivateFrameworks/BackBoardServices.framework/BackBoardServices", 1);
    if (!bks) {
        report("bks-dlopen", 1);
        return;
    }
    Port (*server_port)(void) = LOAD(bks, Port (*)(void), "BKSDisplayServicesServerPort");
    Status (*set_blanked)(uint8_t) = LOAD(bks, Status (*)(uint8_t), "BKSDisplayServicesSetScreenBlanked");
    Status (*will_unblank)(void) = LOAD(bks, Status (*)(void), "BKSDisplayServicesWillUnblank");
    if (!server_port || !set_blanked || !will_unblank) {
        report("bks-dlsym", 1);
        return;
    }
    Port port = 0;
    for (unsigned i = 0; i < 30 && port == 0; i++) {
        port = server_port();
        if (port == 0) {
            (void)sleep_seconds(1);
        }
    }
    report("display-port", port);
    if (port != 0) {
        report("set-blanked-no", set_blanked(0));
        report("will-unblank", will_unblank());
    }
}

static bool
add_number(void *surface_lib, CFRef dict, const char *key_name, int32_t value,
    CFRef (*number_create)(CFRef, int32_t, const void *),
    void (*set_value)(CFRef, CFRef, CFRef), void (*release)(CFRef))
{
    const CFRef *key = probe_dlsym(surface_lib, key_name);
    if (!key || !*key) {
        return false;
    }
    CFRef number = number_create(0, 3, &value);  /* kCFNumberSInt32Type */
    if (!number) {
        return false;
    }
    set_value(dict, *key, number);
    release(number);
    return true;
}

static void
swap_test(void *system)
{
    enum { width = 720, height = 1280 };
    void *cf = probe_dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", 1);
    void *ios = probe_dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface", 1);
    void *io = probe_dlopen("/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit", 1);
    void *imfb = probe_dlopen(
        "/System/Library/PrivateFrameworks/IOMobileFramebuffer.framework/IOMobileFramebuffer", 1);
    if (!cf || !ios || !io || !imfb) {
        report("swap-dlopen", (!cf) | ((!ios) << 1) | ((!io) << 2) | ((!imfb) << 3));
        return;
    }

    CFRef (*CFDictionaryCreateMutable)(CFRef, int32_t, const void *, const void *);
    CFRef (*CFNumberCreate)(CFRef, int32_t, const void *);
    void (*CFDictionarySetValue)(CFRef, CFRef, CFRef);
    void (*CFRelease)(CFRef);
    CFRef (*IOSurfaceCreate)(CFRef);
    Status (*IOSurfaceLock)(CFRef, uint32_t, uint32_t *);
    Status (*IOSurfaceUnlock)(CFRef, uint32_t, uint32_t *);
    void *(*IOSurfaceGetBaseAddress)(CFRef);
    size_t (*IOSurfaceGetAllocSize)(CFRef);
    size_t (*IOSurfaceGetBytesPerRow)(CFRef);
    uint32_t (*IOSurfaceGetID)(CFRef);
    CFRef (*IOServiceMatching)(const char *);
    Port (*IOServiceGetMatchingService)(Port, CFRef);
    Status (*IOObjectRelease)(Port);
    Status (*IOMobileFramebufferOpen)(Port, Port, uint32_t, CFRef *);
    Status (*IOMobileFramebufferSwapBegin)(CFRef, uint32_t *);
    Status (*IOMobileFramebufferSwapSetLayer)(CFRef, uint32_t, CFRef, Rect, Rect, uint32_t);
    Status (*IOMobileFramebufferSwapSetBackgroundColor)(CFRef, float, float, float);
    Status (*IOMobileFramebufferSwapEnd)(CFRef);
    const Port *self = probe_dlsym(system, "mach_task_self_");
    const Port *master = probe_dlsym(io, "kIOMasterPortDefault");
    const void *key_callbacks = probe_dlsym(cf, "kCFTypeDictionaryKeyCallBacks");
    const void *value_callbacks = probe_dlsym(cf, "kCFTypeDictionaryValueCallBacks");
    RESOLVE(cf, CFDictionaryCreateMutable);
    RESOLVE(cf, CFNumberCreate);
    RESOLVE(cf, CFDictionarySetValue);
    RESOLVE(cf, CFRelease);
    RESOLVE(ios, IOSurfaceCreate);
    RESOLVE(ios, IOSurfaceLock);
    RESOLVE(ios, IOSurfaceUnlock);
    RESOLVE(ios, IOSurfaceGetBaseAddress);
    RESOLVE(ios, IOSurfaceGetAllocSize);
    RESOLVE(ios, IOSurfaceGetBytesPerRow);
    RESOLVE(ios, IOSurfaceGetID);
    RESOLVE(io, IOServiceMatching);
    RESOLVE(io, IOServiceGetMatchingService);
    RESOLVE(io, IOObjectRelease);
    RESOLVE(imfb, IOMobileFramebufferOpen);
    RESOLVE(imfb, IOMobileFramebufferSwapBegin);
    RESOLVE(imfb, IOMobileFramebufferSwapSetLayer);
    RESOLVE(imfb, IOMobileFramebufferSwapSetBackgroundColor);
    RESOLVE(imfb, IOMobileFramebufferSwapEnd);
    if (!self || !master || !key_callbacks || !value_callbacks || !CFDictionaryCreateMutable ||
        !CFNumberCreate || !CFDictionarySetValue || !CFRelease || !IOSurfaceCreate ||
        !IOSurfaceLock || !IOSurfaceUnlock || !IOSurfaceGetBaseAddress || !IOSurfaceGetAllocSize ||
        !IOSurfaceGetBytesPerRow || !IOSurfaceGetID || !IOServiceMatching ||
        !IOServiceGetMatchingService || !IOObjectRelease || !IOMobileFramebufferOpen ||
        !IOMobileFramebufferSwapBegin || !IOMobileFramebufferSwapSetLayer ||
        !IOMobileFramebufferSwapSetBackgroundColor || !IOMobileFramebufferSwapEnd) {
        report("swap-dlsym", 1);
        return;
    }

    CFRef dict = CFDictionaryCreateMutable(0, 4, key_callbacks, value_callbacks);
    if (!dict) {
        report("surface-properties", 1);
        return;
    }
    const bool properties =
        add_number(ios, dict, "kIOSurfaceWidth", width, CFNumberCreate, CFDictionarySetValue, CFRelease) &&
        add_number(ios, dict, "kIOSurfaceHeight", height, CFNumberCreate, CFDictionarySetValue, CFRelease) &&
        add_number(ios, dict, "kIOSurfaceBytesPerElement", 4, CFNumberCreate, CFDictionarySetValue, CFRelease) &&
        add_number(ios, dict, "kIOSurfacePixelFormat", 0x42475241, CFNumberCreate, CFDictionarySetValue, CFRelease);
    CFRef surface = properties ? IOSurfaceCreate(dict) : 0;
    CFRelease(dict);
    report("surface-create", surface ? 0 : 1);
    if (!surface) {
        return;
    }

    Status rc = IOSurfaceLock(surface, 0, 0);
    report("surface-lock", rc);
    if (rc != 0) {
        CFRelease(surface);
        return;
    }
    uint8_t *base = IOSurfaceGetBaseAddress(surface);
    const size_t stride = IOSurfaceGetBytesPerRow(surface);
    const size_t allocation = IOSurfaceGetAllocSize(surface);
    const bool valid = base && stride >= width * 4 && stride % 4 == 0 &&
        stride <= SIZE_MAX / height && allocation >= stride * height;
    if (valid) {
        for (size_t y = 0; y < height; y++) {
            uint32_t *row = (uint32_t *)(base + y * stride);
            for (size_t x = 0; x < width; x++) {
                row[x] = ((x ^ y) & 64) ? 0xff286098 : 0xfff0a030;
            }
        }
    }
    report("surface-layout", valid ? 0 : 1);
    rc = IOSurfaceUnlock(surface, 0, 0);
    report("surface-unlock", rc);
    if (!valid || rc != 0) {
        CFRelease(surface);
        return;
    }
    report("surface-id", IOSurfaceGetID(surface));

    CFRef display = 0;
    CFRef matching = IOServiceMatching("AppleCLCD");
    Port service = matching ? IOServiceGetMatchingService(*master, matching) : 0;
    rc = service ? IOMobileFramebufferOpen(service, *self, 0, &display) : 1;
    report("display-open", rc);
    if (service != 0) {
        IOObjectRelease(service);
    }
    if (rc == 0 && display != 0) {
        uint32_t swap_id = 0;
        rc = IOMobileFramebufferSwapBegin(display, &swap_id);
        report("swap-begin", rc);
        if (rc == 0) {
            const Rect rect = { 0, 0, width, height };
            report("swap-id", swap_id);
            report("swap-layer", IOMobileFramebufferSwapSetLayer(display, 0, surface, rect, rect, 1));
            report("swap-color", IOMobileFramebufferSwapSetBackgroundColor(display, .12f, .34f, .56f));
            report("swap-end", IOMobileFramebufferSwapEnd(display));
        }
        CFRelease(display);
    }
    CFRelease(surface);
}

int
main(int argc, char **argv)
{
    void *system = probe_dlopen("/usr/lib/libSystem.B.dylib", 1);
    if (!system) {
        return 2;
    }
    write_fd = LOAD(system, int (*)(int, const void *, size_t), "write");
    sleep_seconds = LOAD(system, unsigned (*)(unsigned), "sleep");
    pause_process = LOAD(system, int (*)(void), "pause");
    if (!write_fd || !sleep_seconds || !pause_process) {
        return 2;
    }

    if (argc == 2 && same(argv[1], "unblank")) {
        unblank();
    } else if (argc == 2 && same(argv[1], "swap")) {
        swap_test(system);
    } else {
        report("mode", 1);
    }
    report("done", 0);
    for (;;) {
        (void)pause_process();
    }
}
