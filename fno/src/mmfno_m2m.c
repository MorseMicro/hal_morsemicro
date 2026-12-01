/*
 * Copyright 2026 Morse Micro
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "mmfno_llc.h"
#include "mmfno_m2m.h"
#include "mmfno_osal.h"

#include "autogen/mmfno_internal.h"

/*
 * Push to the response queue without blocking. Only the RX thread pushes and only one command is
 * in flight, so if the queue is full the queued entry is stale: discard it to make room.
 */
static void mmfno_rsp_queue_push(struct mmfno *controller, const struct mmfno_rsp *rsp)
{
    while (!mmosal_queue_push(controller->rsp_queue, rsp, 0))
    {
        struct mmfno_rsp stale;
        if (mmosal_queue_pop(controller->rsp_queue, &stale, 0) && stale.buf != NULL)
        {
            mmbuf_release(stale.buf);
        }
    }
}

void mmfno_rsp_queue_flush(struct mmfno *controller)
{
    struct mmfno_rsp stale;
    while (mmosal_queue_pop(controller->rsp_queue, &stale, 0))
    {
        if (stale.buf != NULL)
        {
            mmbuf_release(stale.buf);
        }
    }
}

/*
 * Wait for a response, failing with MMFNO_STATUS_AGENT_RESTARTED if the agent has restarted since
 * agent_start_count was sampled. Caller must hold controller->mutex.
 */
static enum mmfno_status mmfno_rx(struct mmfno *controller,
                                  uint8_t stream_id,
                                  uint8_t submodule_id,
                                  uint8_t command_id,
                                  uint8_t subcommand_id,
                                  struct mmbuf **out_payload,
                                  uint32_t timeout_ms,
                                  uint32_t agent_start_count)
{
    const uint32_t wait_until_ms =
        (timeout_ms != UINT32_MAX) ? (mmosal_get_time_ms() + timeout_ms) : 0;

    if (out_payload != NULL)
    {
        *out_payload = NULL;
    }

    for (;;)
    {
        struct mmfno_rsp rsp;
        struct mmagic_m2m_response_header *rx_header;
        uint32_t remaining_ms;

        if (timeout_ms != UINT32_MAX)
        {
            /* Use remaining time, or 0 (non-blocking) if the deadline has passed.
             * A 0-timeout pop still succeeds if a response is already queued, so
             * a correct response that arrived alongside a stale one is not missed. */
            remaining_ms =
                mmosal_time_has_passed(wait_until_ms) ? 0 : (wait_until_ms - mmosal_get_time_ms());
        }
        else
        {
            remaining_ms = UINT32_MAX;
        }

        if (!mmosal_queue_pop(controller->rsp_queue, &rsp, remaining_ms))
        {
            return MMFNO_STATUS_TIMEOUT;
        }

        if (rsp.buf == NULL)
        {
            /* Wake-up pushed by mmagic_m2m_controller_agent_started(). One left over from an
             * earlier restart is ignored. */
            if (controller->agent_start_count != agent_start_count)
            {
                return MMFNO_STATUS_AGENT_RESTARTED;
            }
            continue;
        }

        rx_header =
            (struct mmagic_m2m_response_header *)mmbuf_remove_from_start(rsp.buf,
                                                                         sizeof(*rx_header));
        if (rx_header == NULL)
        {
            /* Packet too small */
            mmbuf_release(rsp.buf);
            return MMFNO_STATUS_ERROR;
        }

        /* Match before looking at the result, so that a stale error response is not taken as
         * the result of this command. */
        if ((rsp.sid != stream_id) ||
            (rx_header->command != command_id) ||
            (rx_header->subsystem != submodule_id) ||
            (rx_header->subcommand != subcommand_id))
        {
            /* Mismatch — discard and retry.  If the correct response is already queued
             * the next pop (possibly with remaining_ms=0) will collect it without waiting. */
            mmosal_printf("MMAGIC_M2M: Discarding unexpected response "
                          "(stale after timeout or resync?) sid %u subsystem %u cmd %u "
                          "subcmd %u, expected sid %u subsystem %u cmd %u subcmd %u\n",
                          rsp.sid,
                          rx_header->subsystem,
                          rx_header->command,
                          rx_header->subcommand,
                          stream_id,
                          submodule_id,
                          command_id,
                          subcommand_id);
            mmbuf_release(rsp.buf);
            continue;
        }

        size_t payload_len = mmbuf_get_data_length(rsp.buf);

        if (rx_header->result != 0)
        {
            /* Error condition indicated by the agent. */
            enum mmfno_status result = mmfno_status_from_u8(rx_header->result);
            mmbuf_release(rsp.buf);
            return result;
        }

        if (payload_len != 0 && out_payload == NULL)
        {
            /* Payload present but caller will not take ownership. */
            mmbuf_release(rsp.buf);
            return MMFNO_STATUS_ERROR;
        }

        if (payload_len != 0)
        {
            *out_payload = rsp.buf;
        }
        else
        {
            mmbuf_release(rsp.buf);
        }
        return MMFNO_STATUS_OK;
    }
}

