/*
 * Copyright 2024 Morse Micro
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @ingroup MMFNO
 * @defgroup MMFNO_DATALINK Morse M2M Interface Controller Data Link API
 *
 * This API provides the interface between the Controller library and the underlying data
 * link implementation, which is platform and transport specific.
 *
 * @{
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#include "mmbuf.h"

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @defgroup MMFNO_DATALINK_SPI Definitions for SPI data link
 *
 * This must be kept in sync with Agent.
 *
 * @{
 */

/** Size of the payload type field. */
#define MMFNO_DATALINK_PAYLOAD_TYPE_SIZE (1)
/** Size of the payload length field. */
#define MMFNO_DATALINK_PAYLOAD_LEN_SIZE (2)
/** Total size of the transfer header. */
#define MMFNO_DATALINK_PAYLOAD_HEADER_SIZE \
    (MMFNO_DATALINK_PAYLOAD_TYPE_SIZE + MMFNO_DATALINK_PAYLOAD_LEN_SIZE)

/** Enumeration of data link payload types. */
enum mmfno_datalink_payload_type
{
    MMFNO_DATALINK_NACK,
    MMFNO_DATALINK_ACK,
    MMFNO_DATALINK_WRITE,
    MMFNO_DATALINK_READ,
    MMFNO_DATALINK_REREAD,
};

/** @} */

/**
 * Controller struct used internally by the data link. This will be specific to each
 * type of interface. i.e SPI and UART may have different elements in the struct.
 */
struct mmfno_datalink;

/**
 * Prototype for callback function invoked when @c mmfno_datalink receives a data
 * payload.
 *
 * @note The callback function will executed in a thread context.
 *
 * @param controller_dl The data link handle.
 * @param arg           User argument that was given when the callback was registered.
 * @param buf           mmbuf containing the received data. The callback takes ownership of the
 *                      buffer and is responsible for releasing it.
 */
typedef void (*mmfno_datalink_rx_buffer_cb_t)(struct mmfno_datalink *controller_dl,
                                              void *arg,
                                              struct mmbuf *buf);

/**
 * Initialization structure for @c mmfno_datalink.
 */
struct mmfno_datalink_init_args
{
    /** Callback function to execute when a packet has been received. */
    mmfno_datalink_rx_buffer_cb_t rx_callback;
    /** User argument that will be passed when the rx callback is executed. */
    void *rx_arg;
};

/**
 * Initializer for @ref mmfno_datalink_init_args.
 */
#define MMFNO_DATALINK_ARGS_INIT { 0 }

/**
 * Initialize @c mmfno_datalink.
 *
 * @param  args Reference to the initialization arguments for @c mmfno_datalink.
 *
 * @return      Reference to the created @p controller_dl handle on success. @c Null on error.
 */
struct mmfno_datalink *mmfno_datalink_init(const struct mmfno_datalink_init_args *args);

/**
 * Deinitialize @c mmfno_datalink. Any resources used will be freed.
 *
 * @param controller_dl Reference to the data link handle.
 */
void mmfno_datalink_deinit(struct mmfno_datalink *controller_dl);

/**
 * Allocates a buffer that can subsequently used with @ref mmfno_datalink_tx_buffer().
 *
 * The allocated buffer may also include additional space at the end of the payload to allow for
 * things like CRC bits.
 *
 * @note The data area of the returned buffer must be zero-initialized.
 * @param  controller_dl Reference to the data link handle.
 * @param  header_size   The size of any headers that may be required.
 * @param  payload_size  The size of the payload.
 *
 * @return               An @c mmbuf with the required space pre allocated and zero-initialised.
 *                       NULL on error.
 */
struct mmbuf *mmfno_datalink_alloc_buffer_for_tx(struct mmfno_datalink *controller_dl,
                                                 size_t header_size,
                                                 size_t payload_size);

/**
 * Transmits the given buffer as a packet to the agent. This function will block until the whole
 * packet has been transmitted or an error occurs. @ref
 * mmfno_datalink_alloc_buffer_for_tx()
 * should be used to allocate the buffer.
 *
 * @param  controller_dl Reference to the data link handle.
 * @param  buf           The buffer containing the data to be framed and sent to the agent. This
 *                       function takes ownership of the buffer and is responsible for releasing it.
 *
 * @return               The number of bytes transmitted on success. Negative value on error.
 */
int mmfno_datalink_tx_buffer(struct mmfno_datalink *controller_dl, struct mmbuf *buf);

#ifdef __cplusplus
}
#endif

/** @} */
