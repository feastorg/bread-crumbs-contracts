#ifndef DCMT_OPS_H
#define DCMT_OPS_H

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
#define DCMT_OPS(X)                                                      \
    X(DCMT_OP_SET_OPEN_LOOP, 0x01) /* dcmt_set_open_loop, 4 bytes */     \
    X(DCMT_OP_SET_BRAKE, 0x02)     /* dcmt_set_brake, 2 bytes */         \
    X(DCMT_OP_SET_MODE, 0x03)      /* dcmt_set_mode, 2 bytes */          \
    X(DCMT_OP_SET_SETPOINT, 0x04)  /* dcmt_set_setpoint, 9 bytes */      \
    X(DCMT_OP_SET_PID, 0x05)       /* dcmt_set_pid, 13 bytes */          \
    X(DCMT_OP_SET_SPEED_FF, 0x06)  /* dcmt_set_speed_ff, 8 bytes */      \
    X(DCMT_OP_GET_STATE, 0x80)     /* reply dcmt_state, 20 bytes */      \
    X(DCMT_OP_GET_INPUTS, 0x81)    /* reply dcmt_inputs, 10 bytes */     \
    X(DCMT_OP_GET_SETPOINTS, 0x83) /* reply dcmt_setpoints, 12 bytes */
CRUMBS_DEFINE_FAMILY(DCMT, 0x02, DCMT_OPS)
BREAD_CHECK_FAMILY_OPS(DCMT, DCMT_OPS)

/* Major 5 since contracts 0.15.0 (#88): control modes are per motor.
   SET_MODE is 2 bytes, [mode1][mode2], and GET_STATE is 20 bytes, with a
   mode byte per motor in place of the one board-wide mode.
   Major 4 since contracts 0.14.0 (#73): encoder positions and position
   targets are 32-bit. GET_STATE is 19 bytes, with i32 positions and a flags
   byte in place of brakes and estop, and no setpoints; GET_SETPOINTS reports
   both loops' setpoints; SET_SETPOINT has one 9-byte form with i32 targets,
   and DCMT_CAP_SETPOINT_LOOP is retired. A major-1 GET_STATE was also 19
   bytes, so a controller tells the two apart by the module major
   (bread_check_module_compat()), not by the length.
   Major 3 since contracts 0.13.0: SET_PID's DCMT_PID_LOOP_SPEED gains keep
   their layout but are read in new units (kp PWM per RPM of speed error, ki
   PWM per RPM-second, kd ignored), as the speed loop now drives PWM
   directly. Reinterpreting a payload is a breaking change
   (docs/protocol-versioning.md), so a controller holding speed gains tuned
   for the old loop refuses this firmware instead of sending them.
   Major 2 since contracts 0.7.0: SET_PID changed layout (u16 gains x1000
   and a loop selector) and GET_STATE gained estop_count. A controller
   built for one major refuses firmware reporting another. */
#define DCMT_MODULE_VER_MAJOR 5
#define DCMT_MODULE_VER_MINOR 0
#define DCMT_MODULE_VER_PATCH 0

/* SET_OPEN_LOOP: [m1_pwm:i16][m2_pwm:i16] */
#define DCMT_SET_OPEN_LOOP_FIELDS(X) X(i16, m1_pwm) X(i16, m2_pwm)
CRUMBS_DEFINE_PAYLOAD(dcmt_set_open_loop, 4, DCMT_SET_OPEN_LOOP_FIELDS)
/* An open-loop PWM is -DCMT_PWM_MAX to DCMT_PWM_MAX, inclusive. Firmware
   advertising DCMT_CAP_REFUSES leaves a PWM outside it unchanged and refuses
   with BREAD_REFUSE_UNDEFINED_VALUE; older firmware clamps it.
   Each motor takes its PWM only in DCMT_MODE_OPEN_LOOP. A motor in a closed
   mode must be sent 0: a nonzero PWM for it refuses the frame with
   BREAD_REFUSE_WRONG_MODE, and neither motor's PWM is applied. Until module
   major 4, any SET_OPEN_LOOP outside open loop was refused. */
#define DCMT_PWM_MAX 255

/* SET_BRAKE: [m1_brake:u8][m2_brake:u8] */
#define DCMT_SET_BRAKE_FIELDS(X) X(u8, m1_brake) X(u8, m2_brake)
CRUMBS_DEFINE_PAYLOAD(dcmt_set_brake, 2, DCMT_SET_BRAKE_FIELDS)

/*
 * SET_MODE (2 bytes): [mode1:u8][mode2:u8], each DCMT_MODE_*, for motor 1
 * and motor 2.
 *
 * Both motors in one frame, so a controller puts the board in open loop with
 * one transaction, [DCMT_MODE_OPEN_LOOP][DCMT_MODE_OPEN_LOOP]. A motor may run
 * a closed mode only when the firmware has that loop
 * (DCMT_CAP_CLOSED_LOOP_POSITION, DCMT_CAP_CLOSED_LOOP_SPEED) and the motor
 * has an encoder (DCMT_CAP_ENCODER_M1, DCMT_CAP_ENCODER_M2).
 *
 * If either motor can't run its mode, firmware refuses the frame and changes
 * neither motor: BREAD_REFUSE_NOT_BUILT for a closed mode the motor can't
 * run, BREAD_REFUSE_UNDEFINED_VALUE for a value that is no DCMT_MODE_*. It
 * refuses a payload of any other length with BREAD_REFUSE_MALFORMED.
 *
 * Until module major 4 the payload was [mode:u8], one mode for both motors.
 */
#define DCMT_SET_MODE_FIELDS(X) X(u8, mode1) X(u8, mode2)
CRUMBS_DEFINE_PAYLOAD(dcmt_set_mode, 2, DCMT_SET_MODE_FIELDS)

