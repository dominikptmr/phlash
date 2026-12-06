#ifndef PHLASH_CGS_PRIVATE_H
#define PHLASH_CGS_PRIVATE_H

// private undocumented SkyLight calls
// check here first when a macOS update breaks spaces

#include <ApplicationServices/ApplicationServices.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stdint.h>

typedef int CGSConnectionID;

#define CGS_SPACE_MASK_ALL 7

extern CGSConnectionID CGSMainConnectionID(void);

extern CFArrayRef CGSCopyManagedDisplaySpaces(CGSConnectionID cid, CFStringRef display);

extern CFArrayRef CGSCopySpacesForWindows(CGSConnectionID cid, int mask, CFArrayRef windows);

extern uint64_t CGSGetActiveSpace(CGSConnectionID cid);

// parent and tags of windows, only in SkyLight itself
extern CFTypeRef SLSWindowQueryWindows(CGSConnectionID cid, CFArrayRef windows, int count);
extern CFTypeRef SLSWindowQueryResultCopyWindows(CFTypeRef query);
extern bool SLSWindowIteratorAdvance(CFTypeRef iterator);
extern uint32_t SLSWindowIteratorGetWindowID(CFTypeRef iterator);
extern uint32_t SLSWindowIteratorGetParentID(CFTypeRef iterator);
extern uint64_t SLSWindowIteratorGetTags(CFTypeRef iterator);

extern AXError _AXUIElementGetWindow(AXUIElementRef element, uint32_t *window_id);

#endif
