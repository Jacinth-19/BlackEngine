#pragma once
// Minimal CoreFoundation stub for Linux->macOS cross builds. Real CoreFoundation is dlopened by miniaudio at runtime.
#include <stdint.h>
typedef unsigned char Boolean;
typedef const void* CFTypeRef;
typedef const struct __CFString* CFStringRef;
typedef struct __CFString* CFMutableStringRef;
typedef long CFIndex;
typedef uint32_t CFStringEncoding;
typedef const struct __CFAllocator* CFAllocatorRef;
typedef uint32_t CFOptionFlags;
#define kCFStringEncodingUTF8 0x08000100
#define kCFStringEncodingASCII 0x0600