#define DCMT_SET_MODE_PAYLOAD_LEN 2
CRUMBS_STATIC_ASSERT(DCMT_SET_MODE_PAYLOAD_LEN == dcmt_set_mode_wire_size,
                     "DCMT_SET_MODE_PAYLOAD_LEN must equal the dcmt_set_mode field list");

/*
 * SET_SETPOINT (9 bytes): [loop:u8][target1:i32][target2:i32]
 *
 * Writes the named loop's setpoints only, loop being DCMT_PID_LOOP_POSITION
 * (encoder counts) or DCMT_PID_LOOP_SPEED (RPM, only when
 * DCMT_CAP_CLOSED_LOOP_SPEED is advertised); the other loop keeps its
 * setpoints. A switch into closed-loop speed starts from the speed
 * setpoint, never from a position target.
 *
 * Position targets are -DCMT_POSITION_TARGET_MAX to DCMT_POSITION_TARGET_MAX
 * and speed targets -DCMT_SPEED_TARGET_MAX to DCMT_SPEED_TARGET_MAX,
 * inclusive. The position range is where the firmware's position loop is
 * exact: DCMotorServo computes its error in double, a 32-bit float on AVR,
 * which holds every integer up to 2^24 and no further.
 *
 * Firmware refuses a payload of any other length with
 * BREAD_REFUSE_MALFORMED, and an undefined loop or either target out of
 * range with BREAD_REFUSE_UNDEFINED_VALUE; a refused frame stores nothing,
 * for either motor.
 *
 * Until module major 3 the payload was [target1:i16][target2:i16], or
 * [loop:u8][target1:i16][target2:i16] behind DCMT_CAP_SETPOINT_LOOP.
 */
#define DCMT_SET_SETPOINT_FIELDS(X) X(u8, loop) X(i32, target1) X(i32, target2)
CRUMBS_DEFINE_PAYLOAD(dcmt_set_setpoint, 9, DCMT_SET_SETPOINT_FIELDS)

#define DCMT_SET_SETPOINT_PAYLOAD_LEN 9
CRUMBS_STATIC_ASSERT(DCMT_SET_SETPOINT_PAYLOAD_LEN == dcmt_set_setpoint_wire_size,
                     "DCMT_SET_SETPOINT_PAYLOAD_LEN must equal the dcmt_set_setpoint field list");

#define DCMT_POSITION_TARGET_MAX ((int32_t)16777215) /* 2^24 - 1 counts */
#define DCMT_SPEED_TARGET_MAX ((int32_t)32767)       /* RPM */

/*
 * SET_PID (13 bytes):
 *   [loop:u8][kp1:u16][ki1:u16][kd1:u16][kp2:u16][ki2:u16][kd2:u16]
 * Each gain is u16 x1000 (0 to 65.535); 1 is motor 1, 2 is motor 2. loop
 * (DCMT_PID_LOOP_*) names the control loop of both motors the gains are
 * for; the other loop keeps its gains. Firmware rejects a payload whose
 * length is not DCMT_SET_PID_PAYLOAD_LEN (dcmt_parse_set_pid_payload())
 * and a loop value it does not define, and applies nothing. Send
 * DCMT_PID_LOOP_SPEED only when DCMT_CAP_CLOSED_LOOP_SPEED is advertised.
 *
 * DCMT_PID_LOOP_SPEED gains, since module major 3: the speed loop sets PWM
 * directly, as feedforward (SET_SPEED_FF) plus a PI trim. kp is PWM per RPM
 * of speed error and ki PWM per RPM-second; kd is accepted and ignored.
 * Under major 2 the speed gains were read in the old loop's units, which
 * added a PID output in encoder counts to the position target.
 *
 * Until contracts 0.7.0 (module major 1) the payload was six u8 gains x10.
 */
#define DCMT_SET_PID_FIELDS(X) \
    X(u8, loop)                \
    X(u16, kp1_x1000)          \
    X(u16, ki1_x1000)          \
    X(u16, kd1_x1000)          \
    X(u16, kp2_x1000)          \
    X(u16, ki2_x1000)          \
    X(u16, kd2_x1000)
CRUMBS_DEFINE_PAYLOAD(dcmt_set_pid, 13, DCMT_SET_PID_FIELDS)

#define DCMT_SET_PID_PAYLOAD_LEN 13
CRUMBS_STATIC_ASSERT(DCMT_SET_PID_PAYLOAD_LEN == dcmt_set_pid_wire_size,
                     "DCMT_SET_PID_PAYLOAD_LEN must equal the dcmt_set_pid field list");

#define DCMT_PID_LOOP_POSITION 0x01
#define DCMT_PID_LOOP_SPEED 0x02

