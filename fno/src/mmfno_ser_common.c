/*
 * Copyright 2026 Morse Micro
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>

#include "mmfno_llc.h"
#include "mmfno_ser_common.h"

#include "autogen/mmfno_internal.h"

bool mmagic_ser_string_raw_encoding_is_variable(void)
{
    uint32_t capabilities = mmfno_get()->controller_llc.capabilities;
    return (capabilities & MMAGIC_LLC_CAPABILITY_VARIABLE_LENGTH_STRING_ENCODING);
}

size_t mmfno_ser_string_encode_c_str(const char *str,
                                     size_t data_len,
                                     uint8_t *buf,
                                     size_t buf_len,
                                     size_t len_size)
{
    if (str == NULL || data_len == 0)
    {
        return 0;
    }

    if (len_size == 1U)
    {
        buf[0] = (uint8_t)data_len;
    }
    else if (len_size == 2U)
    {
        put_u16le(buf, (uint16_t)data_len);
    }
    else
    {
        put_u32le(buf, (uint32_t)data_len);
    }

    memcpy(buf + len_size, str, data_len);

    if (mmagic_ser_string_raw_encoding_is_variable())
    {
        return len_size + data_len;
    }
    else
    {
        /* Note that we assume the buffer was zeroed beforehand. */
        return buf_len;
    }
}
