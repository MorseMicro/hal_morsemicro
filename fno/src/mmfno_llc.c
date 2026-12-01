/*
 * Copyright 2026 Morse Micro
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>

#include "mmfno_llc.h"
#include "mmfno_m2m.h"
#include "mmfno_osal.h"

#include "autogen/mmfno_internal.h"

struct mmbuf *mmagic_llc_controller_alloc_buffer_for_tx(struct mmfno *controller,
                                                        size_t header_size,
                                                        size_t payload_size)
{
    struct mmbuf *mmbuffer =
        mmfno_datalink_alloc_buffer_for_tx(controller->controller_llc.controller_dl,
                                           sizeof(struct mmagic_llc_header) + header_size,
                                           payload_size);

    return mmbuffer;
}

static void mmagic_llc_handle_sync_resp(struct mmfno *controller, struct mmbuf *rx_buffer)
{
    if (controller->controller_llc.sync.token == INVALID_TOKEN_U32)
    {
        mmosal_printf("MMAGIC_LLC: Unexpected sync response from agent\n");
        return;
    }

    uint32_t capabilities = 0;

    struct mmagic_llc_sync_rsp *sync_resp =
        (struct mmagic_llc_sync_rsp *)mmbuf_remove_from_start(rx_buffer, sizeof(*sync_resp));
    if (sync_resp != NULL)
    {
        capabilities = le32toh(sync_resp->capabilities);
    }
    else
    {
        sync_resp =
            (struct mmagic_llc_sync_rsp *)mmbuf_remove_from_start(rx_buffer, sizeof(sync_resp->v1));
    }

    /* Note: only v1 header is valid past this point. */
    if (sync_resp == NULL)
    {
        mmosal_printf("MMAGIC_LLC: Agent sync response has insufficient length %lu\n",
                      mmbuf_get_data_length(rx_buffer));
        controller->controller_llc.sync.status = MMFNO_STATUS_ERROR;
        return;
    }

    uint32_t received_token = INVALID_TOKEN_U32;
    memcpy(&received_token, sync_resp->v1.token, sizeof(sync_resp->v1.token));

    if (received_token == INVALID_TOKEN_U32 ||
        received_token != controller->controller_llc.sync.token)
    {
        mmosal_printf("MMAGIC_LLC: Agent sync response has bad token %lx, expected %lx\n",
                      received_token,
                      controller->controller_llc.sync.token);
        return;
    }

    /* Token was valid. Update status to OK, unless another error is observed */
    enum mmfno_status sync_status = MMFNO_STATUS_OK;
    if (sync_resp->v1.protocol_version < MMAGIC_LLC_MIN_PROTOCOL_VERSION ||
        sync_resp->v1.protocol_version > MMAGIC_LLC_MAX_PROTOCOL_VERSION)
    {
        mmosal_printf("MMAGIC_LLC: Agent has wrong protocol version %lu, expected %lu-%lu\n",
                      sync_resp->v1.protocol_version,
                      MMAGIC_LLC_MIN_PROTOCOL_VERSION,
                      MMAGIC_LLC_MAX_PROTOCOL_VERSION);
        sync_status = MMFNO_STATUS_BAD_VERSION;
    }

    controller->controller_llc.sync.status = sync_status;
    controller->controller_llc.sync.protocol_version = sync_resp->v1.protocol_version;
    controller->controller_llc.sync.capabilities = capabilities;

    if (sync_status == MMFNO_STATUS_OK)
    {
        /* If sync successful, apply negotiated settings to llc. */
        controller->controller_llc.capabilities = capabilities;
        controller->controller_llc.protocol_version = sync_resp->v1.protocol_version;

        /* Discard any stale response that pre-dates this sync. */
        mmfno_rsp_queue_flush(controller);

        controller->controller_llc.synced = true;
    }

    /* Clear the token last to signal to mmfno_agent_sync_locked(). */
    controller->controller_llc.sync.token = INVALID_TOKEN_U32;
}

void mmagic_llc_controller_rx_callback(struct mmfno_datalink *controller_dl,
                                       void *arg,
                                       struct mmbuf *rx_buffer)
{
    MM_UNUSED(controller_dl);
    if (rx_buffer == NULL)
    {
        /* Invalid packet received, ignore */
        mmosal_printf("MMAGIC_LLC: Received NULL packet!\n");
        return;
    }