/*
 * SET_SPEED_FF (8 bytes), behind DCMT_CAP_SPEED_FEEDFORWARD:
 *   [static1:u8][rpm_per_pwm1:u16][trim1:u8][static2:u8][rpm_per_pwm2:u16][trim2:u8]
 * The speed loop's per-motor feedforward; 1 is motor 1, 2 is motor 2:
 *
 *   pwm         = feedforward + pi
 *   feedforward = sign(target) * static + target / rpm_per_pwm
 *   pi          = kp * error + integral, bounded to +-trim
 *
 * kp and ki are SET_PID's DCMT_PID_LOOP_SPEED gains.
 *
 * - static is PWM, 0 to DCMT_PWM_MAX. The field is a u8 and DCMT_PWM_MAX is
 *   255, so every value it can hold is in range: no static is refused for
 *   its value while DCMT_PWM_MAX stays 255.
 * - rpm_per_pwm is output RPM per PWM step above static, x1000 (0 to
 *   65.535). 0 means no speed term.
 * - trim is the bound on the PI trim, PWM, 0 to 255;
 *   DCMT_SPEED_FF_TRIM_UNBOUNDED (255) means no bound.
 *
 * RPM, because a controller calibrates from GET_STATE's speed, which is in
 * RPM; counts/s would need the CPR, which only the firmware knows. The
 * values come from an open-loop PWM sweep of the motor and its load, so
 * firmware has no useful defaults: until a controller sends SET_SPEED_FF
 * the loop is a plain PI on PWM (the kp/ki of SET_PID's speed loop).
 *
 * Firmware stores the parameters per motor and applies them to the next
 * speed computation. Firmware advertising DCMT_CAP_REFUSES refuses, storing
 * nothing, a payload whose length is not DCMT_SET_SPEED_FF_PAYLOAD_LEN
 * (dcmt_parse_set_speed_ff_payload()) with BREAD_REFUSE_MALFORMED, and, on a
 * build without the speed loop, any SET_SPEED_FF with BREAD_REFUSE_NOT_BUILT.
 * Send only when DCMT_CAP_SPEED_FEEDFORWARD is advertised. There is no
 * readback, as there is none for SET_PID.
 */
#define DCMT_SET_SPEED_FF_FIELDS(X) \
    X(u8, static1)                  \
    X(u16, rpm_per_pwm1_x1000)      \
    X(u8, trim1)                    \
    X(u8, static2)                  \
    X(u16, rpm_per_pwm2_x1000)      \
    X(u8, trim2)
CRUMBS_DEFINE_PAYLOAD(dcmt_set_speed_ff, 8, DCMT_SET_SPEED_FF_FIELDS)

/* Byte offsets of the SET_SPEED_FF fields, for firmware that reads the
   payload directly; tests/payload_roundtrip checks each against
   dcmt_set_speed_ff_pack(). */
#define DCMT_SET_SPEED_FF_OFF_STATIC1 0
#define DCMT_SET_SPEED_FF_OFF_RPM_PER_PWM1 1
#define DCMT_SET_SPEED_FF_OFF_TRIM1 3
#define DCMT_SET_SPEED_FF_OFF_STATIC2 4
#define DCMT_SET_SPEED_FF_OFF_RPM_PER_PWM2 5
#define DCMT_SET_SPEED_FF_OFF_TRIM2 7
#define DCMT_SET_SPEED_FF_PAYLOAD_LEN 8
CRUMBS_STATIC_ASSERT(DCMT_SET_SPEED_FF_PAYLOAD_LEN == dcmt_set_speed_ff_wire_size,
                     "DCMT_SET_SPEED_FF_PAYLOAD_LEN must equal the dcmt_set_speed_ff field list");

/* SET_SPEED_FF trim: no bound on the PI trim. */
#define DCMT_SPEED_FF_TRIM_UNBOUNDED 255

// Fixed GET_STATE payload layout (20 bytes):
// [mode1:u8][mode2:u8][flags:u8][m1_pwm:i16][m2_pwm:i16][pos1:i32][pos2:i32]
// [spd1:i16][spd2:i16][estop_count:u8]
//
// mode1/mode2 are each motor's DCMT_MODE_*, as SET_MODE set them. A hold
// (e-stop, watchdog trip, latched fault) brakes both motors and leaves the
// modes as they were.
//
// flags is DCMT_FLAG_*: the e-stop input, each motor's brake, and whether a
// fault is latched; the other bits are reserved and read 0.
//
// pos1/pos2 are each motor's encoder count, on firmware that advertises
// DCMT_CAP_ENCODER_M1/DCMT_CAP_ENCODER_M2; a motor without its bit reads 0
// and the field means nothing. The counts wrap modulo 2^32, so a
// controller tracking travel over a long run takes the difference between
// polls as int32_t. Position targets are bounded far inside that
// (DCMT_POSITION_TARGET_MAX, SET_SETPOINT above): once a count is past it, no
// position target can be near the shaft until the board resets.
//
// estop_count counts hardware e-stop presses since boot and wraps at 255
// (like the watchdog's trip_count), so a controller sees a press it did not
// poll during.
//
// The setpoints are in GET_SETPOINTS. Until module major 4 GET_STATE was 19
// bytes, with one board-wide [mode] in place of [mode1][mode2]. Until
// module major 3 it was 20
// bytes: [mode][m1_pwm][m2_pwm][sp1][sp2][pos1][pos2][spd1][spd2][brakes]
// [estop][estop_count], with i16 setpoints and positions, and major 1 sent
// the first 19 of those.
//
// Field validity:
//   Always valid (never sentinel): mode1, mode2, flags, m1_pwm, m2_pwm, pos1,
//   pos2, estop_count
//   Sentinel-eligible (may be BREAD_INVALID_I16):
//     spdN -> BREAD_INVALID_I16 unless modeN == DCMT_MODE_CLOSED_SPEED
// Use BREAD_IS_VALID_I16() before consuming sentinel-eligible fields.
#define DCMT_STATE_FIELDS(X)                                                     \
    X(u8, mode1)   /* motor 1's DCMT_MODE_* */                                   \
    X(u8, mode2)   /* motor 2's DCMT_MODE_* */                                   \
    X(u8, flags)   /* DCMT_FLAG_* */                                             \
    X(i16, m1_pwm) /* current PWM output, always valid */                        \
    X(i16, m2_pwm)                                                               \
    X(i32, pos1)   /* encoder count, wraps modulo 2^32; always populated */      \
    X(i32, pos2)                                                                 \
    X(i16, spd1)   /* speed; BREAD_INVALID_I16 unless that motor is CLOSED_SPEED */ \
    X(i16, spd2)                                                                 \
    X(u8, estop_count) /* e-stop presses since boot, wraps at 255 */
