#ifndef EKIT_ASSERT_H
#define EKIT_ASSERT_H

/* Optional generated configuration header, e.g. "rtconfig.h".
 * Otherwise the build must preinclude configuration or define CONFIG_*.
 */
#if defined(EKIT_CONFIG_HEADER)
#include EKIT_CONFIG_HEADER
#elif defined(__ZEPHYR__)
#include <zephyr/generated/autoconf.h>
#endif

/* RT-Thread's rtconfig.h normally omits the CONFIG_ prefix. */
#if !defined(CONFIG_EKIT_ASSERT_STD) && defined(EKIT_ASSERT_STD)
#define CONFIG_EKIT_ASSERT_STD EKIT_ASSERT_STD
#endif
#if !defined(CONFIG_EKIT_ASSERT_ZEPHYR) && defined(EKIT_ASSERT_ZEPHYR)
#define CONFIG_EKIT_ASSERT_ZEPHYR EKIT_ASSERT_ZEPHYR
#endif
#if !defined(CONFIG_EKIT_ASSERT_RTT) && defined(EKIT_ASSERT_RTT)
#define CONFIG_EKIT_ASSERT_RTT EKIT_ASSERT_RTT
#endif
#if !defined(CONFIG_EKIT_ASSERT_ELAB) && defined(EKIT_ASSERT_ELAB)
#define CONFIG_EKIT_ASSERT_ELAB EKIT_ASSERT_ELAB
#endif
#if !defined(CONFIG_EKIT_ASSERT_NONE) && defined(EKIT_ASSERT_NONE)
#define CONFIG_EKIT_ASSERT_NONE EKIT_ASSERT_NONE
#endif

#if ((defined(CONFIG_EKIT_ASSERT_STD) && CONFIG_EKIT_ASSERT_STD) + \
     (defined(CONFIG_EKIT_ASSERT_ZEPHYR) && CONFIG_EKIT_ASSERT_ZEPHYR) + \
     (defined(CONFIG_EKIT_ASSERT_RTT) && CONFIG_EKIT_ASSERT_RTT) + \
     (defined(CONFIG_EKIT_ASSERT_ELAB) && CONFIG_EKIT_ASSERT_ELAB) + \
     (defined(CONFIG_EKIT_ASSERT_NONE) && CONFIG_EKIT_ASSERT_NONE)) > 1
#error "Select only one eKit assertion backend"
#endif

/* Macros preserve the caller's file, line and expression. Do not put side
 * effects in condition: disabled assertions do not evaluate it.
 */
#if defined(CONFIG_EKIT_ASSERT_NONE) && CONFIG_EKIT_ASSERT_NONE
#define EKIT_ASSERT(condition) ((void)0)
#elif defined(CONFIG_EKIT_ASSERT_ZEPHYR) && CONFIG_EKIT_ASSERT_ZEPHYR
#include <zephyr/sys/__assert.h>
#define EKIT_ASSERT(condition) __ASSERT((condition), "eKit: %s", #condition)
#elif defined(CONFIG_EKIT_ASSERT_RTT) && CONFIG_EKIT_ASSERT_RTT
#include <rtthread.h>
#define EKIT_ASSERT(condition) do { RT_ASSERT(condition); } while (0)
#elif defined(CONFIG_EKIT_ASSERT_ELAB) && CONFIG_EKIT_ASSERT_ELAB
#include "elab/common/elab_assert.h"
/* elab_assert() requires a per-file TAG; use its native handler directly
 * with the caller's file instead, so public inline functions need no TAG.
 */
#define EKIT_ASSERT(condition) do { \
    if (!(condition)) \
        _assert(#condition, 0, __FILE__, __LINE__); \
} while (0)
#else
/* No generated configuration is needed for the default host backend. */
#include <assert.h>
#define EKIT_ASSERT(condition) assert(condition)
#endif

#endif /* EKIT_ASSERT_H */
