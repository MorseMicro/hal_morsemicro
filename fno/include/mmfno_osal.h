/*
 * Copyright 2024-2026 Morse Micro
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @defgroup MMOSAL_CONTROLLER Morse Micro Operating System Abstraction Layer (mmosal) API
 * Controller subset
 *
 * This API provides a layer of abstraction from the underlying operation system. Functionality
 * is provided for RTOS features needed by the Controller.
 *
 * @{
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * ---------------------------------------------------------------------------------------------
 */

/**
 * @defgroup MMOSAL_MUTEX Mutex
 *
 * Provides mutex support for mutual exclusion.
 *
 * @{
 */

/**
 * Create a new mutex.
 *
 * @param name The name for the mutex.
 *
 * @returns an opaque handle to the mutex, or @c NULL on failure.
 */
struct mmosal_mutex *mmosal_mutex_create(const char *name);

/**
 * Delete a mutex.
 *
 * @param mutex Handle of mutex to delete
 */
void mmosal_mutex_delete(struct mmosal_mutex *mutex);

/**
 * Acquire a mutex.
 *
 * @param mutex      Handle of mutex to acquire.
 * @param timeout_ms Timeout after which to give up. To wait infinitely use @c UINT32_MAX.
 *
 * @returns @c true if the mutex was acquired successfully otherwise @c false.
 */
bool mmosal_mutex_get(struct mmosal_mutex *mutex, uint32_t timeout_ms);

/**
 * Release a mutex.
 *
 * @param mutex Handle of mutex to release.
 *
 * @returns @c true if the mutex was released successfully otherwise @c false.
 */
bool mmosal_mutex_release(struct mmosal_mutex *mutex);

/**
 * @}
 */

/*
 * ---------------------------------------------------------------------------------------------
 */

/**
 * @defgroup MMOSAL_QUEUE Queues (aka pipes)
 *
 * Provides queue support for inter-task communication.
 *
 * @{
 */

/**
 * Create a new queue.
 *
 * @param num_items The maximum number of items that may be in the queue at a time.
 * @param item_size The size of each item in the queue.
 * @param name      The name of the queue.
 *
 * @returns an opaque handle to the queue, or @c NULL on failure.
 */
struct mmosal_queue *mmosal_queue_create(size_t num_items, size_t item_size, const char *name);

/**
 * Delete a queue.
 *
 * @param queue handle of the queue to delete.
 */
void mmosal_queue_delete(struct mmosal_queue *queue);

/**
 * Pop an item from the queue.
 *
 * @warning May not be invoked from an ISR.
 *
 * @param queue      The queue to pop from.
 * @param item       Pointer to memory to receive the popped item. The item will be copied into
 *                      this memory. The memory size must match the @c item_size given at creation.
 * @param timeout_ms Timeout after which to give up waiting for an item if the queue is empty
 *                      (in milliseconds).
 *
 * @returns @c true if an item was successfully popped, else @c false.
 */
bool mmosal_queue_pop(struct mmosal_queue *queue, void *item, uint32_t timeout_ms);

/**
 * Push an item into the queue.
 *
 * @warning May not be invoked from an ISR.
 *
 * @param queue      The queue to push to.
 * @param item       Pointer to the item to push. This item will be copied into the queue.
 *                      The size of the item must match the @c item_size given at creation.
 * @param timeout_ms Timeout after which to give up waiting for space if the queue is full
 *                      (in milliseconds).
 *
 * @returns @c true if an item was successfully pushed, else @c false.
 */
bool mmosal_queue_push(struct mmosal_queue *queue, const void *item, uint32_t timeout_ms);

/**
 * @}
 */

/*
 * ---------------------------------------------------------------------------------------------
 */

/**
 * @defgroup MMOSAL_TIME Time
 *
 * Provides support for reading the system time.
 *
 * @{
 */

/**
 * Get the system time in milliseconds.
 *
 * @returns the system time in milliseconds.
 */
