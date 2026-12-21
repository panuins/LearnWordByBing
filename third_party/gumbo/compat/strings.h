#ifndef GUMBO_COMPAT_STRINGS_H
#define GUMBO_COMPAT_STRINGS_H

/*
 * MSVC 未提供 POSIX 的 <strings.h>，而 vendored Gumbo 在其中使用
 * strcasecmp / strncasecmp。这里仅在 MSVC 下映射到对应的 MSVC 函数，
 * 其他平台（MinGW / Android NDK）会使用系统自带的 <strings.h>。
 */
#ifdef _MSC_VER
#include <string.h>

#ifndef strcasecmp
#define strcasecmp _stricmp
#endif
#ifndef strncasecmp
#define strncasecmp _strnicmp
#endif
#endif

#endif /* GUMBO_COMPAT_STRINGS_H */