CRUMBS_DEFINE_PAYLOAD(dcmt_state, 20, DCMT_STATE_FIELDS)

/* The parser's result is the payload struct itself. */
typedef dcmt_state_t dcmt_state_result_t;

/* Byte offsets of the GET_STATE fields, for code that reads the payload
   directly; tests/payload_roundtrip checks each against dcmt_state_pack(). */
#define DCMT_STATE_OFF_MODE1 0
#define DCMT_STATE_OFF_MODE2 1
#define DCMT_STATE_OFF_FLAGS 2
#define DCMT_STATE_OFF_M1_PWM 3
#define DCMT_STATE_OFF_M2_PWM 5
#define DCMT_STATE_OFF_POS1 7
#define DCMT_STATE_OFF_POS2 11
#define DCMT_STATE_OFF_SPD1 15
#define DCMT_STATE_OFF_SPD2 17
#define DCMT_STATE_OFF_ESTOP_COUNT 19
#define DCMT_STATE_FIXED_LEN 20
CRUMBS_STATIC_ASSERT(DCMT_STATE_FIXED_LEN == dcmt_state_wire_size,
                     "DCMT_STATE_FIXED_LEN must equal the dcmt_state field list");

/* GET_STATE flags. The bit positions of ESTOP and FAULT match RLHT_FLAG_*. */
#define DCMT_FLAG_ESTOP 0x01  /* the hardware e-stop input is asserted */
#define DCMT_FLAG_BRAKE1 0x02 /* motor 1's brake is engaged */
#define DCMT_FLAG_BRAKE2 0x04 /* motor 2's brake is engaged */
#define DCMT_FLAG_FAULT 0x08  /* a fault is latched (GET_FAULTS, DCMT_CAP_FAULTS) */

/*
 * Fixed GET_SETPOINTS payload layout (12 bytes):
 * [pos_sp1:i32][pos_sp2:i32][spd_sp1:i16][spd_sp2:i16]
 *
 * Both loops' stored setpoints, whatever the mode: the position targets in
 * encoder counts and the speed targets in RPM. They are what SET_SETPOINT
 * stored, or what the firmware moved them to since: an e-stop, watchdog
 * trip or fault moves the position setpoints to the encoders and zeroes the
 * speed setpoints, and keeps each position setpoint on its encoder while
 * that motor's hold brake stays on and no new setpoint for it arrives, so
 * two reads during a hold can differ (DCMT_CAP_ESTOP_HOLD,
 * DCMT_CAP_FAULTS). Always valid, never
 * a sentinel. A position setpoint the firmware moved to the encoder can be
 * outside DCMT_POSITION_TARGET_MAX.
 *
 * GET_STATE and GET_SETPOINTS are separate transactions, so a pair of them
 * is not one snapshot. Query GET_SETPOINTS after a command or a change in
 * GET_STATE's mode or flags, not at the GET_STATE rate.
 */
#define DCMT_SETPOINTS_FIELDS(X) \
    X(i32, pos_sp1)              \
    X(i32, pos_sp2)              \
    X(i16, spd_sp1)              \
    X(i16, spd_sp2)
CRUMBS_DEFINE_PAYLOAD(dcmt_setpoints, 12, DCMT_SETPOINTS_FIELDS)

/* The parser's result is the payload struct itself. */
typedef dcmt_setpoints_t dcmt_setpoints_result_t;

/* Byte offsets of the GET_SETPOINTS fields; tests/payload_roundtrip checks
   each against dcmt_setpoints_pack(). */
#define DCMT_SETPOINTS_OFF_POS_SP1 0
#define DCMT_SETPOINTS_OFF_POS_SP2 4
#define DCMT_SETPOINTS_OFF_SPD_SP1 8
#define DCMT_SETPOINTS_OFF_SPD_SP2 10
#define DCMT_SETPOINTS_FIXED_LEN 12
CRUMBS_STATIC_ASSERT(DCMT_SETPOINTS_FIXED_LEN == dcmt_setpoints_wire_size,
                     "DCMT_SETPOINTS_FIXED_LEN must equal the dcmt_setpoints field list");

/*
 * Fixed GET_INPUTS payload layout (10 bytes), behind DCMT_CAP_INPUTS:
 * [valid:u8][bits:u8][p1a:u16][p1b:u16][p2a:u16][p2b:u16]
 *
 * Raw averaged ADC counts of the two signal pins ("a" and "b") of each
 * encoder header: port 1 is motor 1's header (MCU A2/A3), port 2 motor 2's
 * (A0/A1). Which header terminal reaches which pin on each board generation
 * is in the Slice_DCMT repository's docs/hardware-revisions.md.
 *
 * valid has one bit per pin (DCMT_INPUT_VALID_*), set when the pin is built
 * as an analog input and a first averaged value exists. A pin whose bit is
 * clear reads 0. bits is the ADC resolution (10 on current boards): counts
 * convert as V = counts * Vref / 2^bits, Vref being the board's 5 V supply.
 * Query GET_INPUTS only when DCMT_CAP_INPUTS is advertised.
 */
#define DCMT_INPUTS_FIELDS(X)                        \
    X(u8, valid) /* DCMT_INPUT_VALID_* bits */       \
    X(u8, bits)  /* ADC resolution in bits */        \
    X(u16, p1a)  /* port 1 pin a, averaged counts */ \
    X(u16, p1b)                                      \
    X(u16, p2a)                                      \
    X(u16, p2b)
CRUMBS_DEFINE_PAYLOAD(dcmt_inputs, 10, DCMT_INPUTS_FIELDS)

