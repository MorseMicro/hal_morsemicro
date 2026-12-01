/*
 * Copyright 2026 Morse Micro
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mmbuf.h"
#include "mmfno.h"
#include "mmfno_utils.h"

#ifdef __cplusplus
extern "C"
{
#endif

/** The stream ID of the control stream */
#define CONTROL_STREAM 0

/** The default timeout when waiting for a response from a command sent to the agent in ms. */
#define MMFNO_DEFAULT_RESPONSE_TIMEOUT_MS 1000

/** The default timeout when waiting for a response from a commit command sent to the agent in ms.
 */
#define MMFNO_DEFAULT_COMMIT_RESPONSE_TIMEOUT_MS 12000

/**
 * Maximum time in ms that a Controller API call waits for another call to finish before failing
 * with @c MMFNO_STATUS_BLOCKED, in which case nothing was sent to the agent. Defaults to waiting
 * forever.
 *
 * Because calls are serialized, a long-running call (e.g., a socket receive with a large timeout)
 * delays all other callers; set this to bound that delay. It must be defined when building the
 * Controller core library (e.g., @c -DMMFNO_MUTEX_TIMEOUT_MS=5000 in its @c CFLAGS); defining it
 * in application code has no effect.
 */
#ifndef MMFNO_MUTEX_TIMEOUT_MS
#define MMFNO_MUTEX_TIMEOUT_MS UINT32_MAX
#endif

/**
 * M2M command header.
 *
 * This is prefixed to M2M command packets.
 */
struct MM_PACKED mmagic_m2m_command_header
{
    /** The subsystem this command is directed at */
    uint8_t subsystem;
    /** The command to execute */
    uint8_t command;
    /** The @c subcommand or setting if applicable */
    uint8_t subcommand;
    /** Reserved */
    uint8_t reserved;
};

/**
 * M2M response header.
 *
 * This is prefixed to M2M response packets.
 */
struct MM_PACKED mmagic_m2m_response_header
{
    /** The subsystem this response is from */
    uint8_t subsystem;
    /** The command this response is for */
    uint8_t command;
    /** The @c subcommand or setting if applicable */
    uint8_t subcommand;
    /** The result code, the response packet is only valid if the result is a success */
    uint8_t result;
};

/**
 * M2M event header.
 *
 * This is prefixed to M2M event packets.
 */
struct MM_PACKED mmagic_m2m_event_header
{
    /** The subsystem this command is directed at */
    uint8_t subsystem;
    /** The event identifier */
    uint8_t event;
    /** Reserved */
    uint8_t reserved1;
    /** Reserved */
    uint8_t reserved2;
};

/** An entry in the controller's response queue. */
struct mmfno_rsp
{
    /** Received response, or NULL for the wake-up pushed when the agent starts. */
    struct mmbuf *buf;
    /** Stream on which the response was received. */
    uint8_t sid;
};

struct mmbuf *mmfno_alloc_buffer_for_tx(struct mmfno *controller, size_t payload_size);

/**
 * Discard any queued response.
 *
 * @param controller Controller context.
 */
void mmfno_rsp_queue_flush(struct mmfno *controller);

/**
 * Take the Controller mutex.
 *
 * Callers that build a TX buffer and then call @ref mmfno_command_locked must hold the mutex
 * across both, so that threads waiting for the mutex do not each hold a TX buffer.
 *
 * @returns true if the mutex was taken, false on timeout.
 */
bool mmfno_lock(struct mmfno *controller);

/** Release the controller mutex taken with @ref mmfno_lock. */
void mmfno_unlock(struct mmfno *controller);

/**
 * As @ref mmfno_command, but the caller must already hold the controller mutex (see
 * @ref mmfno_lock). The mutex is still held on return.
 */
enum mmfno_status mmfno_command_locked(struct mmfno *controller,
                                       uint8_t stream_id,
                                       uint8_t submodule_id,
                                       uint8_t command_id,
                                       uint8_t subcommand_id,
                                       struct mmbuf *tx_buffer,
                                       struct mmbuf **out_payload,
                                       uint32_t timeout_ms);

/**
 * Send a command to the agent and wait for its response as a single atomic transaction.
 *
 * Holds the controller mutex for the duration, so it is safe to call from multiple threads.
 *
 * @param controller    Controller context.
 * @param stream_id     Stream to send the command on.
 * @param submodule_id  Subsystem the command is directed at.
 * @param command_id    Command identifier.
 * @param subcommand_id Subcommand identifier.
 * @param tx_buffer     Command payload buffer (from @ref mmfno_alloc_buffer_for_tx), or NULL
 *                      to send a command with no payload. Ownership is always taken.
 * @param out_payload   Receives the response payload, if any. May be NULL if no payload is
 *                      expected. The caller takes ownership of the returned buffer.
 * @param timeout_ms    Time to wait for the response in ms. 0 does not skip the response: it
 *                      checks for an already queued response without blocking, so it almost
 *                      always fails with @c MMFNO_STATUS_TIMEOUT. Use
 *                      @ref mmfno_command_no_response for commands that have no response.
 *
 * @returns @c MMFNO_STATUS_OK on success, else an appropriate error code.
 */
enum mmfno_status mmfno_command(struct mmfno *controller,
                                uint8_t stream_id,
                                uint8_t submodule_id,
                                uint8_t command_id,
                                uint8_t subcommand_id,
                                struct mmbuf *tx_buffer,
                                struct mmbuf **out_payload,
                                uint32_t timeout_ms);

/**
 * Send a command that has no response (e.g., @c sys reset) without waiting for one.
 *
 * Holds the controller mutex while sending, so it is safe to call from multiple threads.
 *
 * @param controller    Controller context.
 * @param stream_id     Stream to send the command on.
 * @param submodule_id  Subsystem the command is directed at.
 * @param command_id    Command identifier.
 * @param subcommand_id Subcommand identifier.
 *
 * @returns @c MMFNO_STATUS_OK if the command was sent, else an appropriate error code.
 */
enum mmfno_status mmfno_command_no_response(struct mmfno *controller,
                                            uint8_t stream_id,
                                            uint8_t submodule_id,
                                            uint8_t command_id,
                                            uint8_t subcommand_id);

void mmagic_m2m_controller_rx_callback(struct mmfno *controller,
                                       uint8_t sid,
                                       struct mmbuf *rx_buffer);

void mmagic_m2m_controller_event_rx_callback(struct mmfno *controller,
                                             uint8_t sid,
                                             struct mmbuf *rx_buffer);

/**
 * Handle an agent start notification: wake any command waiting for a response so that it fails
 * with @c MMFNO_STATUS_AGENT_RESTARTED instead of waiting for a response that will never come,
 * and discard any queued response, since it predates the restart.
 *
 * Must be called from the RX thread.
 *
 * @param controller Controller context.
 */
void mmagic_m2m_controller_agent_started(struct mmfno *controller);

#ifdef __cplusplus
}
#endif