    struct mmfno *controller = (struct mmfno *)arg;
    uint8_t seq;

    /* Extract received header */
    struct mmagic_llc_header *rxheader =
        (struct mmagic_llc_header *)mmbuf_remove_from_start(rx_buffer, sizeof(*rxheader));

    if (rxheader == NULL)
    {
        /* Invalid packet received, ignore */
        mmosal_printf("MMAGIC_LLC: Packet size too small %lu!\n", mmbuf_get_data_length(rx_buffer));
        /* We haven't seen a new seq number as the packet was invalid. Use the last_seen_seq
         * so the update on exit is a no-op */
        seq = controller->controller_llc.last_seen_seq;
        goto exit;
    }

    uint8_t sid = rxheader->sid;
    seq = MMAGIC_LLC_GET_SEQ(rxheader->tseq);
    enum mmagic_llc_packet_type ptype =
        (enum mmagic_llc_packet_type)MMAGIC_LLC_GET_PTYPE(rxheader->tseq);
    uint16_t length = rxheader->length;

    if (sid >= MMAGIC_LLC_MAX_STREAMS)
    {
        /* Invalid stream received, ignore */
        mmosal_printf("MMAGIC_LLC: Invalid stream ID %u!\n", sid);
        goto exit;
    }

    if (mmbuf_get_data_length(rx_buffer) < length)
    {
        mmosal_printf("MMAGIC_LLC: Buffer smaller than length specified (%u < %u)!\n",
                      mmbuf_get_data_length(rx_buffer),
                      length);
        goto exit;
    }

    /* Ignore if packet is a retransmission of a packet we have already seen, unless it is a
     * recovery packet. */
    if ((seq == controller->controller_llc.last_seen_seq) &&
        (ptype != MMAGIC_LLC_PTYPE_SYNC_RESP) &&
        (ptype != MMAGIC_LLC_PTYPE_AGENT_START_NOTIFICATION))
    {
        mmosal_printf("MMAGIC_LLC: Repeated packet dropped! (ptype %u, seq %u, sid %u, len %u)\n",
                      ptype,
                      seq,
                      sid,
                      length);
        goto exit;
    }

    /* Until a sync completes, RESPONSE and EVENT packets may be encoded with values the Agent
     * negotiated in a SYNC_RESP we did not receive, so they cannot be decoded safely. */
    if (!controller->controller_llc.synced &&
        ((ptype == MMAGIC_LLC_PTYPE_RESPONSE) || (ptype == MMAGIC_LLC_PTYPE_EVENT)))
    {
        mmosal_printf("MMAGIC_LLC: Dropped packet before sync (ptype %u, sid %u)\n", ptype, sid);
        goto exit;
    }

    switch (ptype)
    {
        case MMAGIC_LLC_PTYPE_RESPONSE:
            /* Response from agent, pass to appropriate stream queue */
            mmagic_m2m_controller_rx_callback(controller, sid, rx_buffer);

            /* mmagic_m2m_controller_rx_callback() takes ownership of rx_buffer, so we set the
             * reference to NULL here since we do not want it to be freed when this function
             * returns. */
            rx_buffer = NULL;
            break;

        case MMAGIC_LLC_PTYPE_EVENT:
            mmagic_m2m_controller_event_rx_callback(controller, sid, rx_buffer);

            /* mmagic_m2m_controller_event_rx_callback() takes ownership of rx_buffer, so we set
             * the reference to NULL here since we do not want it to be freed when this function
             * returns. */
            rx_buffer = NULL;
            break;

        case MMAGIC_LLC_PTYPE_ERROR:
            /* Log error and continue for now - we have to handle this explicitly or else we
             * could end up in an 'error loop' with both sides bouncing the error back and
             * forth. */
            mmosal_printf("MMAGIC_LLC: Received error event from agent!\n");
            break;

        case MMAGIC_LLC_PTYPE_AGENT_START_NOTIFICATION:
            /* Display a log message if a START notification is received after sync is established
             * (indicated by non-zero protocol version) as this likely indicates that the chip
             * rebooted. */
            if (controller->controller_llc.protocol_version != 0)
            {
                mmosal_printf("MMAGIC_LLC: Received agent START event after sync completed\n");
            }
            mmagic_m2m_controller_agent_started(controller);
            if (controller->agent_start_cb)
            {
                controller->agent_start_cb(controller, controller->agent_start_arg);
            }
            break;

        case MMAGIC_LLC_PTYPE_INVALID_STREAM:
            mmosal_printf("MMAGIC_LLC: Agent reports invalid stream!\n");
            break;

        case MMAGIC_LLC_PTYPE_PACKET_LOSS_DETECTED:
            mmosal_printf("MMAGIC_LLC: Agent reports packet loss!\n");
            break;

        case MMAGIC_LLC_PTYPE_SYNC_RESP:
            mmagic_llc_handle_sync_resp(controller, rx_buffer);
            break;

        case MMAGIC_LLC_PTYPE_COMMAND:
        case MMAGIC_LLC_PTYPE_AGENT_RESET:
        case MMAGIC_LLC_PTYPE_SYNC_REQ:
        default:
            /* We have encountered an unexpected command or error. */
            mmosal_printf("MMAGIC_LLC: Received invalid packet of ptype: %u\n", ptype);
            break;
    }

