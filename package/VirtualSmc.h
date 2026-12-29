/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* Pure-C read-only virtual AppleSMC protocol helpers (80-byte LP64/arm64 SMCKeyData_t ABI).
 * Exposes real SM8550 TSENS CPU/GPU die temperatures, battery temperature, board/skin NTC
 * thermistors, and battery/DC-in/system power telemetry (PB0R/PDTR/PSTR, flt Watts) to macOS
 * monitoring tools (LemonMonitor, Stats, iStat Menus, iStat) while strictly rejecting writes
 * and returning kSMCKeyNotFound (0x84) for all unimplemented power/battery control keys so
 * powerd/IOPMrootDomain stay on ShengBattery and AppleSMCSensorDispatcher. */
#ifndef SHENG_VIRTUAL_SMC_H
#define SHENG_VIRTUAL_SMC_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "ThermalProbe.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SHENG_VSMC_RO_CONST
#ifdef __APPLE__
#define SHENG_VSMC_RO_CONST __attribute__((section("__DATA_CONST,__const")))
#else
#define SHENG_VSMC_RO_CONST
#endif
#endif

/* AppleSMCClient externalMethod selectors (standard macOS AppleSMC ABI). */
enum {
    SHENG_SMC_SEL_OPEN             = 0u,
    SHENG_SMC_SEL_CLOSE            = 1u,
    SHENG_SMC_SEL_HANDLE_YPC_EVENT = 2u,
    SHENG_SMC_SELECTORS            = 3u,
};

/* SMC command codes (SMCKeyData_t.data8). */
enum {
    SHENG_SMC_CMD_READ_KEY           = 5u,
    SHENG_SMC_CMD_WRITE_KEY          = 6u,
    SHENG_SMC_CMD_GET_KEY_FROM_INDEX = 8u,
    SHENG_SMC_CMD_READ_KEYINFO       = 9u,
    SHENG_SMC_CMD_READ_PLIMIT        = 11u,
    SHENG_SMC_CMD_READ_VERS          = 12u,
};

/* SMC result codes (SMCKeyData_t.result). */
enum {
    SHENG_SMC_OK            = 0x00u,
    SHENG_SMC_BAD_CMD       = 0x82u,
    SHENG_SMC_KEY_NOT_FOUND = 0x84u,
    SHENG_SMC_NOT_WRITABLE  = 0x85u,
    SHENG_SMC_ATTR_READ     = 0x80u,
};

#define SHENG_SMC_FOURCC(a, b, c, d) \
    (((uint32_t)(uint8_t)(a) << 24) | ((uint32_t)(uint8_t)(b) << 16) | \
     ((uint32_t)(uint8_t)(c) << 8)  | ((uint32_t)(uint8_t)(d)))

#define SHENG_SMC_TYPE_UI8  SHENG_SMC_FOURCC('u', 'i', '8', ' ')
#define SHENG_SMC_TYPE_UI32 SHENG_SMC_FOURCC('u', 'i', '3', '2')
#define SHENG_SMC_TYPE_SP78 SHENG_SMC_FOURCC('s', 'p', '7', '8')
#define SHENG_SMC_TYPE_FLT  SHENG_SMC_FOURCC('f', 'l', 't', ' ')

/* Exact 80-byte macOS LP64/arm64 SMCKeyData_t layout (natural alignment, NOT packed). */
typedef struct {
    uint8_t  major;
    uint8_t  minor;
    uint8_t  build;
    uint8_t  reserved[1];
    uint16_t release;
} ShengSmcVers;

typedef struct {
    uint16_t version;
    uint16_t length;
    uint32_t cpuPLimit;
    uint32_t gpuPLimit;
    uint32_t memPLimit;
} ShengSmcPLimit;

typedef struct {
    uint32_t dataSize;
    uint32_t dataType;
    uint8_t  dataAttributes;
} ShengSmcKeyInfo;

typedef struct {
    uint32_t        key;
    ShengSmcVers    vers;
    ShengSmcPLimit  pLimitData;
    ShengSmcKeyInfo keyInfo;
    uint8_t         result;
    uint8_t         status;
    uint8_t         data8;
    uint32_t        data32;
    uint8_t         bytes[32];
} ShengSmcKeyData;

