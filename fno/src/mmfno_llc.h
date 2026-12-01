/*
 * Copyright 2026 Morse Micro
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdint.h>

#include "mmbuf.h"
#include "mmfno.h"
#include "mmfno_datalink.h"
#include "mmfno_utils.h"

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * Endianness macros (assuming little endian).
 */
#ifndef htole16
#define htole16(x) (x)
#endif

#ifndef le16toh
#define le16toh(x) (x)
#endif

#ifndef htole32
#define htole32(x) (x)
#endif

#ifndef le32toh
#define le32toh(x) (x)
#endif

#define MMAGIC_LLC_MIN_PROTOCOL_VERSION (1U)
MM_STATIC_ASSERT(MMAGIC_LLC_MIN_PROTOCOL_VERSION < UINT8_MAX,
                 "Minimum Protocol version must be uint8");
#define MMAGIC_LLC_MAX_PROTOCOL_VERSION (2U)
MM_STATIC_ASSERT(MMAGIC_LLC_MAX_PROTOCOL_VERSION < UINT8_MAX,
                 "Maximum Protocol version must be uint8");

/** The maximum size of packets we support */
#define MMAGIC_LLC_MAX_PACKET_SIZE 2048

/** Extracts the packet type from the TSEQ field */
#define MMAGIC_LLC_GET_PTYPE(x) ((x) >> 4)

/** Extracts the sequence number from the TSEQ field */
#define MMAGIC_LLC_GET_SEQ(x) ((x) & 0x0F)

/** Gets the next SEQ number */
#define MMAGIC_LLC_GET_NEXT_SEQ(x) ((x + 1) & 0x0F)

/** Sets the packet type and seq in the the TSEQ field */
#define MMAGIC_LLC_SET_TSEQ(t, s) (((t) << 4) | (s & 0x0F))

/* An invalid sequence ID that can never be encountered normally */
#define MMAGIC_LLC_INVALID_SEQUENCE 0xFF

/** Maximum number of streams possible. */
#define MMAGIC_LLC_MAX_STREAMS (8)

/**
 * The LLC uses these packet types to sequence communications between the
 * controller and the agent. This is encoded into 4 bits of the PTYPE/SEQ byte and
 * so is limited to 16 packet type entries at most.
 */
enum mmagic_llc_packet_type
{
    /** This is a command from the controller to the agent */
    MMAGIC_LLC_PTYPE_COMMAND = 0,

    /** This is a response from the agent to the controller. */
    MMAGIC_LLC_PTYPE_RESPONSE = 1,

    /** This is an unsolicited event from Agent to Controller. */
    MMAGIC_LLC_PTYPE_EVENT = 2,

    /** An unspecified error condition has occurred */
    MMAGIC_LLC_PTYPE_ERROR = 3,

    /** Instructs the agent to reset itself */
    MMAGIC_LLC_PTYPE_AGENT_RESET = 4,

    /** Notifies the controller that the agent was just reset or started */
    MMAGIC_LLC_PTYPE_AGENT_START_NOTIFICATION = 5,

    /** Notifies the other party that the referenced stream is invalid or not opened yet */
    MMAGIC_LLC_PTYPE_INVALID_STREAM = 8,

    /** Notifies the other party that a packet was missed due to a gap in the sequence numbers */
    MMAGIC_LLC_PTYPE_PACKET_LOSS_DETECTED = 9,

    /** Sent by the Controller to request the Agent to send a SYNC_RESP. Does not increment
     *  the sequence number counter. Sequence number counter is ignored by the Agent. */
    MMAGIC_LLC_PTYPE_SYNC_REQ = 10,

    /** Sent by the Agent in response to the Controller. Does not increment the sequence number
     *  counter. */
    MMAGIC_LLC_PTYPE_SYNC_RESP = 11,
};

/** Enumeration of bits in the Capabilities field of the LLC Sync Request/Response packets. */
enum mmagic_llc_capabilities
{
    /**
     * If this Capability is enabled by both the Controller and the Agent then string and raw
     * fields will be encoded with variable length. If not set then they must be padded to their
     * maximum length.
     */
    MMAGIC_LLC_CAPABILITY_VARIABLE_LENGTH_STRING_ENCODING = (1 << 0),
};

/** This is the header for a MMAGIC LLC packet */
struct MM_PACKED mmagic_llc_header
{
    /** Packet type and sequence number, cmd is upper nibble, seq is lower nibble */
    uint8_t tseq;
    /** Stream ID */
    uint8_t sid;
    /** Length of the llc packet not including the header. */
    uint16_t length;
};

/** LLC Sync Request: implicit protocol version 1 */
struct MM_PACKED mmagic_llc_sync_req_v1
{
    /** Token to match responses to requests. */
    uint8_t token[4];
};

struct MM_PACKED mmagic_llc_sync_req
{
    /** Version 1 subset */
    struct mmagic_llc_sync_req_v1 v1;
    /** LLC protocol version. */
    uint8_t protocol_version;
    /** Reserved */
    uint8_t reserved[3];
    /** Capabilities of the Controller. */
    uint32_t capabilities;
};

struct MM_PACKED mmagic_llc_sync_rsp_v1
{
    /** Token to match responses to requests. */
    uint8_t token[4];
    /** The last seen sequence number for Controller to Agent transmissions. */
    uint8_t last_seen_seq;
    /** LLC protocol version. */
    uint8_t protocol_version;
};

struct MM_PACKED mmagic_llc_sync_rsp
{
    /** Version 1 subset */
    struct mmagic_llc_sync_rsp_v1 v1;
    /** Reserved */
    uint8_t reserved[2];
    /** Capabilities accepted by the Agent. */
    uint32_t capabilities;
};

MM_STATIC_ASSERT(MM_MEMBER_SIZE(struct mmagic_llc_sync_req_v1, token) ==
                     MM_MEMBER_SIZE(struct mmagic_llc_sync_rsp_v1, token),
                 "REQ and RESP tokens must match");

MM_STATIC_ASSERT(MM_MEMBER_SIZE(struct mmagic_llc_sync_req_v1, token) == sizeof(uint32_t),
                 "Token must match generated token type");

/** Invalid token value in sync req/resp */
#define INVALID_TOKEN_U32 0U

struct mmbuf *mmagic_llc_controller_alloc_buffer_for_tx(struct mmfno *controller,
                                                        size_t header_size,
                                                        size_t payload_size);

enum mmfno_status mmagic_llc_controller_tx(struct mmfno *controller,
                                           enum mmagic_llc_packet_type ptype,
                                           uint8_t sid,
                                           struct mmbuf *tx_buffer);

void mmagic_llc_controller_rx_callback(struct mmfno_datalink *controller_dl,
                                       void *arg,
                                       struct mmbuf *rx_buffer);

#ifdef __cplusplus
}
#endif