void mmagic_m2m_controller_agent_started(struct mmfno *controller)
{
    controller->agent_start_count++;

    /* Replaces any queued response, which predates the restart. */
    const struct mmfno_rsp wakeup = { .buf = NULL, .sid = 0 };
    mmfno_rsp_queue_push(controller, &wakeup);
}

void mmagic_m2m_controller_rx_callback(struct mmfno *controller,
                                       uint8_t sid,
                                       struct mmbuf *rx_buffer)
{
    if (rx_buffer == NULL)
    {
        return;
    }

    if (sid >= MMAGIC_LLC_MAX_STREAMS)
    {
        /* Invalid stream */
        mmbuf_release(rx_buffer);
        return;
    }

    const struct mmfno_rsp rsp = { .buf = rx_buffer, .sid = sid };
    mmfno_rsp_queue_push(controller, &rsp);
}

void mmagic_m2m_controller_event_rx_callback(struct mmfno *controller,
                                             uint8_t sid,
                                             struct mmbuf *rx_buffer)
{
    struct mmagic_m2m_event_header *rx_header;

    if (rx_buffer == NULL)
    {
        return;
    }

    if (sid != CONTROL_STREAM)
    {
        /* Invalid stream */
        goto cleanup;
    }

    rx_header =
        (struct mmagic_m2m_event_header *)mmbuf_remove_from_start(rx_buffer, sizeof(*rx_header));
    if (rx_header == NULL)
    {
        /* Packet too small */
        goto cleanup;
    }

    mmfno_dispatch_event(controller, rx_header->subsystem, rx_header->event, rx_buffer);
    return;

cleanup:
    mmbuf_release(rx_buffer);
}

struct mmbuf *mmfno_alloc_buffer_for_tx(struct mmfno *controller, size_t payload_size)
{
    return mmagic_llc_controller_alloc_buffer_for_tx(controller,
                                                     sizeof(struct mmagic_m2m_command_header),
                                                     payload_size);
}

static enum mmfno_status mmfno_tx(struct mmfno *controller,
                                  uint8_t stream_id,
                                  uint8_t submodule_id,
                                  uint8_t command_id,
                                  uint8_t subcommand_id,
                                  struct mmbuf *tx_buffer)
{
    struct mmagic_m2m_command_header *tx_header =
        (struct mmagic_m2m_command_header *)mmbuf_prepend(tx_buffer, sizeof(*tx_header));
    if (tx_header == NULL)
    {
        mmbuf_release(tx_buffer);
        return MMFNO_STATUS_INVALID_ARG;
    }

    tx_header->subsystem = submodule_id;
    tx_header->command = command_id;
    tx_header->subcommand = subcommand_id;
    tx_header->reserved = 0;

    return mmagic_llc_controller_tx(controller, MMAGIC_LLC_PTYPE_COMMAND, stream_id, tx_buffer);
}

bool mmfno_lock(struct mmfno *controller)
{
    return mmosal_mutex_get(controller->mutex, MMFNO_MUTEX_TIMEOUT_MS);
}

void mmfno_unlock(struct mmfno *controller)
{
    mmosal_mutex_release(controller->mutex);
}