/* The parser's result is the payload struct itself. */
typedef dcmt_inputs_t dcmt_inputs_result_t;

/* Byte offsets of the GET_INPUTS fields; tests/payload_roundtrip checks each
   against dcmt_inputs_pack(). */
#define DCMT_INPUTS_OFF_VALID 0
#define DCMT_INPUTS_OFF_BITS 1
#define DCMT_INPUTS_OFF_P1A 2
#define DCMT_INPUTS_OFF_P1B 4
#define DCMT_INPUTS_OFF_P2A 6
#define DCMT_INPUTS_OFF_P2B 8
#define DCMT_INPUTS_FIXED_LEN 10
CRUMBS_STATIC_ASSERT(DCMT_INPUTS_FIXED_LEN == dcmt_inputs_wire_size,
                     "DCMT_INPUTS_FIXED_LEN must equal the dcmt_inputs field list");

/* GET_INPUTS valid bits: the pin is built as analog and has a first average. */
#define DCMT_INPUT_VALID_P1A 0x01
#define DCMT_INPUT_VALID_P1B 0x02
#define DCMT_INPUT_VALID_P2A 0x04
#define DCMT_INPUT_VALID_P2B 0x08

#define DCMT_MODE_OPEN_LOOP 0x00
#define DCMT_MODE_CLOSED_POSITION 0x01
#define DCMT_MODE_CLOSED_SPEED 0x02

#define DCMT_CAP_LEVEL_1 0x01
#define DCMT_CAP_LEVEL_2 0x02
#define DCMT_CAP_LEVEL_3 0x03

#define DCMT_CAP_OPEN_LOOP_CONTROL ((uint32_t)1u << 0)
#define DCMT_CAP_BRAKE_CONTROL ((uint32_t)1u << 1)
/* The firmware has the position or speed loop. Since module major 5 a motor
   may run it only when its DCMT_CAP_ENCODER_Mn is also set. */
#define DCMT_CAP_CLOSED_LOOP_POSITION ((uint32_t)1u << 2)
#define DCMT_CAP_CLOSED_LOOP_SPEED ((uint32_t)1u << 3)
#define DCMT_CAP_PID_TUNING ((uint32_t)1u << 4)
#define DCMT_CAP_CMD_WATCHDOG ((uint32_t)1u << 5)
/* The watchdog trip latches until BREAD_OP_CLEAR_WATCHDOG_TRIP, a deliberate
   local operator command on the slice (firmware-defined, not any serial
   input), or reboot: SET_WATCHDOG and ordinary frames no longer clear it,
   and CLEAR_WATCHDOG_TRIP is handled. Advertised only together with
   DCMT_CAP_CMD_WATCHDOG. Without it, SET_WATCHDOG clears the trip. */
#define DCMT_CAP_CLEAR_WATCHDOG_TRIP ((uint32_t)1u << 6)
/* A hardware e-stop holds like a latched watchdog trip: on a press the
   firmware sets both brake flags and moves the position setpoints to the
   encoders, and while e-stopped it refuses SET_OPEN_LOOP, SET_SETPOINT,
   SET_MODE and any brake release with BREAD_REFUSE_ESTOP. Each motor's
   position setpoint keeps following its encoder until that motor's brake is
   released or a new setpoint for it arrives, through the release and after
   a watchdog trip is cleared, so the brake release holds where the shaft
   is; a setpoint the controller sends stands as sent. A release moves
   nothing; resume with SET_BRAKE(0,0), then setpoints, then the mode.
   Advertised only together with DCMT_CAP_REFUSES. Without it, a release
   resumes the stored mode and setpoints. */
#define DCMT_CAP_ESTOP_HOLD ((uint32_t)1u << 7)
/* A SET the firmware does not act on in full is refused with
   crumbs_refuse() and a BREAD_REFUSE_* reason (bread_refuse.h), so
   GET_ACK's applied means every part was acted on as sent; a frame acted on
   in part applies what it can and is refused (see bread_refuse.h). Without
   it every frame reports applied, including ones the firmware ignored. */
#define DCMT_CAP_REFUSES ((uint32_t)1u << 8)
/* Bit 9 is reserved. It was DCMT_CAP_SETPOINT_LOOP until module major 3 (the
   5-byte SET_SETPOINT); major 4 has one SET_SETPOINT form, and the bit is not
   to be reused. */
/* SET_WATCHDOG takes the 3-byte lease form (bread_watchdog.h); with
   BREAD_WATCHDOG_FLAG_COMMANDS_ONLY, only SET_OPEN_LOOP, SET_BRAKE,
   SET_MODE, SET_SETPOINT and SET_WATCHDOG refresh it. Advertised only
   together with DCMT_CAP_CMD_WATCHDOG. */
#define DCMT_CAP_WATCHDOG_LEASE ((uint32_t)1u << 10)
/* Stall faults latch per motor (bread_faults.h): GET_FAULTS reports
   DCMT_FAULT_* bits and BREAD_OP_CLEAR_FAULTS clears them. While any fault
   is latched both motors are braked, and SET_OPEN_LOOP, SET_SETPOINT,
   SET_MODE and any brake release are refused with BREAD_REFUSE_FAULT.
   Advertised only together with DCMT_CAP_REFUSES. */
#define DCMT_CAP_FAULTS ((uint32_t)1u << 11)
/* GET_INPUTS reports the averaged ADC counts of the encoder-header pins
   built as analog inputs (see GET_INPUTS above). Without it, do not query
   GET_INPUTS. */
#define DCMT_CAP_INPUTS ((uint32_t)1u << 12)
/* SET_SPEED_FF sets the speed loop's per-motor feedforward (see
   SET_SPEED_FF above). Advertised only together with
   DCMT_CAP_CLOSED_LOOP_SPEED. Without it, do not send SET_SPEED_FF. */
