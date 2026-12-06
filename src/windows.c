#include "windows.h"

#include "cgs_private.h"
#include "spaces.h"

#include <CoreGraphics/CoreGraphics.h>
#include <stdbool.h>

#define MIN_WINDOW_SIZE 150

static double dict_double(CFDictionaryRef dict, CFStringRef key) {
    CFNumberRef number = CFDictionaryGetValue(dict, key);
    double value = 0;
    if (number) CFNumberGetValue(number, kCFNumberDoubleType, &value);
    return value;
}

static int64_t dict_i64(CFDictionaryRef dict, CFStringRef key) {
    CFNumberRef number = CFDictionaryGetValue(dict, key);
    int64_t value = 0;
    if (number) CFNumberGetValue(number, kCFNumberSInt64Type, &value);
    return value;
}

static bool is_app_window(CFDictionaryRef info) {
    if (dict_i64(info, kCGWindowLayer) != 0) return false;
    if (dict_double(info, kCGWindowAlpha) <= 0) return false;
    CGRect bounds;
    CFDictionaryRef bounds_dict = CFDictionaryGetValue(info, kCGWindowBounds);
    if (!bounds_dict || !CGRectMakeWithDictionaryRepresentation(bounds_dict, &bounds)) return false;
    return bounds.size.width >= MIN_WINDOW_SIZE && bounds.size.height >= MIN_WINDOW_SIZE;
}

// yabai's test for standard windows, toolbar strips fail it
static bool is_standard(uint32_t parent, uint64_t tags) {
    return parent == 0 && ((tags & 0x1) || ((tags & 0x2) && (tags & 0x80000000)));
}

// an app without any standard window keeps all, also if the query fails
static size_t keep_standard(struct window *windows, size_t count) {
    CFMutableArrayRef ids = CFArrayCreateMutable(kCFAllocatorDefault, (CFIndex)count,
                                                 &kCFTypeArrayCallBacks);
    for (size_t i = 0; i < count; i++) {
        CFNumberRef id = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &windows[i].id);
        CFArrayAppendValue(ids, id);
        CFRelease(id);
    }
    CFTypeRef query = SLSWindowQueryWindows(CGSMainConnectionID(), ids, (int)count);
    CFRelease(ids);
    CFTypeRef iterator = query ? SLSWindowQueryResultCopyWindows(query) : NULL;
    if (!iterator) {
        if (query) CFRelease(query);
        return count;
    }
    bool standard[WINDOWS_MAX] = {false};
    while (SLSWindowIteratorAdvance(iterator)) {
        if (!is_standard(SLSWindowIteratorGetParentID(iterator), SLSWindowIteratorGetTags(iterator))) {
            continue;
        }
        uint32_t id = SLSWindowIteratorGetWindowID(iterator);
        for (size_t i = 0; i < count; i++) {
            if (windows[i].id == id) standard[i] = true;
        }
    }
    CFRelease(iterator);
    CFRelease(query);

    size_t kept = 0;
    for (size_t i = 0; i < count; i++) {
        bool keep = true;
        for (size_t j = 0; j < count && !standard[i]; j++) {
            if (windows[j].pid == windows[i].pid && standard[j]) keep = false;
        }
        if (keep) windows[kept++] = windows[i];
    }
    return kept;
}

size_t windows_get(struct window out[WINDOWS_MAX]) {
    // owner and IDs need no Screen Recording permission
    CFArrayRef list = CGWindowListCopyWindowInfo(
        kCGWindowListOptionAll | kCGWindowListExcludeDesktopElements, kCGNullWindowID);
    if (!list) return 0;

    size_t count = 0;
    CFIndex n = CFArrayGetCount(list);
    for (CFIndex i = 0; i < n && count < WINDOWS_MAX; i++) {
        CFDictionaryRef info = CFArrayGetValueAtIndex(list, i);
        if (!is_app_window(info)) continue;

        struct window *w = &out[count];
        w->id = (uint32_t)dict_i64(info, kCGWindowNumber);
        w->pid = (pid_t)dict_i64(info, kCGWindowOwnerPID);
        w->app[0] = '\0';
        CFStringRef owner = CFDictionaryGetValue(info, kCGWindowOwnerName);
        if (owner) CFStringGetCString(owner, w->app, sizeof w->app, kCFStringEncodingUTF8);
        count++;
    }
    CFRelease(list);

    count = keep_standard(out, count);
    for (size_t i = 0; i < count; i++) out[i].space = spaces_of_window(out[i].id);
    return count;
}

pid_t windows_front_pid(void) {
    CFArrayRef list = CGWindowListCopyWindowInfo(
        kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID);
    if (!list) return 0;
    pid_t pid = 0;
    for (CFIndex i = 0; i < CFArrayGetCount(list) && !pid; i++) {
        CFDictionaryRef info = CFArrayGetValueAtIndex(list, i);
        if (is_app_window(info)) pid = (pid_t)dict_i64(info, kCGWindowOwnerPID);
    }
    CFRelease(list);
    return pid;
}