/**
 * Send a command and, if @p wait_for_response is true, wait for its response. The caller must
 * hold the controller mutex.
 */
static enum mmfno_status mmfno_command_send_locked(struct mmfno *controller,
                                                   uint8_t stream_id,
                                                   uint8_t submodule_id,
                                                   uint8_t command_id,
                                                   uint8_t subcommand_id,
                                                   struct mmbuf *tx_buffer,
                                                   struct mmbuf **out_payload,
                                                   uint32_t timeout_ms,
                                                   bool wait_for_response)
{
    enum mmfno_status status;

    if (out_payload != NULL)
    {
        *out_payload = NULL;
    }

    if (stream_id >= MMAGIC_LLC_MAX_STREAMS)
    {
        if (tx_buffer != NULL)
        {
            mmbuf_release(tx_buffer);
        }
        return MMFNO_STATUS_INVALID_STREAM;
    }

    if (tx_buffer == NULL)
    {
        tx_buffer = mmfno_alloc_buffer_for_tx(controller, 0);
        if (tx_buffer == NULL)
        {
            return MMFNO_STATUS_NO_MEM;
        }
    }

    /* Only one command is in flight at a time, so anything still queued is a late response to an
     * earlier command (e.g. one that timed out). Discard it so it cannot be taken as the response
     * to this one. */
    mmfno_rsp_queue_flush(controller);

    /* Sample the count before sending, so that a restart at any point after the command is sent
     * wakes the receive below. */
    const uint32_t agent_start_count = controller->agent_start_count;

    status = mmfno_tx(controller, stream_id, submodule_id, command_id, subcommand_id, tx_buffer);
    if (status == MMFNO_STATUS_OK && wait_for_response)
    {
        status = mmfno_rx(controller,
                          stream_id,
                          submodule_id,
                          command_id,
                          subcommand_id,
                          out_payload,
                          timeout_ms,
                          agent_start_count);
    }

    return status;
}

enum mmfno_status mmfno_command_locked(struct mmfno *controller,
                                       uint8_t stream_id,
                                       uint8_t submodule_id,
                                       uint8_t command_id,
                                       uint8_t subcommand_id,
                                       struct mmbuf *tx_buffer,
                                       struct mmbuf **out_payload,
                                       uint32_t timeout_ms)
{
    return mmfno_command_send_locked(controller,
                                     stream_id,
                                     submodule_id,
                                     command_id,
                                     subcommand_id,
                                     tx_buffer,
                                     out_payload,
                                     timeout_ms,
                                     true);
}

enum mmfno_status mmfno_command_no_response(struct mmfno *controller,
                                            uint8_t stream_id,
                                            uint8_t submodule_id,
                                            uint8_t command_id,
                                            uint8_t subcommand_id)
{
    if (!mmfno_lock(controller))
    {
        return MMFNO_STATUS_BLOCKED;
    }

    enum mmfno_status status = mmfno_command_send_locked(controller,
                                                         stream_id,
                                                         submodule_id,
                                                         command_id,
                                                         subcommand_id,
                                                         NULL,
                                                         NULL,
                                                         0,
                                                         false);

    mmfno_unlock(controller);
    return status;
}

enum mmfno_status mmfno_command(struct mmfno *controller,
                                uint8_t stream_id,
                                uint8_t submodule_id,
                                uint8_t command_id,
                                uint8_t subcommand_id,
                                struct mmbuf *tx_buffer,
                                struct mmbuf **out_payload,
                                uint32_t timeout_ms)
{
    if (out_payload != NULL)
    {
        *out_payload = NULL;
    }

    if (!mmfno_lock(controller))
    {
        if (tx_buffer != NULL)
        {
            mmbuf_release(tx_buffer);
        }
        return MMFNO_STATUS_BLOCKED;
    }

    /* A NULL tx_buffer is allocated by mmfno_command_locked, i.e. with the mutex held. */
    enum mmfno_status status = mmfno_command_locked(controller,
                                                    stream_id,
                                                    submodule_id,
                                                    command_id,
                                                    subcommand_id,
                                                    tx_buffer,
                                                    out_payload,
                                                    timeout_ms);

    mmfno_unlock(controller);
    return status;
}