#define DCMT_CAP_SPEED_FEEDFORWARD ((uint32_t)1u << 13)
/* Bit 14 is proposed for the input window (#81). */
/* Motor 1's or motor 2's encoder header is built as an encoder input, so
   GET_STATE's pos1 or pos2 is that encoder's count. Set from the build,
   independent of the closed-loop flags: an open-loop build with one encoder
   advertises that motor's bit only. Without it, that motor's pos reads 0
   and means nothing. */
#define DCMT_CAP_ENCODER_M1 ((uint32_t)1u << 15)
#define DCMT_CAP_ENCODER_M2 ((uint32_t)1u << 16)

/* GET_FAULTS bits: the motor was driven but its encoder did not advance. */
#define DCMT_FAULT_M1_STALL 0x01
#define DCMT_FAULT_M2_STALL 0x02

#define DCMT_CAP_BASELINE_FLAGS (DCMT_CAP_OPEN_LOOP_CONTROL | DCMT_CAP_BRAKE_CONTROL)

static inline int dcmt_validate_write_device(const crumbs_device_t *dev)
{
    if (!dev || !dev->ctx || !dev->write_fn)
        return -1;
    return 0;
}

static inline int dcmt_validate_query_device(const crumbs_device_t *dev)
{
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    if (!dev->read_fn || !dev->delay_fn)
        return -1;
    return 0;
}

/*
 * SET wrappers keep their scalar parameters and pack through the payload
 * struct, so the bytes come from the same field list the Slice unpacks.
 */
