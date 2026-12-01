/*
 * Copyright 2025-2026 Morse Micro
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @defgroup MMUTILS_Controller Morse Micro Controller Utilities
 *
 * Utility macros and functions to improve quality of life.
 *
 * @{
 */

#pragma once

#include <stdarg.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#ifndef MMWLAN_MAC_ADDR_LEN
/** Length of a WLAN MAC address. */
#define MMWLAN_MAC_ADDR_LEN (6)
#endif

/**
 * Round @p x up to the next multiple of @p m (where @p m is a power of 2).
 *
 * @warning @p m must be a power of 2.
 */
#ifndef MM_FAST_ROUND_UP
#define MM_FAST_ROUND_UP(x, m) ((((x) - 1) | ((m) - 1)) + 1)
#endif

#ifndef MM_MIN
/**
 * Get the minimum of 2 values.
 *
 * Note that this macro is not ideal and should be used with caution. Caveats include:
 * * The two parameters may be evaluated more than once, so should be constant values that
 *   do not have side effects. For example, do NOT do `MM_MIN(a++, b)`.
 * * There are no explicit constraints on types, so be careful of comparing different integer
 *   types, etc.
 *
 * @param x The first value to compare.
 * @param y The second value to compare.
 *
 * @returns the minimum of @p x and @p y.
 */
#define MM_MIN(x, y) (((x) < (y)) ? (x) : (y))
#endif

#ifndef MM_MAX
/**
 * Get the maximum of 2 values.
 *
 * Note that this macro is not ideal and should be used with caution. Caveats include:
 * * The two parameters may be evaluated more than once, so should be constant values that
 *   do not have side effects. For example, do NOT do `MM_MAX(a++, b)`.
 * * There are no explicit constraints on types, so be careful of comparing different integer
 *   types, etc.
 *
 * @param x The first value to compare.
 * @param y The second value to compare.
 *
 * @returns the maximum of @p x and @p y.
 */
#define MM_MAX(x, y) (((x) > (y)) ? (x) : (y))
#endif

#ifndef MM_UNUSED
/** Casts the given expression to void to avoid "unused" warnings from the compiler. */
#define MM_UNUSED(_x) (void)(_x)
#endif

/** Tells the compiler to pack the structure. */
#ifndef MM_PACKED
#define MM_PACKED __attribute__((packed))
#endif

/** Used to declare a weak symbol. */
#ifndef MM_WEAK
#define MM_WEAK __attribute__((weak))
#endif

#ifndef MM_STATIC_ASSERT
/**
 * Assertion check that is evaluated at compile time.
 *
 * The constant expression, @p _expression, is evaluted at compile time. If zero then
 * it triggers a compilation error and @p _message is displayed. If non-zero, no code
 * is emitted.
 *
 * @param _expression Constant expression to evaluate. If zero then a compilation error
 *                      is triggered.
 * @param _message    Message to display on error.
 */
#define MM_STATIC_ASSERT(_expression, _message) _Static_assert((_expression), _message)
#endif

/**
 * Return the size of a structs member.
 *
 * @param _type   The struct type
 * @param _member The name of the member to get the size of.
 *
 * @returns the size of the struct member.
 */
#ifndef MM_MEMBER_SIZE
#define MM_MEMBER_SIZE(_type, _member) (sizeof(((_type *)0)->_member))
#endif

#ifdef __cplusplus
}
#endif

/** @} */
