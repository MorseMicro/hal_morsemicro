/*
 * Copyright 2026 Morse Micro
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>

#include "mmfno.h"
#include "mmfno_datalink.h"
#include "mmfno_llc.h"
#include "mmfno_m2m.h"
#include "mmfno_osal.h"

#include "autogen/mmfno_internal.h"

static struct mmfno m2m_controller;

struct mmfno *mmfno_get(void)
{
    return &m2m_controller;
}

/**
 * Allocate and transmit a SYNC_REQ carrying @p token.
 *
 * @param controller Controller context.
 * @param token      Token to place in the request.
 *
 * @return           @c MMFNO_STATUS_OK if the request was sent, else an appropriate error code.
 */
static enum mmfno_status mmfno_agent_sync_send_req(struct mmfno *controller, uint32_t token)
{
    struct mmagic_llc_sync_req *sync_req;
    struct mmbuf *tx_buffer =
        mmagic_llc_controller_alloc_buffer_for_tx(controller, 0, sizeof(*sync_req));
    if (!tx_buffer)
    {
        return MMFNO_STATUS_NO_MEM;
    }
    sync_req = (struct mmagic_llc_sync_req *)mmbuf_append(tx_buffer, sizeof(*sync_req));
    memcpy(sync_req->v1.token, &token, sizeof(sync_req->v1.token));
    sync_req->protocol_version = MMAGIC_LLC_MAX_PROTOCOL_VERSION;
    sync_req->capabilities = MMAGIC_LLC_CAPABILITY_VARIABLE_LENGTH_STRING_ENCODING;

    return mmagic_llc_controller_tx(controller,
                                    MMAGIC_LLC_PTYPE_SYNC_REQ,
                                    CONTROL_STREAM,
                                    tx_buffer);
}

/* Caller must hold controller->mutex. */
static enum mmfno_status mmfno_agent_sync_locked(struct mmfno *controller, uint32_t timeout_ms)
{
    /* The Agent adopts the negotiated values as soon as it sends SYNC_RESP, so from here on we
     * cannot trust that RESPONSE/EVENT packets match our current values. Drop them until this
     * sync completes. */
    controller->controller_llc.synced = false;

    uint32_t new_token = mmosal_random_u32(INVALID_TOKEN_U32 + 1, UINT32_MAX);
    MMOSAL_DEV_ASSERT(new_token != INVALID_TOKEN_U32);

    controller->controller_llc.sync.token = new_token;
    /* We default the status to TIMEOUT. If a sync response is received, the status will be updated
     * to reflect the appropriate status. */
    controller->controller_llc.sync.status = MMFNO_STATUS_TIMEOUT;
    controller->controller_llc.sync.capabilities = 0;

    enum mmfno_status status = mmfno_agent_sync_send_req(controller, new_token);
    if (status != MMFNO_STATUS_OK)
    {
        controller->controller_llc.sync.token = INVALID_TOKEN_U32;
        return status;
    }

    const uint32_t wait_until_ms = mmosal_get_time_ms() + timeout_ms;

    enum
    {
        SYNC_POLL_PERIOD_MS = 1,
    };

    uint32_t next_retry_ms = mmosal_get_time_ms() + MMFNO_SYNC_RETRY_PERIOD_MS;

    while (controller->controller_llc.sync.token != INVALID_TOKEN_U32)
    {
        if ((timeout_ms != UINT32_MAX) && mmosal_time_has_passed(wait_until_ms))
        {
            break;
        }
        if (mmosal_time_has_passed(next_retry_ms))
        {
            /* Either the request or the response was lost. Every retry carries identical
             * contents and the same token, so the Agent negotiates the same values each time and
             * a late response to any earlier attempt is as good as one to this attempt. A failed
             * retransmission is not fatal; keep trying until the timeout. */
            (void)mmfno_agent_sync_send_req(controller, new_token);
            next_retry_ms = mmosal_get_time_ms() + MMFNO_SYNC_RETRY_PERIOD_MS;
        }
        mmosal_task_sleep(SYNC_POLL_PERIOD_MS);
    }

    if (controller->controller_llc.sync.token != INVALID_TOKEN_U32)
    {
        /* Timed out. Invalidate the token so a late response is rejected and cannot mark the
         * Controller synced after this call has returned an error. */
        mmosal_printf("MMAGIC LLC: No response on SYNC\n");
        controller->controller_llc.sync.token = INVALID_TOKEN_U32;
    }