#if defined(__cplusplus)
static_assert(sizeof(ShengSmcKeyData) == 80, "SMCKeyData_t size must be 80 bytes");
static_assert(offsetof(ShengSmcKeyData, keyInfo) == 28, "SMCKeyData_t.keyInfo offset");
static_assert(offsetof(ShengSmcKeyData, result) == 40, "SMCKeyData_t.result offset");
static_assert(offsetof(ShengSmcKeyData, data8) == 42, "SMCKeyData_t.data8 offset");
static_assert(offsetof(ShengSmcKeyData, data32) == 44, "SMCKeyData_t.data32 offset");
static_assert(offsetof(ShengSmcKeyData, bytes) == 48, "SMCKeyData_t.bytes offset");
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(ShengSmcKeyData) == 80, "SMCKeyData_t size must be 80 bytes");
_Static_assert(offsetof(ShengSmcKeyData, keyInfo) == 28, "SMCKeyData_t.keyInfo offset");
_Static_assert(offsetof(ShengSmcKeyData, result) == 40, "SMCKeyData_t.result offset");
_Static_assert(offsetof(ShengSmcKeyData, data8) == 42, "SMCKeyData_t.data8 offset");
_Static_assert(offsetof(ShengSmcKeyData, data32) == 44, "SMCKeyData_t.data32 offset");
_Static_assert(offsetof(ShengSmcKeyData, bytes) == 48, "SMCKeyData_t.bytes offset");
#endif

#define SHENG_VSMC_POWER_NONE INT32_MIN

/* Live thermal & power snapshot fed into virtual SMC queries
 * (temperatures in millidegrees C or THERMAL_NONE; powers in milliwatts or SHENG_VSMC_POWER_NONE). */
typedef struct {
    int32_t cpu_d0_mc;    /* A510 E-cluster die temp */
    int32_t cpu_d1_mc;    /* Gold A715/A710 cluster die temp */
    int32_t cpu_d2_mc;    /* Prime X3 die temp */
    int32_t gpu_mc;       /* Adreno 740 die temp */
    int32_t batt_mc;      /* Battery pack temp */
    int32_t skin_mc;      /* Chassis virtual skin temp */
    int32_t board_cpu_mc; /* Motherboard CPU NTC temp */
    int32_t batt_mw;      /* Battery net power in mW (+charging, -discharging, 0 bypass) */
    int32_t dcin_mw;      /* DC-In / USB adapter real-time input power in mW (>= 0) */
    int32_t sys_mw;       /* System total real-time power in mW (>= 0) */
} ShengVsmcSensors;

enum {
    SHENG_VSMC_SRC_KEY_COUNT = 0u,
    SHENG_VSMC_SRC_FAN_COUNT = 1u,
    SHENG_VSMC_SRC_CPU_MAX   = 2u,
    SHENG_VSMC_SRC_CPU_D2    = 3u,
    SHENG_VSMC_SRC_CPU_D1    = 4u,
    SHENG_VSMC_SRC_CPU_D0    = 5u,
    SHENG_VSMC_SRC_GPU       = 6u,
    SHENG_VSMC_SRC_BATT      = 7u,
    SHENG_VSMC_SRC_SKIN      = 8u,
    SHENG_VSMC_SRC_BOARD_CPU = 9u,
    SHENG_VSMC_SRC_PWR_BATT  = 10u,
    SHENG_VSMC_SRC_PWR_DCIN  = 11u,
    SHENG_VSMC_SRC_PWR_SYS   = 12u,
};

typedef struct {
    uint32_t key;
    uint32_t dataType;
    uint8_t  dataSize;
    uint8_t  source;
} ShengVsmcEntry;

