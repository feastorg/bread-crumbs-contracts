#ifndef RLHT_OPS_H
#define RLHT_OPS_H

#include "crumbs.h"

/* CRUMBS_DEFINE_FAMILY / CRUMBS_DEFINE_PAYLOAD arrived in CRUMBS 0.14.0; an
 * older crumbs_ops.h exists but lacks them, which fails far below here. */
#if !defined(CRUMBS_VERSION) || CRUMBS_VERSION < 1400
#error "bread-crumbs-contracts needs CRUMBS 0.14.0 or newer"
#endif

#include "crumbs_message_helpers.h"
#include "crumbs_ops.h"
#include "bread_caps.h"
#include "bread_common_ops.h"
#include "bread_watchdog.h"

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * Type and opcodes, declared once: the build fails on a duplicate opcode,
 * an opcode above 0xFF or equal to one CRUMBS reserves (0xFD and 0xFE, and
 * 0x00 from CRUMBS 0.18.0), an opcode equal to a bread-common one
 * (0x7A-0x7F, BREAD_COMMON_OPS), or a type of 0x00. Each payload
 * layout is declared once below and packed and unpacked through the
 * generated codec by the wrappers here; Slice firmware is meant to use the
 * same pack/unpack (feastorg/Slice_RLHT#11, feastorg/Slice_DCMT#28).
 */
#define RLHT_OPS(X)                                                    \
    X(RLHT_OP_SET_MODE, 0x01)      /* rlht_set_mode, 1 byte */         \
    X(RLHT_OP_SET_SETPOINTS, 0x02) /* rlht_set_setpoints, 4 bytes */   \
    X(RLHT_OP_SET_PID, 0x03)       /* rlht_set_pid, 6 bytes */         \
    X(RLHT_OP_SET_PERIODS, 0x04)   /* rlht_set_periods, 4 bytes */     \
    X(RLHT_OP_SET_TC_SELECT, 0x05) /* rlht_set_tc_select, 2 bytes */   \
    X(RLHT_OP_SET_OPEN_DUTY, 0x06) /* rlht_set_open_duty, 2 bytes */   \
    X(RLHT_OP_SET_PID_PCT, 0x07)   /* rlht_set_pid_pct, 12 bytes */    \
    X(RLHT_OP_GET_STATE, 0x80)     /* reply rlht_state, 19 or 20 bytes */
CRUMBS_DEFINE_FAMILY(RLHT, 0x01, RLHT_OPS)
BREAD_CHECK_FAMILY_OPS(RLHT, RLHT_OPS)

#define RLHT_MODULE_VER_MAJOR 1
#define RLHT_MODULE_VER_MINOR 0
#define RLHT_MODULE_VER_PATCH 0

#define RLHT_MODE_CLOSED_LOOP 0x00
#define RLHT_MODE_OPEN_LOOP 0x01

/* SET_MODE: [mode:u8] (RLHT_MODE_*) */
#define RLHT_SET_MODE_FIELDS(X) X(u8, mode)
CRUMBS_DEFINE_PAYLOAD(rlht_set_mode, 1, RLHT_SET_MODE_FIELDS)

/* SET_SETPOINTS: [sp1:i16][sp2:i16], deci-degrees C. Firmware advertising
   RLHT_CAP_SETPOINT_LIMITS refuses it in open loop with
   BREAD_REFUSE_WRONG_MODE when either setpoint is above 0. Two setpoints
   at or below 0 are off and may be accepted in open loop; firmware before
   Slice_RLHT#97 refuses those too, and in open loop both heaters are off
   either way. It refuses a setpoint above its build-time
   ceiling with BREAD_REFUSE_UNDEFINED_VALUE, storing neither; the ceiling
   is the firmware's (Slice_RLHT defaults to 500 C). Without it, any value
   is stored in either mode, and one sent in open loop heats at the next
   switch to closed loop. */
#define RLHT_SET_SETPOINTS_FIELDS(X) X(i16, sp1_deci_c) X(i16, sp2_deci_c)
CRUMBS_DEFINE_PAYLOAD(rlht_set_setpoints, 4, RLHT_SET_SETPOINTS_FIELDS)

/* SET_PID: [kp1][ki1][kd1][kp2][ki2][kd2], each u8, gain x10 */
#define RLHT_SET_PID_FIELDS(X) \
    X(u8, kp1_x10)             \
    X(u8, ki1_x10)             \
    X(u8, kd1_x10)             \
    X(u8, kp2_x10)             \
    X(u8, ki2_x10)             \
    X(u8, kd2_x10)
CRUMBS_DEFINE_PAYLOAD(rlht_set_pid, 6, RLHT_SET_PID_FIELDS)

/* SET_PID wide form, on firmware that advertises RLHT_CAP_PID_X1000:
   [kp1][ki1][kd1][kp2][ki2][kd2], each u16, gain x1000 (0 to 65.535). Such
   firmware takes exactly 6 or 12 bytes and refuses any other length with
   BREAD_REFUSE_MALFORMED. Send the 12-byte form only when the capability
   is advertised: older firmware would read its first 6 bytes as u8 x10
   gains. */
#define RLHT_SET_PID_X1000_FIELDS(X) \
    X(u16, kp1_x1000)                \
    X(u16, ki1_x1000)                \
    X(u16, kd1_x1000)                \
    X(u16, kp2_x1000)                \
    X(u16, ki2_x1000)                \
    X(u16, kd2_x1000)
CRUMBS_DEFINE_PAYLOAD(rlht_set_pid_x1000, 12, RLHT_SET_PID_X1000_FIELDS)

#define RLHT_SET_PID_PAYLOAD_LEN 6
#define RLHT_SET_PID_X1000_PAYLOAD_LEN 12
CRUMBS_STATIC_ASSERT(RLHT_SET_PID_PAYLOAD_LEN == rlht_set_pid_wire_size,
                     "RLHT_SET_PID_PAYLOAD_LEN must equal the rlht_set_pid field list");
CRUMBS_STATIC_ASSERT(RLHT_SET_PID_X1000_PAYLOAD_LEN == rlht_set_pid_x1000_wire_size,
                     "RLHT_SET_PID_X1000_PAYLOAD_LEN must equal the rlht_set_pid_x1000 field list");

/*
 * SET_PID's gains are in milliseconds of relay on-time: kp in ms per C of
 * error, ki in ms per (C s), kd in ms s per C. The PID's output is the
 * on-time, 0 to the relay period.
 *
 * SET_PID_PCT (12 bytes), on firmware that advertises RLHT_CAP_PID_PERCENT:
 * [kp1][ki1][kd1][kp2][ki2][kd2], each u16, gain x100 (0 to 655.35), in
 * percent of the heater's relay period: kp in % per C, ki in % per (C s),
 * kd in % s per C. Firmware keeps them in percent and converts them to ms
 * at the period it is running, again whenever SET_PERIODS changes it, so a
 * gain means the same share of the period at any period. Whichever of
 * SET_PID and SET_PID_PCT came last sets a heater's gains. Firmware refuses
 * any other length with BREAD_REFUSE_MALFORMED; like SET_PID, it is not
 * refused during a hold. GET_STATE does not report gains.
 */
#define RLHT_SET_PID_PCT_FIELDS(X) \
    X(u16, kp1_x100)               \
    X(u16, ki1_x100)               \
    X(u16, kd1_x100)               \
    X(u16, kp2_x100)               \
    X(u16, ki2_x100)               \
    X(u16, kd2_x100)
CRUMBS_DEFINE_PAYLOAD(rlht_set_pid_pct, 12, RLHT_SET_PID_PCT_FIELDS)

#define RLHT_SET_PID_PCT_PAYLOAD_LEN 12
CRUMBS_STATIC_ASSERT(RLHT_SET_PID_PCT_PAYLOAD_LEN == rlht_set_pid_pct_wire_size,
                     "RLHT_SET_PID_PCT_PAYLOAD_LEN must equal the rlht_set_pid_pct field list");

/* SET_PERIODS: [p1_ms:u16][p2_ms:u16] */
#define RLHT_SET_PERIODS_FIELDS(X) X(u16, p1_ms) X(u16, p2_ms)
CRUMBS_DEFINE_PAYLOAD(rlht_set_periods, 4, RLHT_SET_PERIODS_FIELDS)
/* A relay period is RLHT_PERIOD_MIN_MS to RLHT_PERIOD_MAX_MS, inclusive.
   Firmware advertising RLHT_CAP_REFUSES leaves a period outside it unchanged
   and refuses with BREAD_REFUSE_UNDEFINED_VALUE; older firmware clamps it. */
#define RLHT_PERIOD_MIN_MS 100
#define RLHT_PERIOD_MAX_MS 10000

/* SET_TC_SELECT: [tc1:u8][tc2:u8] */
#define RLHT_SET_TC_SELECT_FIELDS(X) X(u8, tc1) X(u8, tc2)
CRUMBS_DEFINE_PAYLOAD(rlht_set_tc_select, 2, RLHT_SET_TC_SELECT_FIELDS)

/* SET_OPEN_DUTY: [duty1_pct:u8][duty2_pct:u8] */
#define RLHT_SET_OPEN_DUTY_FIELDS(X) X(u8, duty1_pct) X(u8, duty2_pct)
CRUMBS_DEFINE_PAYLOAD(rlht_set_open_duty, 2, RLHT_SET_OPEN_DUTY_FIELDS)
/* An open-loop duty is 0 to RLHT_OPEN_DUTY_MAX_PCT percent, inclusive.
   Firmware advertising RLHT_CAP_REFUSES leaves a duty above it unchanged and
   refuses with BREAD_REFUSE_UNDEFINED_VALUE; older firmware clamps it. */
#define RLHT_OPEN_DUTY_MAX_PCT 100

/*
 * GET_STATE reply (19 bytes):
 * [mode:u8][flags:u8][t1:i16][t2:i16][sp1:i16][sp2:i16]
 * [on1_ms:u16][on2_ms:u16][period1_ms:u16][period2_ms:u16][tc_select:u8]
 * tc_select packs tc1 in bits 0-1 and tc2 in bits 2-3.
 *
 * Sentinel-eligible (may be BREAD_INVALID_I16):
 *   t1/t2 -> BREAD_INVALID_I16 while that thermocouple reads open (NaN).
 * Use BREAD_IS_VALID_I16() before consuming t1 or t2: read as a
 * temperature, the sentinel is -3276.8 C.
 *
 * Firmware that advertises RLHT_CAP_ESTOP_COUNT appends
 * [estop_count:u8] at RLHT_STATE_OFF_ESTOP_COUNT (20 bytes): hardware
 * e-stop presses since boot, wrapping at 255, so a controller sees a press
 * it did not poll during. Build it with rlht_state_pack() followed by
 * crumbs_msg_add_u8(). Firmware without the flag sends the 19 bytes.
 */
#define RLHT_STATE_FIELDS(X) \
    X(u8, mode)              \
    X(u8, flags)             \
    X(i16, t1_deci_c)        \
    X(i16, t2_deci_c)        \
    X(i16, sp1_deci_c)       \
    X(i16, sp2_deci_c)       \
    X(u16, on1_ms)           \
    X(u16, on2_ms)           \
    X(u16, period1_ms)       \
    X(u16, period2_ms)       \
    X(u8, tc_select)
CRUMBS_DEFINE_PAYLOAD(rlht_state, 19, RLHT_STATE_FIELDS)

#define RLHT_STATE_OFF_ESTOP_COUNT 19

#define RLHT_FLAG_ESTOP 0x01
#define RLHT_FLAG_RELAY1_ON 0x02
#define RLHT_FLAG_RELAY2_ON 0x04
/* A fault is latched (RLHT_CAP_FAULTS); GET_FAULTS says which. */
#define RLHT_FLAG_FAULT 0x08

#define RLHT_CAP_LEVEL_1 0x01
#define RLHT_CAP_LEVEL_2 0x02
#define RLHT_CAP_LEVEL_3 0x03

#define RLHT_CAP_MODE_CONTROL ((uint32_t)1u << 0)
#define RLHT_CAP_SETPOINT_CONTROL ((uint32_t)1u << 1)
#define RLHT_CAP_PID_TUNING ((uint32_t)1u << 2)
#define RLHT_CAP_PERIOD_CONTROL ((uint32_t)1u << 3)
#define RLHT_CAP_TC_SELECT ((uint32_t)1u << 4)
#define RLHT_CAP_OPEN_DUTY_CONTROL ((uint32_t)1u << 5)
#define RLHT_CAP_CMD_WATCHDOG ((uint32_t)1u << 6)
/* The watchdog trip latches until BREAD_OP_CLEAR_WATCHDOG_TRIP, a deliberate
   local operator command on the slice (firmware-defined, not any serial
   input), or reboot: SET_WATCHDOG and ordinary frames no longer clear it,
   and CLEAR_WATCHDOG_TRIP is handled. Advertised only together with
   RLHT_CAP_CMD_WATCHDOG. Without it, SET_WATCHDOG clears the trip. */
#define RLHT_CAP_CLEAR_WATCHDOG_TRIP ((uint32_t)1u << 7)
/* The GET_STATE reply carries estop_count after the 19-byte layout. Without
   it the reply is 19 bytes and rlht_state_result_t.estop_count reads 0. */
#define RLHT_CAP_ESTOP_COUNT ((uint32_t)1u << 8)
/* A SET the firmware does not act on in full is refused with
   crumbs_refuse() and a BREAD_REFUSE_* reason (bread_refuse.h), so
   GET_ACK's applied means every part was acted on as sent; a frame acted on
   in part applies what it can and is refused (see bread_refuse.h). Without
   it every frame reports applied, including ones the firmware ignored. */
#define RLHT_CAP_REFUSES ((uint32_t)1u << 9)
/* A hardware e-stop holds like a latched watchdog trip: on a press the
   firmware sets both setpoints and both open-loop on-times to 0 and turns
   the relays off, and while e-stopped it refuses SET_MODE, SET_SETPOINTS and
   SET_OPEN_DUTY with BREAD_REFUSE_ESTOP. A release heats nothing; resume
   with setpoints or duties. Advertised only together with RLHT_CAP_REFUSES.
   Without it, commands sent during the hold are stored and heat at the
   release. */
#define RLHT_CAP_ESTOP_HOLD ((uint32_t)1u << 10)
/* SET_WATCHDOG takes the 3-byte lease form (bread_watchdog.h); with
   BREAD_WATCHDOG_FLAG_COMMANDS_ONLY, only SET_MODE, SET_SETPOINTS,
   SET_OPEN_DUTY and SET_WATCHDOG refresh it. Advertised only together with
   RLHT_CAP_CMD_WATCHDOG. */
#define RLHT_CAP_WATCHDOG_LEASE ((uint32_t)1u << 11)
/* SET_PID takes the 12-byte u16 x1000 form beside the 6-byte one. */
#define RLHT_CAP_PID_X1000 ((uint32_t)1u << 12)
/* Heater faults latch (bread_faults.h): over-temperature in either mode,
   no rise at near-full output in closed loop, and an open thermocouple.
   GET_FAULTS reports RLHT_FAULT_* bits, GET_STATE sets RLHT_FLAG_FAULT, and
   BREAD_OP_CLEAR_FAULTS clears them. While any fault is latched both
   heaters are off, and SET_MODE, SET_SETPOINTS and SET_OPEN_DUTY are refused
   with BREAD_REFUSE_FAULT. The thresholds are the firmware's build-time
   settings. Advertised only together with RLHT_CAP_REFUSES. */
#define RLHT_CAP_FAULTS ((uint32_t)1u << 13)
/* SET_SETPOINTS is refused in open loop and above the firmware's ceiling
   (see SET_SETPOINTS above). Advertised only together with
   RLHT_CAP_REFUSES. */
#define RLHT_CAP_SETPOINT_LIMITS ((uint32_t)1u << 14)
/* SET_PID_PCT takes gains in percent of the relay period (see above). */
#define RLHT_CAP_PID_PERCENT ((uint32_t)1u << 15)

/* GET_FAULTS bits, per heater: over-temperature, no rise at near-full
   output, and an open thermocouple. */
#define RLHT_FAULT_H1_OVERTEMP 0x01
#define RLHT_FAULT_H1_NO_RISE 0x02
#define RLHT_FAULT_H1_SENSOR 0x04
#define RLHT_FAULT_H2_OVERTEMP 0x08
#define RLHT_FAULT_H2_NO_RISE 0x10
#define RLHT_FAULT_H2_SENSOR 0x20

#define RLHT_CAP_BASELINE_FLAGS (RLHT_CAP_MODE_CONTROL | RLHT_CAP_SETPOINT_CONTROL | \
                                 RLHT_CAP_PID_TUNING | RLHT_CAP_PERIOD_CONTROL | \
                                 RLHT_CAP_TC_SELECT | RLHT_CAP_OPEN_DUTY_CONTROL)