    enum mmfno_status sync_status = controller->controller_llc.sync.status;

    if (sync_status != MMFNO_STATUS_OK)
    {
        return sync_status;
    }

    /* Now that the handshake is confirmed, advance the counter exactly once so the first
     * subsequent COMMAND lands on the value the agent now expects. */
    mmosal_mutex_get(controller->tx_mutex, UINT32_MAX);
    controller->controller_llc.last_sent_seq =
        MMAGIC_LLC_GET_NEXT_SEQ(controller->controller_llc.last_sent_seq);
    mmosal_mutex_release(controller->tx_mutex);

    return sync_status;
}

enum mmfno_status mmfno_agent_sync(struct mmfno *controller, uint32_t timeout_ms)
{
    if (!mmosal_mutex_get(controller->mutex, MMFNO_MUTEX_TIMEOUT_MS))
    {
        return MMFNO_STATUS_BLOCKED;
    }

    enum mmfno_status status = mmfno_agent_sync_locked(controller, timeout_ms);

    mmosal_mutex_release(controller->mutex);
    return status;
}

/* Does not take controller->mutex, so that it can recover an agent that a command in progress is
 * stuck waiting for. */
enum mmfno_status mmfno_request_agent_reset(struct mmfno *controller)
{
    struct mmbuf *tx_buffer = mmagic_llc_controller_alloc_buffer_for_tx(controller, 0, 0);
    if (!tx_buffer)
    {
        return MMFNO_STATUS_NO_MEM;
    }

    return mmagic_llc_controller_tx(controller,
                                    MMAGIC_LLC_PTYPE_AGENT_RESET,
                                    CONTROL_STREAM,
                                    tx_buffer);
}

struct mmfno *mmfno_init(const struct mmfno_init_args *args)
{
    static const struct mmfno_init_args default_controller_init_args = MMFNO_ARGS_INIT;
    struct mmfno *controller = mmfno_get();
    struct mmfno_datalink_init_args datalink_init_args = MMFNO_DATALINK_ARGS_INIT;

    memset(controller, 0, sizeof(*controller));

    if (args == NULL)
    {
        args = &default_controller_init_args;
    }
    controller->agent_start_cb = args->agent_start_cb;
    controller->agent_start_arg = args->agent_start_arg;

    controller->mutex = mmosal_mutex_create("mmfno");
    controller->tx_mutex = mmosal_mutex_create("mmfno_tx");
    controller->rsp_queue = mmosal_queue_create(1, sizeof(struct mmfno_rsp), "mmfno_rsp");
    if (controller->mutex == NULL || controller->tx_mutex == NULL || controller->rsp_queue == NULL)
    {
        goto error;
    }

    /* Set this to an invalid number so we know we never saw a packet before */
    controller->controller_llc.last_seen_seq = MMAGIC_LLC_INVALID_SEQUENCE;
    /* Set this to an invalid number so we know we never sent a packet before */
    controller->controller_llc.last_sent_seq = MMAGIC_LLC_INVALID_SEQUENCE;

    datalink_init_args.rx_callback = mmagic_llc_controller_rx_callback;
    datalink_init_args.rx_arg = (void *)controller;
    controller->controller_llc.controller_dl = mmfno_datalink_init(&datalink_init_args);
    if (!controller->controller_llc.controller_dl)
    {
        goto error;
    }

    return controller;

error:
    if (controller->rsp_queue != NULL)
    {
        mmosal_queue_delete(controller->rsp_queue);
    }
    if (controller->tx_mutex != NULL)
    {
        mmosal_mutex_delete(controller->tx_mutex);
    }
    if (controller->mutex != NULL)
    {
        mmosal_mutex_delete(controller->mutex);
    }
    return NULL;
}

void mmfno_deinit(struct mmfno *controller)
{
    /* Stop the RX thread before releasing what it uses. */
    mmfno_datalink_deinit(controller->controller_llc.controller_dl);

    mmfno_rsp_queue_flush(controller);
    mmosal_queue_delete(controller->rsp_queue);
    mmosal_mutex_delete(controller->tx_mutex);
    mmosal_mutex_delete(controller->mutex);
}