/* Sorted canonical read-only sensor keys (power PB0R/PDTR/PSTR `flt ` + Apple Silicon Tp/Tg `flt ` + universal TC/TG/TB/Ts `sp78`). */
static const ShengVsmcEntry kShengVsmcKeys[] SHENG_VSMC_RO_CONST = {
    { SHENG_SMC_FOURCC('#', 'K', 'E', 'Y'), SHENG_SMC_TYPE_UI32, 4u, SHENG_VSMC_SRC_KEY_COUNT },
    { SHENG_SMC_FOURCC('F', 'N', 'u', 'm'), SHENG_SMC_TYPE_UI8,  1u, SHENG_VSMC_SRC_FAN_COUNT },
    { SHENG_SMC_FOURCC('P', 'B', '0', 'R'), SHENG_SMC_TYPE_FLT,  4u, SHENG_VSMC_SRC_PWR_BATT },
    { SHENG_SMC_FOURCC('P', 'D', 'T', 'R'), SHENG_SMC_TYPE_FLT,  4u, SHENG_VSMC_SRC_PWR_DCIN },
    { SHENG_SMC_FOURCC('P', 'S', 'T', 'R'), SHENG_SMC_TYPE_FLT,  4u, SHENG_VSMC_SRC_PWR_SYS },
    { SHENG_SMC_FOURCC('T', 'B', '0', 'T'), SHENG_SMC_TYPE_SP78, 2u, SHENG_VSMC_SRC_BATT },
    { SHENG_SMC_FOURCC('T', 'B', '1', 'T'), SHENG_SMC_TYPE_SP78, 2u, SHENG_VSMC_SRC_BATT },
    { SHENG_SMC_FOURCC('T', 'C', '0', 'D'), SHENG_SMC_TYPE_SP78, 2u, SHENG_VSMC_SRC_CPU_D2 },
    { SHENG_SMC_FOURCC('T', 'C', '0', 'E'), SHENG_SMC_TYPE_SP78, 2u, SHENG_VSMC_SRC_CPU_D1 },
    { SHENG_SMC_FOURCC('T', 'C', '0', 'F'), SHENG_SMC_TYPE_SP78, 2u, SHENG_VSMC_SRC_CPU_D0 },
    { SHENG_SMC_FOURCC('T', 'C', '0', 'P'), SHENG_SMC_TYPE_SP78, 2u, SHENG_VSMC_SRC_CPU_MAX },
    { SHENG_SMC_FOURCC('T', 'G', '0', 'P'), SHENG_SMC_TYPE_SP78, 2u, SHENG_VSMC_SRC_GPU },
    { SHENG_SMC_FOURCC('T', 'g', '0', '5'), SHENG_SMC_TYPE_FLT,  4u, SHENG_VSMC_SRC_GPU },
    { SHENG_SMC_FOURCC('T', 'p', '0', '1'), SHENG_SMC_TYPE_FLT,  4u, SHENG_VSMC_SRC_CPU_D2 },
    { SHENG_SMC_FOURCC('T', 'p', '0', '5'), SHENG_SMC_TYPE_FLT,  4u, SHENG_VSMC_SRC_CPU_D1 },
    { SHENG_SMC_FOURCC('T', 'p', '0', '9'), SHENG_SMC_TYPE_FLT,  4u, SHENG_VSMC_SRC_CPU_D0 },
    { SHENG_SMC_FOURCC('T', 's', '0', 'P'), SHENG_SMC_TYPE_SP78, 2u, SHENG_VSMC_SRC_SKIN },
    { SHENG_SMC_FOURCC('T', 's', '0', 'S'), SHENG_SMC_TYPE_SP78, 2u, SHENG_VSMC_SRC_BOARD_CPU },
};
#define SHENG_VSMC_KEY_COUNT ((uint32_t)(sizeof(kShengVsmcKeys) / sizeof(kShengVsmcKeys[0])))

/* Compute real-time battery, DC-In, and system total power in milliwatts from ShengBattery snapshots. */
static inline void sheng_vsmc_compute_power_mw(
    int32_t batt_stage,
    int32_t batt_flags,
    int32_t batt_mv,
    int32_t batt_ma,
    int32_t usb_online,
    int32_t usb_mv,
    int32_t usb_ma,
    int32_t pump_ok0,
    int32_t pump_ok1,
    int32_t pump_i0_ma,
    int32_t pump_i1_ma,
    int32_t pump_mv,
    ShengVsmcSensors *out)
{
    if (!out) return;
    out->batt_mw = SHENG_VSMC_POWER_NONE;
    out->dcin_mw = SHENG_VSMC_POWER_NONE;
    out->sys_mw  = SHENG_VSMC_POWER_NONE;

    int batt_valid = 0;
    if (batt_stage >= 3 && (batt_flags & 1) != 0 &&
        batt_mv > 2000 && batt_mv < 20000 &&
        batt_ma > -30000 && batt_ma < 30000) {
        const int64_t mw = ((int64_t)batt_mv * (int64_t)batt_ma) / 1000;
        out->batt_mw = (int32_t)mw;
        batt_valid = 1;
    }

    int dcin_valid = 0;
    if (usb_online == 0) {
        out->dcin_mw = 0;
        dcin_valid = 1;
    } else if (usb_online > 0 && usb_mv > 0 && usb_mv < 30000 && usb_ma >= 0 && usb_ma < 20000) {
        int64_t mw = ((int64_t)usb_mv * (int64_t)usb_ma) / 1000;
        if (pump_mv > 0 && pump_mv < 30000) {
            int64_t pump_ma = 0;
            if (pump_ok0 > 0 && pump_i0_ma > 0 && pump_i0_ma < 20000) pump_ma += pump_i0_ma;
            if (pump_ok1 > 0 && pump_i1_ma > 0 && pump_i1_ma < 20000) pump_ma += pump_i1_ma;
            mw += ((int64_t)pump_mv * pump_ma) / 1000;
        }
        if (mw < 0) mw = 0;
        if (mw > 250000) mw = 250000;
        out->dcin_mw = (int32_t)mw;
        dcin_valid = 1;
    }

    if (dcin_valid && batt_valid) {
        /* 能量守恒：整机功耗 = DC-In 输入功率 - 电池净充入功率（放电时 batt_mw < 0，减负得正） */
        int64_t net = (int64_t)out->dcin_mw - (int64_t)out->batt_mw;
        if (net < 0) net = 0;
        if (net > 250000) net = 250000;
        out->sys_mw = (int32_t)net;
    } else if (batt_valid && out->batt_mw < 0) {
        out->sys_mw = -out->batt_mw;
    } else if (dcin_valid && out->dcin_mw > 0) {
        out->sys_mw = out->dcin_mw;
    }
}

