#
# Copyright 2026 Morse Micro
#
# SPDX-License-Identifier: Apache-2.0
#
# FNO Controller core library.
#
# All paths are relative to the root of this library. Public headers are in include/, which must
# be added to the include path of anything that uses this library.
#

MMFNO_CORE_SRCS_C += src/mmfno.c
MMFNO_CORE_SRCS_C += src/mmfno_llc.c
MMFNO_CORE_SRCS_C += src/mmfno_m2m.c
MMFNO_CORE_SRCS_C += src/mmfno_ser_common.c
MMFNO_CORE_SRCS_C += src/autogen/mmfno_ser.c
MMFNO_CORE_SRCS_C += src/autogen/mmfno_api.c
MMFNO_CORE_SRCS_C += src/mmbuf.c

# Legacy names for the pre-rename Controller API. Not for new developments.
MMFNO_CORE_SRCS_H += include/mmagic_controller.h
MMFNO_CORE_SRCS_H += include/mmbuf.h
MMFNO_CORE_SRCS_H += include/mmfno.h
MMFNO_CORE_SRCS_H += include/mmfno_datalink.h
MMFNO_CORE_SRCS_H += include/mmfno_osal.h
MMFNO_CORE_SRCS_H += include/mmfno_utils.h