uint32_t mmosal_get_time_ms(void);

/**
 * Check if time a is less than or equal to time b, taking into account wrapping.
 *
 * |       a       |       b       | return |
 * |---------------|---------------|--------|
 * |             0 |             0 | true   |
 * |             0 |             1 | true   |
 * |             1 |             0 | false  |
 * | @c 0xffffffff |             0 | true   |
 * |             0 | @c 0xffffffff | false  |
 *
 *
 * @param a     time a
 * @param b     time b
 *
 * @returns true if time a <= time b.
 */
static inline bool mmosal_time_le(uint32_t a, uint32_t b)
{
    return ((int32_t)(a - b)) <= 0;
}

/**
 * Check if the given time has already passed. i.e the system time is greater than the given time.
 *
 * @param t     The time to check.
 *
 * @return @c true if the given time has passed, else @c false.
 */
static inline bool mmosal_time_has_passed(uint32_t t)
{
    return mmosal_time_le(t, mmosal_get_time_ms());
}

/**
 * @}
 */

/*
 * ---------------------------------------------------------------------------------------------
 */

/**
 * @defgroup MMOSAL_ASSERT Assertions and failure handling
 *
 * Provides support for assertions and logging failure data.
 *
 * @{
 */

/**
 * Assertion handler implementation.
 *
 * @note This function does not return.
 */
void mmosal_impl_assert(void);

#ifndef MMOSAL_NOASSERT
/**
 * Assert that the given expression evaluates to true and abort execution if not.
 *
 * @param expr  Expression to evaluation. If it evaluates to @c false then the assertion handler
 *              will be triggered.
 */
#ifndef MMOSAL_ASSERT
#define MMOSAL_ASSERT(expr)       \
    do {                          \
        if (!(expr))              \
        {                         \
            mmosal_impl_assert(); \
            while (1)             \
            {                     \
            }                     \
        }                         \
    } while (0)
#endif

#ifdef ENABLE_MMOSAL_DEV_ASSERT
#ifndef MMOSAL_DEV_ASSERT
/** Assertions that are only enabled for debug builds. */
#define MMOSAL_DEV_ASSERT(expr) MMOSAL_ASSERT(expr)
#endif
#else
/** Assertions that are only enabled for debug builds. */
#define MMOSAL_DEV_ASSERT(expr) (void)(expr)
#endif
#else
#ifndef MMOSAL_ASSERT
#define MMOSAL_ASSERT(expr) (void)(expr)
#endif
#ifndef MMOSAL_DEV_ASSERT
#define MMOSAL_DEV_ASSERT(expr) (void)(expr)
#endif
#endif

/**
 * @}
 */

/*
 * ---------------------------------------------------------------------------------------------
 */

/**
 * @defgroup MMOSAL_TASKS Task management
 *
 * Provides memory management functionality managing tasks.
 *
 * @{
 */

/**
 * Sleep for a period of time, yielding during that time.
 *
 * @param duration_ms   Sleep duration, in milliseconds.
 */
void mmosal_task_sleep(uint32_t duration_ms);

/**
 * @}
 */

/*
 * ---------------------------------------------------------------------------------------------
 */

/**
 * @defgroup MMOSAL_MISC Miscellaneous functions
 *
 * @{
 */

/**
 * OS abstracted version of @c printf used by morselib.
 *
 * @param format Format string
 *
 * @returns On success, the total number of characters written. On failure, a negative number.
 */
int mmosal_printf(const char *format, ...);

/**
 * Generate a random 32 bit integer within the given range.
 *
 * @param min Minimum value (inclusive).
 * @param max Maximum value (inclusive).
 *
 * @returns a randomly generated integer (min <= i <= max).
 */
uint32_t mmosal_random_u32(uint32_t min, uint32_t max);

/**
 * @}
 */

#ifdef __cplusplus
}
#endif

/** @} */