static inline int32_t sheng_vsmc_cpu_max_mc(const ShengVsmcSensors *s)
{
    int32_t best = THERMAL_NONE;
    const int32_t vals[3] = { s->cpu_d0_mc, s->cpu_d1_mc, s->cpu_d2_mc };
    for (unsigned i = 0u; i < 3u; ++i) {
        if (vals[i] != THERMAL_NONE && (best == THERMAL_NONE || vals[i] > best)) best = vals[i];
    }
    return best;
}

static inline int32_t sheng_vsmc_resolve_mc(uint8_t src, const ShengVsmcSensors *s)
{
    if (!s) return THERMAL_NONE;
    switch (src) {
    case SHENG_VSMC_SRC_CPU_MAX:   return sheng_vsmc_cpu_max_mc(s);
    case SHENG_VSMC_SRC_CPU_D2:    return s->cpu_d2_mc;
    case SHENG_VSMC_SRC_CPU_D1:    return s->cpu_d1_mc;
    case SHENG_VSMC_SRC_CPU_D0:    return s->cpu_d0_mc;
    case SHENG_VSMC_SRC_GPU:       return s->gpu_mc;
    case SHENG_VSMC_SRC_BATT:      return s->batt_mc;
    case SHENG_VSMC_SRC_SKIN:      return s->skin_mc;
    case SHENG_VSMC_SRC_BOARD_CPU: return s->board_cpu_mc;
    case SHENG_VSMC_SRC_PWR_BATT:  return s->batt_mw;
    case SHENG_VSMC_SRC_PWR_DCIN:  return s->dcin_mw;
    case SHENG_VSMC_SRC_PWR_SYS:   return s->sys_mw;
    default:                       return THERMAL_NONE;
    }
}

static inline void sheng_vsmc_encode_sp78(int32_t mc, uint8_t out[2])
{
    if (mc > 127000) mc = 127000;
    if (mc < -127000) mc = -127000;
    const int32_t scaled = (mc * 256) / 1000;
    const uint16_t raw = (uint16_t)(int16_t)scaled;
    out[0] = (uint8_t)(raw >> 8);
    out[1] = (uint8_t)(raw & 0xffu);
}

/* 纯整数转 IEEE-754 单精度浮点（小端），避免在 XNU ARM64e 内核中发射 scvtf/fdiv 触发 FPU Trap 或破坏用户态寄存器。 */
static inline void sheng_vsmc_encode_flt(int32_t mc, uint8_t out[4])
{
    if (mc == 0) {
        out[0] = 0u; out[1] = 0u; out[2] = 0u; out[3] = 0u;
        return;
    }
    uint32_t sign = 0u;
    uint64_t mag;
    if (mc < 0) {
        sign = 0x80000000u;
        mag = (uint64_t)(-(int64_t)mc);
    } else {
        mag = (uint64_t)mc;
    }
    int exp = 0;
    if (mag >= 1000ULL) {
        while (exp < 30 && (mag >> (exp + 1)) >= 1000ULL) ++exp;
    } else {
        while (exp > -10 && (mag << (-exp)) < 1000ULL) --exp;
    }
    const int shift = 23 - exp;
    const uint64_t scaled = (shift >= 0) ? (mag << shift) : (mag >> (-shift));
    uint64_t sig = scaled / 1000ULL;
    const uint64_t rem = scaled % 1000ULL;
    if (rem > 500ULL || (rem == 500ULL && (sig & 1ULL) != 0ULL)) {
        ++sig;
    }
    if (sig >= (1ULL << 24)) {
        sig >>= 1;
        ++exp;
    }
    const uint32_t bits = sign | ((uint32_t)(exp + 127) << 23) | ((uint32_t)sig & 0x7fffffu);
    out[0] = (uint8_t)(bits & 0xffu);
    out[1] = (uint8_t)((bits >> 8) & 0xffu);
    out[2] = (uint8_t)((bits >> 16) & 0xffu);
    out[3] = (uint8_t)((bits >> 24) & 0xffu);
}