typedef struct
{
    uint8_t mode;
    uint8_t flags;
    int16_t t1_deci_c;
    int16_t t2_deci_c;
    int16_t sp1_deci_c;
    int16_t sp2_deci_c;
    uint16_t on1_ms;
    uint16_t on2_ms;
    uint16_t period1_ms;
    uint16_t period2_ms;
    uint8_t tc_select;
    uint8_t tc1;
    uint8_t tc2;
    /* Byte RLHT_STATE_OFF_ESTOP_COUNT when the reply carries it, else 0;
       meaningful only when RLHT_CAP_ESTOP_COUNT is advertised. */
    uint8_t estop_count;
} rlht_state_result_t;

typedef struct
{
    uint16_t crumbs_version;
    uint8_t fw_major;
    uint8_t fw_minor;
    uint8_t fw_patch;
} rlht_version_result_t;

typedef struct
{
    uint8_t schema;
    uint8_t level;
    uint32_t flags;
} rlht_caps_result_t;

static inline int rlht_validate_write_device(const crumbs_device_t *dev)
{
    if (!dev || !dev->ctx || !dev->write_fn)
        return -1;
    return 0;
}

static inline int rlht_validate_query_device(const crumbs_device_t *dev)
{
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    if (!dev->read_fn || !dev->delay_fn)
        return -1;
    return 0;
}

