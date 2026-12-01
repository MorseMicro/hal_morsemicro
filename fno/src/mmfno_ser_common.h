/*
 * Copyright 2026 Morse Micro
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

static inline void put_u16le(uint8_t *buf, uint16_t val)
{
    buf[0] = (uint8_t)(val & 0xFF);
    buf[1] = (uint8_t)((val >> 8) & 0xFF);
}

static inline void put_u32le(uint8_t *buf, uint32_t val)
{
    buf[0] = (uint8_t)(val & 0xFF);
    buf[1] = (uint8_t)((val >> 8) & 0xFF);
    buf[2] = (uint8_t)((val >> 16) & 0xFF);
    buf[3] = (uint8_t)((val >> 24) & 0xFF);
}

static inline void put_u64le(uint8_t *buf, uint64_t val)
{
    put_u32le(buf, (uint32_t)(val & 0xFFFFFFFFU));
    put_u32le(buf + 4, (uint32_t)(val >> 32));
}

static inline uint16_t get_u16le(const uint8_t *buf)
{
    return (uint16_t)buf[0] | ((uint16_t)buf[1] << 8);
}

static inline uint32_t get_u32le(const uint8_t *buf)
{
    return (uint32_t)buf[0] |
           ((uint32_t)buf[1] << 8) |
           ((uint32_t)buf[2] << 16) |
           ((uint32_t)buf[3] << 24);
}

static inline uint64_t get_u64le(const uint8_t *buf)
{
    return (uint64_t)get_u32le(buf) | ((uint64_t)get_u32le(buf + 4) << 32);
}

bool mmagic_ser_string_raw_encoding_is_variable(void);

/**
 * Generic encoder for a null-terminated C string into the length-prefixed
 * (possibly fixed-size) wire format.
 *
 * When fixed-size encoding is in effect, @buf is padded to @buf_len.
 *
 * @warning @p data_len must be pre-validated to ensure that the string will fit in the buffer.
 *
 * @param str The string to encode.
 * @param data_len Length of the string to encode, including null terminator.
 * @param buf Buffer to encode into.
 * @param buf_len Length of the buffer to encode to. Must exactly match the fixed-size encoded
 *                size used by the per-maximum-length encoders, i.e. (@p len_size + maxlen + 1)
 *                This is what MMAGIC_SER_MAX_stringN expands to, and it is what callers are
 *                expected to pass.
 * @param len_size Size of the length field to be prefixed (1, 2, 4 bytes).
 *
 * @return 0 on error, otherwise the actual encoded length.
 */
size_t mmfno_ser_string_encode_c_str(const char *str,
                                     size_t data_len,
                                     uint8_t *buf,
                                     size_t buf_len,
                                     size_t len_size);

#ifdef __cplusplus
}
#endif