static inline int dcmt_send_set_open_loop(const crumbs_device_t *dev, int16_t m1_pwm, int16_t m2_pwm)
{
    crumbs_message_t msg;
    dcmt_set_open_loop_t v;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    v.m1_pwm = m1_pwm;
    v.m2_pwm = m2_pwm;
    crumbs_msg_init(&msg, DCMT_TYPE_ID, DCMT_OP_SET_OPEN_LOOP);
    if (dcmt_set_open_loop_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int dcmt_send_set_brake(const crumbs_device_t *dev, uint8_t m1_brake, uint8_t m2_brake)
{
    crumbs_message_t msg;
    dcmt_set_brake_t v;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    v.m1_brake = m1_brake;
    v.m2_brake = m2_brake;
    crumbs_msg_init(&msg, DCMT_TYPE_ID, DCMT_OP_SET_BRAKE);
    if (dcmt_set_brake_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* mode1 and mode2 are DCMT_MODE_*, for motor 1 and motor 2. */
static inline int dcmt_send_set_mode(const crumbs_device_t *dev, uint8_t mode1, uint8_t mode2)
{
    crumbs_message_t msg;
    dcmt_set_mode_t v;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    v.mode1 = mode1;
    v.mode2 = mode2;
    crumbs_msg_init(&msg, DCMT_TYPE_ID, DCMT_OP_SET_MODE);
    if (dcmt_set_mode_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* loop is DCMT_PID_LOOP_*. Targets are not range-checked here: firmware
   refuses one outside DCMT_POSITION_TARGET_MAX or DCMT_SPEED_TARGET_MAX. */
static inline int dcmt_send_set_setpoint(const crumbs_device_t *dev, uint8_t loop,
                                         int32_t target1, int32_t target2)
{
    crumbs_message_t msg;
    dcmt_set_setpoint_t v;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    v.loop = loop;
    v.target1 = target1;
    v.target2 = target2;
    crumbs_msg_init(&msg, DCMT_TYPE_ID, DCMT_OP_SET_SETPOINT);
    if (dcmt_set_setpoint_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* loop is DCMT_PID_LOOP_*; each gain is the gain x1000. */
static inline int dcmt_send_set_pid(const crumbs_device_t *dev, uint8_t loop,
                                    uint16_t kp1_x1000, uint16_t ki1_x1000, uint16_t kd1_x1000,
                                    uint16_t kp2_x1000, uint16_t ki2_x1000, uint16_t kd2_x1000)
{
    crumbs_message_t msg;
    dcmt_set_pid_t v;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    v.loop = loop;
    v.kp1_x1000 = kp1_x1000;
    v.ki1_x1000 = ki1_x1000;
    v.kd1_x1000 = kd1_x1000;
    v.kp2_x1000 = kp2_x1000;
    v.ki2_x1000 = ki2_x1000;
    v.kd2_x1000 = kd2_x1000;
    crumbs_msg_init(&msg, DCMT_TYPE_ID, DCMT_OP_SET_PID);
    if (dcmt_set_pid_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* static and trim are PWM; each rpm_per_pwm is RPM per PWM step x1000.
   Send only when DCMT_CAP_SPEED_FEEDFORWARD is advertised. */
static inline int dcmt_send_set_speed_ff(const crumbs_device_t *dev,
                                         uint8_t static1, uint16_t rpm_per_pwm1_x1000, uint8_t trim1,
                                         uint8_t static2, uint16_t rpm_per_pwm2_x1000, uint8_t trim2)
{
    crumbs_message_t msg;
    dcmt_set_speed_ff_t v;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    v.static1 = static1;
    v.rpm_per_pwm1_x1000 = rpm_per_pwm1_x1000;
    v.trim1 = trim1;
    v.static2 = static2;
    v.rpm_per_pwm2_x1000 = rpm_per_pwm2_x1000;
    v.trim2 = trim2;
    crumbs_msg_init(&msg, DCMT_TYPE_ID, DCMT_OP_SET_SPEED_FF);
    if (dcmt_set_speed_ff_pack(&msg, &v) != 0)
        return -1;
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int dcmt_send_set_watchdog(const crumbs_device_t *dev, uint16_t timeout_ms)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, DCMT_TYPE_ID, BREAD_OP_SET_WATCHDOG);
    crumbs_msg_add_u16(&msg, timeout_ms);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* The 3-byte SET_WATCHDOG (BREAD_WATCHDOG_FLAG_*). Send only when
   DCMT_CAP_WATCHDOG_LEASE is advertised. */
static inline int dcmt_send_set_watchdog_lease(const crumbs_device_t *dev, uint16_t timeout_ms, uint8_t flags)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, DCMT_TYPE_ID, BREAD_OP_SET_WATCHDOG);
    crumbs_msg_add_u16(&msg, timeout_ms);
    crumbs_msg_add_u8(&msg, flags);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* Send only when DCMT_CAP_FAULTS is advertised, and only on an operator's
   request. Empty payload; clears every latched fault and nothing else. */
static inline int dcmt_send_clear_faults(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, DCMT_TYPE_ID, BREAD_OP_CLEAR_FAULTS);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* Send only when DCMT_CAP_CLEAR_WATCHDOG_TRIP is advertised, and only on an
   operator's request. Empty payload; clears the trip and nothing else. */
static inline int dcmt_send_clear_watchdog_trip(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, DCMT_TYPE_ID, BREAD_OP_CLEAR_WATCHDOG_TRIP);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int dcmt_query_state(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, DCMT_OP_GET_STATE);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int dcmt_query_setpoints(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, DCMT_OP_GET_SETPOINTS);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

/* Send only when DCMT_CAP_INPUTS is advertised. */
static inline int dcmt_query_inputs(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, DCMT_OP_GET_INPUTS);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int dcmt_query_version(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, 0x00);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int dcmt_query_caps(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, BREAD_OP_GET_CAPS);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int dcmt_query_faults(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, BREAD_OP_GET_FAULTS);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

static inline int dcmt_query_watchdog(const crumbs_device_t *dev)
{
    crumbs_message_t msg;
    if (dcmt_validate_write_device(dev) != 0)
        return -1;
    crumbs_msg_init(&msg, 0, CRUMBS_CMD_SET_REPLY);
    crumbs_msg_add_u8(&msg, BREAD_OP_GET_WATCHDOG);
    return crumbs_controller_send(dev->ctx, dev->addr, &msg, dev->write_fn, dev->io);
}

typedef struct
{
    uint16_t crumbs_version;
    uint8_t fw_major;
    uint8_t fw_minor;
    uint8_t fw_patch;
} dcmt_version_result_t;

typedef struct
{
    uint8_t schema;
    uint8_t level;
    uint32_t flags;
} dcmt_caps_result_t;


/*
 * Parse a SET_PID payload, for the Slice. The payload must be exactly
 * DCMT_SET_PID_PAYLOAD_LEN bytes; anything else returns -1 and leaves out
 * untouched. dcmt_set_pid_unpack() alone accepts trailing bytes, so firmware
 * uses this instead. It does not check loop: firmware rejects a value it
 * does not define.
 */
static inline int dcmt_parse_set_pid_payload(const uint8_t *data, uint8_t data_len, dcmt_set_pid_t *out)
{
    if (!data || !out)
        return -1;
    if (data_len != DCMT_SET_PID_PAYLOAD_LEN)
        return -1;
    return dcmt_set_pid_unpack(data, data_len, out);
}

/*
 * Parse a SET_MODE payload, for the Slice. The payload must be exactly
 * DCMT_SET_MODE_PAYLOAD_LEN bytes; anything else returns -1 and leaves out
 * untouched, and firmware refuses it with BREAD_REFUSE_MALFORMED. It does
 * not check the modes: firmware refuses those (SET_MODE above).
 */
static inline int dcmt_parse_set_mode_payload(const uint8_t *data, uint8_t data_len, dcmt_set_mode_t *out)
{
    if (!data || !out)
        return -1;
    if (data_len != DCMT_SET_MODE_PAYLOAD_LEN)
        return -1;
    return dcmt_set_mode_unpack(data, data_len, out);
}

/*
 * Parse a SET_SETPOINT payload, for the Slice. The payload must be exactly
 * DCMT_SET_SETPOINT_PAYLOAD_LEN bytes; anything else returns -1 and leaves
 * out untouched, and firmware refuses it with BREAD_REFUSE_MALFORMED. It
 * checks neither loop nor the targets' range: firmware refuses those with
 * BREAD_REFUSE_UNDEFINED_VALUE.
 */
static inline int dcmt_parse_set_setpoint_payload(const uint8_t *data, uint8_t data_len,
                                                  dcmt_set_setpoint_t *out)
{
    if (!data || !out)
        return -1;
    if (data_len != DCMT_SET_SETPOINT_PAYLOAD_LEN)
        return -1;
    return dcmt_set_setpoint_unpack(data, data_len, out);
}

/*
 * Parse a SET_SPEED_FF payload, for the Slice. The payload must be exactly
 * DCMT_SET_SPEED_FF_PAYLOAD_LEN bytes; anything else returns -1 and leaves
 * out untouched, and firmware refuses it with BREAD_REFUSE_MALFORMED.
 * dcmt_set_speed_ff_unpack() alone accepts trailing bytes, so firmware uses
 * this instead.
 */
static inline int dcmt_parse_set_speed_ff_payload(const uint8_t *data, uint8_t data_len,
                                                  dcmt_set_speed_ff_t *out)
{
    if (!data || !out)
        return -1;
    if (data_len != DCMT_SET_SPEED_FF_PAYLOAD_LEN)
        return -1;
    return dcmt_set_speed_ff_unpack(data, data_len, out);
}

/*
 * Parse a DCMT GET_STATE payload into a state result. Shared by
 * dcmt_get_state() and by controllers that run the query round-trip through
 * their own transport (retry/locking/timing) and only need the wire layout.
 * The payload must be exactly DCMT_STATE_FIXED_LEN bytes; anything else
 * returns -1 and leaves out untouched.
 */
static inline int dcmt_parse_state_payload(const uint8_t *data, uint8_t data_len, dcmt_state_result_t *out)
{
    if (!data || !out)
        return -1;

    if (data_len != DCMT_STATE_FIXED_LEN)
        return -1;

    return dcmt_state_unpack(data, data_len, out);
}

/*
 * The getters (dcmt_get_*) stage their query with SET_REPLY, wait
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
static inline int dcmt_get_state(const crumbs_device_t *dev, dcmt_state_result_t *out)
{
    crumbs_message_t reply;
    int rc;

    if (!out || dcmt_validate_query_device(dev) != 0)
        return -1;

    rc = dcmt_query_state(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, DCMT_TYPE_ID, DCMT_OP_GET_STATE, &reply,
                                       dev->read_fn, dev->io);
    if (rc != 0)
        return rc;

    return dcmt_parse_state_payload(reply.data, reply.data_len, out);
}

/*
 * Parse a DCMT GET_SETPOINTS payload. The payload must be exactly
 * DCMT_SETPOINTS_FIXED_LEN bytes; anything else returns -1 and leaves out
 * untouched.
 */
static inline int dcmt_parse_setpoints_payload(const uint8_t *data, uint8_t data_len,
                                               dcmt_setpoints_result_t *out)
{
    if (!data || !out)
        return -1;

    if (data_len != DCMT_SETPOINTS_FIXED_LEN)
        return -1;

    return dcmt_setpoints_unpack(data, data_len, out);
}

static inline int dcmt_get_setpoints(const crumbs_device_t *dev, dcmt_setpoints_result_t *out)
{
    crumbs_message_t reply;
    int rc;

    if (!out || dcmt_validate_query_device(dev) != 0)
        return -1;

    rc = dcmt_query_setpoints(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, DCMT_TYPE_ID, DCMT_OP_GET_SETPOINTS, &reply,
                                       dev->read_fn, dev->io);
    if (rc != 0)
        return rc;

    return dcmt_parse_setpoints_payload(reply.data, reply.data_len, out);
}

/*
 * Parse a DCMT GET_INPUTS payload. The payload must be exactly
 * DCMT_INPUTS_FIXED_LEN bytes; anything else returns -1 and leaves out
 * untouched.
 */
static inline int dcmt_parse_inputs_payload(const uint8_t *data, uint8_t data_len, dcmt_inputs_result_t *out)
{
    if (!data || !out)
        return -1;

    if (data_len != DCMT_INPUTS_FIXED_LEN)
        return -1;

    return dcmt_inputs_unpack(data, data_len, out);
}

/* Query only when DCMT_CAP_INPUTS is advertised. */
static inline int dcmt_get_inputs(const crumbs_device_t *dev, dcmt_inputs_result_t *out)
{
    crumbs_message_t reply;
    int rc;

    if (!out || dcmt_validate_query_device(dev) != 0)
        return -1;

    rc = dcmt_query_inputs(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, DCMT_TYPE_ID, DCMT_OP_GET_INPUTS, &reply,
                                       dev->read_fn, dev->io);
    if (rc != 0)
        return rc;

    return dcmt_parse_inputs_payload(reply.data, reply.data_len, out);
}

static inline int dcmt_get_version(const crumbs_device_t *dev, dcmt_version_result_t *out)
{
    crumbs_message_t reply;
    dcmt_version_result_t v;
    int rc;

    if (!out || dcmt_validate_query_device(dev) != 0)
        return -1;
    memset(&v, 0, sizeof v);

    rc = dcmt_query_version(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, DCMT_TYPE_ID, 0x00, &reply,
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

static inline int dcmt_get_caps(const crumbs_device_t *dev, dcmt_caps_result_t *out)
{
    crumbs_message_t reply;
    bread_caps_result_t parsed;
    int rc;

    if (!out || dcmt_validate_query_device(dev) != 0)
        return -1;

    rc = dcmt_query_caps(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, DCMT_TYPE_ID, BREAD_OP_GET_CAPS, &reply,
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

static inline int dcmt_get_watchdog(const crumbs_device_t *dev, bread_watchdog_result_t *out)
{
    crumbs_message_t reply;
    int rc;

    if (!out || dcmt_validate_query_device(dev) != 0)
        return -1;

    rc = dcmt_query_watchdog(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, DCMT_TYPE_ID, BREAD_OP_GET_WATCHDOG, &reply,
                                       dev->read_fn, dev->io);
    if (rc != 0)
        return rc;

    return bread_watchdog_parse_payload(reply.data, reply.data_len, out);
}

static inline int dcmt_get_faults(const crumbs_device_t *dev, bread_faults_result_t *out)
{
    crumbs_message_t reply;
    int rc;

    if (!out || dcmt_validate_query_device(dev) != 0)
        return -1;

    rc = dcmt_query_faults(dev);
    if (rc != 0)
        return rc;

    dev->delay_fn(CRUMBS_DEFAULT_QUERY_DELAY_US);

    rc = crumbs_controller_read_expect(dev->ctx, dev->addr, DCMT_TYPE_ID, BREAD_OP_GET_FAULTS, &reply,
                                       dev->read_fn, dev->io);
    if (rc != 0)
        return rc;

    return bread_faults_parse_payload(reply.data, reply.data_len, out);
}

#ifdef __cplusplus
}
#endif

#endif // DCMT_OPS_H