/*
 * SET wrappers keep their scalar parameters and pack through the payload
 * struct, so the bytes come from the same field list the Slice unpacks.
 */
static inline int rlht_send_set_mode(const crumbs_device_t *dev, uint8_t mode)
{
    crumbs_message_t msg;
    rlht_set_mode_t v;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    v.mode = mode;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, RLHT_OP_SET_MODE);
    if (rlht_set_mode_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int rlht_send_set_setpoints(const crumbs_device_t *dev, int16_t sp1_deci_c, int16_t sp2_deci_c)
{
    crumbs_message_t msg;
    rlht_set_setpoints_t v;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    v.sp1_deci_c = sp1_deci_c;
    v.sp2_deci_c = sp2_deci_c;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, RLHT_OP_SET_SETPOINTS);
    if (rlht_set_setpoints_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int rlht_send_set_pid_x10(const crumbs_device_t *dev,
                                        uint8_t kp1_x10, uint8_t ki1_x10, uint8_t kd1_x10,
                                        uint8_t kp2_x10, uint8_t ki2_x10, uint8_t kd2_x10)
{
    crumbs_message_t msg;
    rlht_set_pid_t v;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    v.kp1_x10 = kp1_x10;
    v.ki1_x10 = ki1_x10;
    v.kd1_x10 = kd1_x10;
    v.kp2_x10 = kp2_x10;
    v.ki2_x10 = ki2_x10;
    v.kd2_x10 = kd2_x10;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, RLHT_OP_SET_PID);
    if (rlht_set_pid_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* The 12-byte SET_PID; each gain is the gain x1000. Send only when
   RLHT_CAP_PID_X1000 is advertised. */
static inline int rlht_send_set_pid_x1000(const crumbs_device_t *dev,
                                          uint16_t kp1_x1000, uint16_t ki1_x1000, uint16_t kd1_x1000,
                                          uint16_t kp2_x1000, uint16_t ki2_x1000, uint16_t kd2_x1000)
{
    crumbs_message_t msg;
    rlht_set_pid_x1000_t v;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    v.kp1_x1000 = kp1_x1000;
    v.ki1_x1000 = ki1_x1000;
    v.kd1_x1000 = kd1_x1000;
    v.kp2_x1000 = kp2_x1000;
    v.ki2_x1000 = ki2_x1000;
    v.kd2_x1000 = kd2_x1000;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, RLHT_OP_SET_PID);
    if (rlht_set_pid_x1000_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* SET_PID_PCT; each gain is the gain in percent of the period, x100. Send
   only when RLHT_CAP_PID_PERCENT is advertised. */
static inline int rlht_send_set_pid_pct(const crumbs_device_t *dev,
                                        uint16_t kp1_x100, uint16_t ki1_x100, uint16_t kd1_x100,
                                        uint16_t kp2_x100, uint16_t ki2_x100, uint16_t kd2_x100)
{
    crumbs_message_t msg;
    rlht_set_pid_pct_t v;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    v.kp1_x100 = kp1_x100;
    v.ki1_x100 = ki1_x100;
    v.kd1_x100 = kd1_x100;
    v.kp2_x100 = kp2_x100;
    v.ki2_x100 = ki2_x100;
    v.kd2_x100 = kd2_x100;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, RLHT_OP_SET_PID_PCT);
    if (rlht_set_pid_pct_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/*
 * Parse a SET_PID_PCT payload, for the Slice. The payload must be exactly
 * RLHT_SET_PID_PCT_PAYLOAD_LEN bytes; anything else returns -1 and leaves
 * out untouched, and firmware refuses it with BREAD_REFUSE_MALFORMED.
 */
static inline int rlht_parse_set_pid_pct_payload(const uint8_t *data, uint8_t data_len, rlht_set_pid_pct_t *out)
{
    if (!data || !out)
        return -1;
    if (data_len != RLHT_SET_PID_PCT_PAYLOAD_LEN)
        return -1;
    return rlht_set_pid_pct_unpack(data, data_len, out);
}

static inline int rlht_send_set_periods(const crumbs_device_t *dev, uint16_t p1_ms, uint16_t p2_ms)
{
    crumbs_message_t msg;
    rlht_set_periods_t v;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    v.p1_ms = p1_ms;
    v.p2_ms = p2_ms;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, RLHT_OP_SET_PERIODS);
    if (rlht_set_periods_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int rlht_send_set_tc_select(const crumbs_device_t *dev, uint8_t tc1, uint8_t tc2)
{
    crumbs_message_t msg;
    rlht_set_tc_select_t v;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    v.tc1 = tc1;
    v.tc2 = tc2;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, RLHT_OP_SET_TC_SELECT);
    if (rlht_set_tc_select_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int rlht_send_set_open_duty(const crumbs_device_t *dev, uint8_t duty1_pct, uint8_t duty2_pct)
{
    crumbs_message_t msg;
    rlht_set_open_duty_t v;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    v.duty1_pct = duty1_pct;
    v.duty2_pct = duty2_pct;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, RLHT_OP_SET_OPEN_DUTY);
    if (rlht_set_open_duty_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int rlht_send_set_watchdog(const crumbs_device_t *dev, uint16_t timeout_ms)
{
    crumbs_message_t msg;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, BREAD_OP_SET_WATCHDOG);
    crumbs_msg_add_u16(&msg, timeout_ms);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* The 3-byte SET_WATCHDOG (BREAD_WATCHDOG_FLAG_*). Send only when
   RLHT_CAP_WATCHDOG_LEASE is advertised. */
static inline int rlht_send_set_watchdog_lease(const crumbs_device_t *dev, uint16_t timeout_ms, uint8_t flags)
{
    crumbs_message_t msg;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, BREAD_OP_SET_WATCHDOG);
    crumbs_msg_add_u16(&msg, timeout_ms);
    crumbs_msg_add_u8(&msg, flags);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* Send only when RLHT_CAP_FAULTS is advertised, and only on an operator's
   request. Empty payload; clears every latched fault and nothing else. */
static inline int rlht_send_clear_faults(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, BREAD_OP_CLEAR_FAULTS);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* Send only when RLHT_CAP_CLEAR_WATCHDOG_TRIP is advertised, and only on an
   operator's request. Empty payload; clears the trip and nothing else. */
static inline int rlht_send_clear_watchdog_trip(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, RLHT_TYPE_ID, BREAD_OP_CLEAR_WATCHDOG_TRIP);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int rlht_query_state(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, RLHT_OP_GET_STATE);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int rlht_query_version(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, 0x00);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int rlht_query_caps(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, BREAD_OP_GET_CAPS);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int rlht_query_faults(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, BREAD_OP_GET_FAULTS);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int rlht_query_watchdog(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (rlht_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, BREAD_OP_GET_WATCHDOG);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/*
 * Parse an RLHT GET_STATE payload into a state result. Shared by
 * rlht_get_state() and by controllers that run the query round-trip through
 * their own transport (retry/locking/timing) and only need the wire layout.
 * Reads the rlht_state layout from the front of the payload, then
 * estop_count from byte RLHT_STATE_OFF_ESTOP_COUNT if the payload has it
 * (0 if not), and ignores any further bytes; a payload shorter than 19
 * bytes returns -1 and leaves out untouched.
 */
static inline int rlht_parse_state_payload(const uint8_t *data, uint8_t data_len, rlht_state_result_t *out)
{
    rlht_state_t s;

    if (!data || !out)
        return -1;
    if (rlht_state_unpack(data, data_len, &s) != 0)
        return -1;

    out->mode = s.mode;
    out->flags = s.flags;
    out->t1_deci_c = s.t1_deci_c;
    out->t2_deci_c = s.t2_deci_c;
    out->sp1_deci_c = s.sp1_deci_c;
    out->sp2_deci_c = s.sp2_deci_c;
    out->on1_ms = s.on1_ms;
    out->on2_ms = s.on2_ms;
    out->period1_ms = s.period1_ms;
    out->period2_ms = s.period2_ms;
    out->tc_select = s.tc_select;
    out->tc1 = (uint8_t)(s.tc_select & 0x03);
    out->tc2 = (uint8_t)((s.tc_select >> 2) & 0x03);
    out->estop_count = (data_len > RLHT_STATE_OFF_ESTOP_COUNT) ? data[RLHT_STATE_OFF_ESTOP_COUNT] : 0;
    return 0;
}

/*
 * The getters (rlht_get_*) stage their query with SET_REPLY, wait
 * CRUMBS_DEFAULT_QUERY_DELAY_US, read the reply through
 * crumbs_controller_read_expect() and parse it into *out. Each returns 0 on
 * success. Otherwise:
 *   - if the query's write fails, whatever crumbs_controller_send() returned,
 *     as is: -1, -2 (ctx not a controller) or -3 from CRUMBS, or the HAL's own
 *     code, which can be positive (an Arduino address NACK is 2);
 *   - CRUMBS_RX_REPLY_MISMATCH (-7) for a reply of another type or opcode;
 *   - -2 for a reply that fails the CRC;
 *   - -1 for NULL out or dev, a device without ctx, write_fn, read_fn or
 *     delay_fn, a failed or short read, a bad header, or a payload of a length
 *     the parser refuses (some parsers take only their exact length).
 * So -1 and -2 do not say on their own which step failed. After a non-zero
 * return, use nothing in *out; the version getters leave it untouched.
 */
static inline int rlht_get_state(const crumbs_device_t *dev, rlht_state_result_t *out)
{
    crumbs_message_t reply;
    int rc;

    if (!out || rlht_validate_query_device(dev) != 0)
        return -1;

    rc = rlht_query_state(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, RLHT_TYPE_ID, RLHT_OP_GET_STATE, &reply,
                                       dev->read_fn, dev->io);
    if (rc != 0)
        return rc;

    return rlht_parse_state_payload(reply.data, reply.data_len, out);
}

static inline int rlht_get_version(const crumbs_device_t *dev, rlht_version_result_t *out)
{
    crumbs_message_t reply;
    rlht_version_result_t v;
    int rc;

    if (!out || rlht_validate_query_device(dev) != 0)
        return -1;
    memset(&v, 0, sizeof v);

    rc = rlht_query_version(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, RLHT_TYPE_ID, 0x00, &reply,
                                       dev->read_fn, dev->io);
    if (rc != 0)
        return rc;

    /* Parse into the copy, so a short reply leaves *out as it was. */
    rc = crumbs_msg_read_u16(reply.data, reply.data_len, 0, &v.crumbs_version);
    if (rc != 0)
        return rc;
    rc = crumbs_msg_read_u8(reply.data, reply.data_len, 2, &v.fw_major);
    if (rc != 0)
        return rc;
    rc = crumbs_msg_read_u8(reply.data, reply.data_len, 3, &v.fw_minor);
    if (rc != 0)
        return rc;
    rc = crumbs_msg_read_u8(reply.data, reply.data_len, 4, &v.fw_patch);
    if (rc != 0)
        return rc;
    *out = v;
    return 0;
}

static inline int rlht_get_caps(const crumbs_device_t *dev, rlht_caps_result_t *out)
{
    crumbs_message_t reply;
    bread_caps_result_t parsed;
    int rc;

    if (!out || rlht_validate_query_device(dev) != 0)
        return -1;

    rc = rlht_query_caps(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, RLHT_TYPE_ID, BREAD_OP_GET_CAPS, &reply,
                                       dev->read_fn, dev->io);
    if (rc != 0)
        return rc;

    rc = bread_caps_parse_payload(reply.data, reply.data_len, &parsed);
    if (rc != 0)
        return rc;

    out->schema = parsed.schema;
    out->level = parsed.level;
    out->flags = parsed.flags;
    return 0;
}

static inline int rlht_get_watchdog(const crumbs_device_t *dev, bread_watchdog_result_t *out)
{
    crumbs_message_t reply;
    int rc;

    if (!out || rlht_validate_query_device(dev) != 0)
        return -1;

    rc = rlht_query_watchdog(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, RLHT_TYPE_ID, BREAD_OP_GET_WATCHDOG, &reply,
                                       dev->read_fn, dev->io);
    if (rc != 0)
        return rc;

    return bread_watchdog_parse_payload(reply.data, reply.data_len, out);
}

static inline int rlht_get_faults(const crumbs_device_t *dev, bread_faults_result_t *out)
{
    crumbs_message_t reply;
    int rc;

    if (!out || rlht_validate_query_device(dev) != 0)
        return -1;

    rc = rlht_query_faults(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, RLHT_TYPE_ID, BREAD_OP_GET_FAULTS, &reply,
                                       dev->read_fn, dev->io);
    if (rc != 0)
        return rc;

    return bread_faults_parse_payload(reply.data, reply.data_len, out);
}

#ifdef __cplusplus
}
#endif

#endif // RLHT_OPS_H