static inline const ShengVsmcEntry *sheng_vsmc_find_key(uint32_t key)
{
    for (uint32_t i = 0u; i < SHENG_VSMC_KEY_COUNT; ++i) {
        if (kShengVsmcKeys[i].key == key) return &kShengVsmcKeys[i];
    }
    return NULL;
}

/* Handle one AppleSMCClient selector-2 (kSMCHandleYPCEvent) 80-byte request. */
static inline void sheng_vsmc_handle(
    const ShengSmcKeyData *in,
    ShengSmcKeyData *out,
    const ShengVsmcSensors *sensors)
{
    if (!in || !out) return;
    memset(out, 0, sizeof(*out));
    out->key = in->key;
    out->data8 = in->data8;

    switch (in->data8) {
    case SHENG_SMC_CMD_READ_VERS:
        out->vers.major = 2u;
        out->vers.minor = 73u;
        out->vers.build = 0u;
        out->vers.release = 0x0001u;
        out->result = SHENG_SMC_OK;
        return;

    case SHENG_SMC_CMD_READ_PLIMIT:
        out->pLimitData.version = 1u;
        out->pLimitData.length = 16u;
        out->result = SHENG_SMC_OK;
        return;

    case SHENG_SMC_CMD_GET_KEY_FROM_INDEX:
        if (in->data32 >= SHENG_VSMC_KEY_COUNT) {
            out->result = SHENG_SMC_KEY_NOT_FOUND;
            return;
        }
        out->key = kShengVsmcKeys[in->data32].key;
        out->data32 = in->data32;
        out->result = SHENG_SMC_OK;
        return;

    case SHENG_SMC_CMD_READ_KEYINFO: {
        const ShengVsmcEntry *e = sheng_vsmc_find_key(in->key);
        if (!e) {
            out->result = SHENG_SMC_KEY_NOT_FOUND;
            return;
        }
        out->keyInfo.dataSize = e->dataSize;
        out->keyInfo.dataType = e->dataType;
        out->keyInfo.dataAttributes = SHENG_SMC_ATTR_READ;
        out->result = SHENG_SMC_OK;
        return;
    }

    case SHENG_SMC_CMD_READ_KEY: {
        const ShengVsmcEntry *e = sheng_vsmc_find_key(in->key);
        if (!e) {
            out->result = SHENG_SMC_KEY_NOT_FOUND;
            return;
        }
        out->keyInfo.dataSize = e->dataSize;
        out->keyInfo.dataType = e->dataType;
        out->keyInfo.dataAttributes = SHENG_SMC_ATTR_READ;
        if (e->source == SHENG_VSMC_SRC_KEY_COUNT) {
            const uint32_t n = SHENG_VSMC_KEY_COUNT;
            out->bytes[0] = (uint8_t)(n >> 24);
            out->bytes[1] = (uint8_t)(n >> 16);
            out->bytes[2] = (uint8_t)(n >> 8);
            out->bytes[3] = (uint8_t)(n & 0xffu);
            out->result = SHENG_SMC_OK;
            return;
        }
        if (e->source == SHENG_VSMC_SRC_FAN_COUNT) {
            out->bytes[0] = 0u;
            out->result = SHENG_SMC_OK;
            return;
        }
        const int32_t mc = sheng_vsmc_resolve_mc(e->source, sensors);
        if (mc == THERMAL_NONE) {
            out->result = SHENG_SMC_KEY_NOT_FOUND;
            return;
        }
        if (e->dataType == SHENG_SMC_TYPE_FLT) {
            sheng_vsmc_encode_flt(mc, out->bytes);
        } else {
            sheng_vsmc_encode_sp78(mc, out->bytes);
        }
        out->result = SHENG_SMC_OK;
        return;
    }

    case SHENG_SMC_CMD_WRITE_KEY:
        out->result = SHENG_SMC_NOT_WRITABLE;
        return;

    default:
        out->result = SHENG_SMC_BAD_CMD;
        return;
    }
}

#ifdef __cplusplus
}
#endif

#endif