    /* Check if we missed a packet */
    if ((seq != MMAGIC_LLC_GET_NEXT_SEQ(controller->controller_llc.last_seen_seq)) &&
        (controller->controller_llc.last_seen_seq != MMAGIC_LLC_INVALID_SEQUENCE) &&
        (ptype != MMAGIC_LLC_PTYPE_AGENT_START_NOTIFICATION))
    {
        /* We have encountered an out of order sequence */
        mmosal_printf("MMAGIC_LLC: Observed packet loss - seq num observed: %u expected: %u\n",
                      seq,
                      MMAGIC_LLC_GET_NEXT_SEQ(controller->controller_llc.last_seen_seq));
    }

exit:
    mmbuf_release(rx_buffer);

    /* We always update the last seen sequence number even if we dropped the packet above */
    controller->controller_llc.last_seen_seq = seq;
}

enum mmfno_status mmagic_llc_controller_tx(struct mmfno *controller,
                                           enum mmagic_llc_packet_type ptype,
                                           uint8_t sid,
                                           struct mmbuf *tx_buffer)
{
    struct mmagic_llc_header *txheader;
    if (tx_buffer == NULL)
    {
        return MMFNO_STATUS_INVALID_ARG;
    }

    uint32_t payload_len = mmbuf_get_data_length(tx_buffer);
    if (payload_len > UINT16_MAX)
    {
        mmbuf_release(tx_buffer);
        return MMFNO_STATUS_INVALID_ARG;
    }

    if (mmbuf_available_space_at_start(tx_buffer) < sizeof(*txheader))
    {
        mmbuf_release(tx_buffer);
        return MMFNO_STATUS_NO_MEM;
    }

    txheader = (struct mmagic_llc_header *)mmbuf_prepend(tx_buffer, sizeof(*txheader));
    txheader->sid = sid;
    txheader->length = payload_len;

    /* We take the mutex here to make tx_seq transmission thread safe */
    mmosal_mutex_get(controller->tx_mutex, UINT32_MAX);
    uint8_t sent_seq = MMAGIC_LLC_GET_NEXT_SEQ(controller->controller_llc.last_sent_seq);
    txheader->tseq = MMAGIC_LLC_SET_TSEQ(ptype, sent_seq);

    /* Send the buffer - tx_buffer will be freed by mmhal_datalink */
    enum mmfno_status status = MMFNO_STATUS_TX_ERROR;
    if (mmfno_datalink_tx_buffer(controller->controller_llc.controller_dl, tx_buffer) > 0)
    {
        status = MMFNO_STATUS_OK;
        /* A SYNC_REQ only reserves the next sequence number; it is committed once the handshake
         * is confirmed. */
        if (ptype != MMAGIC_LLC_PTYPE_SYNC_REQ)
        {
            controller->controller_llc.last_sent_seq = sent_seq;
        }
    }
    mmosal_mutex_release(controller->tx_mutex);
    return status;
}
