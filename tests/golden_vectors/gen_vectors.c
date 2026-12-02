/*
 * Golden-vector generator for the Python codec.
 *
 * Calls every controller-side send and query helper in the contract headers
 * through a write function that captures the frame, decodes the frame with
 * CRUMBS, and records the type id, opcode and payload bytes. Calls every
 * payload parser on known replies and records the parsed fields, or the
 * rejection of a short payload. Every parser also gets a payload one byte
 * over its fixed length, so the file records whether the C accepts
 * trailing bytes (rlht state, caps, version) or rejects them (dcmt state,
 * dcmt inputs, watchdog).
 *
 * The output is deterministic: fixed key order, no timestamps, no
 * environment-dependent values. CI regenerates tests/golden_vectors/vectors.json
 * and fails on any difference, so a header change that moves bytes must be
 * committed together with the vectors it changes.
 *
 * Usage: bread_contracts_gen_vectors <output.json | ->
 */
#include <bread/bread_ops.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 * Frame capture
 * ------------------------------------------------------------------------- */

typedef struct
{
    uint8_t frame[CRUMBS_MESSAGE_MAX_SIZE];
    size_t len;
    int calls;
} capture_t;

static capture_t g_capture;
static crumbs_context_t g_ctx;
static crumbs_device_t g_dev;

static int capture_write(void *user_ctx, uint8_t addr, const uint8_t *data, size_t len)
{
    capture_t *cap = (capture_t *)user_ctx;
    (void)addr;
    if (len > sizeof(cap->frame))
        return -1;
    memcpy(cap->frame, data, len);
    cap->len = len;
    cap->calls++;
    return 0;
}

static void die(const char *what)
{
    fprintf(stderr, "gen_vectors: %s\n", what);
    exit(1);
}

/* ---------------------------------------------------------------------------
 * JSON output
 * ------------------------------------------------------------------------- */

static FILE *g_out;
static int g_first_in_array;

static void put_hex(const uint8_t *data, size_t len)
{
    size_t i;
    fputc('"', g_out);
    for (i = 0; i < len; i++)
        fprintf(g_out, "%02x", data[i]);
    fputc('"', g_out);
}

static void array_begin(const char *key)
{
    fprintf(g_out, "  \"%s\": [", key);
    g_first_in_array = 1;
}

static void array_end(int last)
{
    fprintf(g_out, "\n  ]%s\n", last ? "" : ",");
}

static void element_begin(void)
{
    fprintf(g_out, "%s\n    {\n", g_first_in_array ? "" : ",");
    g_first_in_array = 0;
}

static void element_end(void)
{
    fprintf(g_out, "    }");
}

static void field_str(const char *key, const char *value, int last)
{
    fprintf(g_out, "      \"%s\": \"%s\"%s\n", key, value, last ? "" : ",");
}

static void field_int(const char *key, long long value, int last)
{
    fprintf(g_out, "      \"%s\": %lld%s\n", key, value, last ? "" : ",");
}

static void field_hex(const char *key, const uint8_t *data, size_t len, int last)
{
    fprintf(g_out, "      \"%s\": ", key);
    put_hex(data, len);
    fprintf(g_out, "%s\n", last ? "" : ",");
}

/* ---------------------------------------------------------------------------
 * Constants
 * ------------------------------------------------------------------------- */

static int g_first_const;

static void emit_const(const char *name, long long value)
{
    fprintf(g_out, "%s\n    \"%s\": %lld", g_first_const ? "" : ",", name, value);
    g_first_const = 0;
}

#define CONST(x) emit_const(#x, (long long)(x))

static void emit_constants(void)
{
    fprintf(g_out, "  \"constants\": {");
    g_first_const = 1;

    CONST(CRUMBS_TYPE_ID_ANY);
    CONST(CRUMBS_CMD_SET_REPLY);
    CONST(CRUMBS_MAX_PAYLOAD);

    CONST(BREAD_INVALID_I16);
    CONST(BREAD_INVALID_U8);
    CONST(BREAD_OP_GET_CAPS);
    CONST(BREAD_CAPS_SCHEMA_V1);
    CONST(BREAD_CAPS_V1_PAYLOAD_LEN);

    CONST(BREAD_OP_SET_WATCHDOG);
    CONST(BREAD_OP_GET_WATCHDOG);
    CONST(BREAD_OP_CLEAR_WATCHDOG_TRIP);
    CONST(BREAD_WATCHDOG_SET_PAYLOAD_LEN);
    CONST(BREAD_WATCHDOG_SET_LEASE_PAYLOAD_LEN);
    CONST(BREAD_WATCHDOG_FLAG_COMMANDS_ONLY);
    CONST(BREAD_WATCHDOG_CLEAR_TRIP_PAYLOAD_LEN);
    CONST(BREAD_WATCHDOG_OFF_ARMED);
    CONST(BREAD_WATCHDOG_OFF_TIMEOUT_MS);
    CONST(BREAD_WATCHDOG_OFF_TRIPPED);
    CONST(BREAD_WATCHDOG_OFF_TRIP_COUNT);
    CONST(BREAD_WATCHDOG_FIXED_LEN);

    CONST(BREAD_OP_CLEAR_FAULTS);
    CONST(BREAD_OP_GET_FAULTS);
    CONST(BREAD_FAULTS_CLEAR_PAYLOAD_LEN);
    CONST(BREAD_FAULTS_OFF_FAULTS);
    CONST(BREAD_FAULTS_FIXED_LEN);

    CONST(BREAD_REFUSE_MALFORMED);
    CONST(BREAD_REFUSE_WATCHDOG_TRIP);
    CONST(BREAD_REFUSE_ESTOP);
    CONST(BREAD_REFUSE_UNDEFINED_VALUE);
    CONST(BREAD_REFUSE_NOT_BUILT);
    CONST(BREAD_REFUSE_WRONG_MODE);
    CONST(BREAD_REFUSE_UNKNOWN_OP);
    CONST(BREAD_REFUSE_FAULT);

    CONST(BREAD_MIN_CRUMBS_VERSION);

    CONST(RLHT_TYPE_ID);
    CONST(RLHT_MODULE_VER_MAJOR);
    CONST(RLHT_MODULE_VER_MINOR);
    CONST(RLHT_MODULE_VER_PATCH);
    CONST(RLHT_MODE_CLOSED_LOOP);
    CONST(RLHT_MODE_OPEN_LOOP);
    CONST(RLHT_PERIOD_MIN_MS);
    CONST(RLHT_PERIOD_MAX_MS);
    CONST(RLHT_OPEN_DUTY_MAX_PCT);
    CONST(RLHT_OP_SET_MODE);
    CONST(RLHT_OP_SET_SETPOINTS);
    CONST(RLHT_OP_SET_PID);
    CONST(RLHT_OP_SET_PERIODS);
    CONST(RLHT_OP_SET_TC_SELECT);
    CONST(RLHT_OP_SET_OPEN_DUTY);
    CONST(RLHT_OP_SET_PID_PCT);
    CONST(RLHT_OP_GET_STATE);
    CONST(RLHT_FLAG_ESTOP);
    CONST(RLHT_FLAG_RELAY1_ON);
    CONST(RLHT_FLAG_RELAY2_ON);
    CONST(RLHT_FLAG_FAULT);
    CONST(RLHT_SET_PID_PAYLOAD_LEN);
    CONST(RLHT_SET_PID_X1000_PAYLOAD_LEN);
    CONST(RLHT_SET_PID_PCT_PAYLOAD_LEN);
    CONST(RLHT_FAULT_H1_OVERTEMP);
    CONST(RLHT_FAULT_H1_NO_RISE);
    CONST(RLHT_FAULT_H1_SENSOR);
    CONST(RLHT_FAULT_H2_OVERTEMP);
    CONST(RLHT_FAULT_H2_NO_RISE);
    CONST(RLHT_FAULT_H2_SENSOR);
    CONST(RLHT_CAP_LEVEL_1);
    CONST(RLHT_CAP_LEVEL_2);
    CONST(RLHT_CAP_LEVEL_3);
    CONST(RLHT_CAP_MODE_CONTROL);
    CONST(RLHT_CAP_SETPOINT_CONTROL);
    CONST(RLHT_CAP_PID_TUNING);
    CONST(RLHT_CAP_PERIOD_CONTROL);
    CONST(RLHT_CAP_TC_SELECT);
    CONST(RLHT_CAP_OPEN_DUTY_CONTROL);
    CONST(RLHT_CAP_CMD_WATCHDOG);
    CONST(RLHT_CAP_CLEAR_WATCHDOG_TRIP);
    CONST(RLHT_CAP_ESTOP_COUNT);
    CONST(RLHT_CAP_REFUSES);
    CONST(RLHT_CAP_ESTOP_HOLD);
    CONST(RLHT_CAP_WATCHDOG_LEASE);
    CONST(RLHT_CAP_PID_X1000);
    CONST(RLHT_CAP_FAULTS);
    CONST(RLHT_CAP_SETPOINT_LIMITS);
    CONST(RLHT_CAP_PID_PERCENT);
    CONST(RLHT_STATE_OFF_ESTOP_COUNT);
    CONST(RLHT_CAP_BASELINE_FLAGS);

    CONST(DCMT_TYPE_ID);
    CONST(DCMT_MODULE_VER_MAJOR);
    CONST(DCMT_MODULE_VER_MINOR);
    CONST(DCMT_MODULE_VER_PATCH);
    CONST(DCMT_OP_SET_OPEN_LOOP);
    CONST(DCMT_OP_SET_BRAKE);
    CONST(DCMT_OP_SET_MODE);
    CONST(DCMT_OP_SET_SETPOINT);
    CONST(DCMT_OP_SET_PID);
    CONST(DCMT_OP_SET_SPEED_FF);
    CONST(DCMT_OP_GET_STATE);
    CONST(DCMT_OP_GET_INPUTS);
    CONST(DCMT_OP_GET_SETPOINTS);
    CONST(DCMT_PWM_MAX);
    CONST(DCMT_POSITION_TARGET_MAX);
    CONST(DCMT_SPEED_TARGET_MAX);
    CONST(DCMT_SET_PID_PAYLOAD_LEN);
    CONST(DCMT_SET_SPEED_FF_OFF_STATIC1);
    CONST(DCMT_SET_SPEED_FF_OFF_RPM_PER_PWM1);
    CONST(DCMT_SET_SPEED_FF_OFF_TRIM1);
    CONST(DCMT_SET_SPEED_FF_OFF_STATIC2);
    CONST(DCMT_SET_SPEED_FF_OFF_RPM_PER_PWM2);
    CONST(DCMT_SET_SPEED_FF_OFF_TRIM2);
    CONST(DCMT_SET_SPEED_FF_PAYLOAD_LEN);
    CONST(DCMT_SPEED_FF_TRIM_UNBOUNDED);
    CONST(DCMT_SET_SETPOINT_PAYLOAD_LEN);
    CONST(DCMT_SET_MODE_PAYLOAD_LEN);
    CONST(DCMT_FAULT_M1_STALL);
    CONST(DCMT_FAULT_M2_STALL);
    CONST(DCMT_PID_LOOP_POSITION);
    CONST(DCMT_PID_LOOP_SPEED);
    CONST(DCMT_STATE_OFF_MODE1);
    CONST(DCMT_STATE_OFF_MODE2);
    CONST(DCMT_STATE_OFF_FLAGS);
    CONST(DCMT_STATE_OFF_M1_PWM);
    CONST(DCMT_STATE_OFF_M2_PWM);
    CONST(DCMT_STATE_OFF_POS1);
    CONST(DCMT_STATE_OFF_POS2);
    CONST(DCMT_STATE_OFF_SPD1);
    CONST(DCMT_STATE_OFF_SPD2);
    CONST(DCMT_STATE_OFF_ESTOP_COUNT);
    CONST(DCMT_STATE_FIXED_LEN);
    CONST(DCMT_FLAG_ESTOP);
    CONST(DCMT_FLAG_BRAKE1);
    CONST(DCMT_FLAG_BRAKE2);
    CONST(DCMT_FLAG_FAULT);
    CONST(DCMT_SETPOINTS_OFF_POS_SP1);
    CONST(DCMT_SETPOINTS_OFF_POS_SP2);
    CONST(DCMT_SETPOINTS_OFF_SPD_SP1);
    CONST(DCMT_SETPOINTS_OFF_SPD_SP2);
    CONST(DCMT_SETPOINTS_FIXED_LEN);
    CONST(DCMT_INPUTS_OFF_VALID);
    CONST(DCMT_INPUTS_OFF_BITS);
    CONST(DCMT_INPUTS_OFF_P1A);
    CONST(DCMT_INPUTS_OFF_P1B);
    CONST(DCMT_INPUTS_OFF_P2A);
    CONST(DCMT_INPUTS_OFF_P2B);
    CONST(DCMT_INPUTS_FIXED_LEN);
    CONST(DCMT_INPUT_VALID_P1A);
    CONST(DCMT_INPUT_VALID_P1B);
    CONST(DCMT_INPUT_VALID_P2A);
    CONST(DCMT_INPUT_VALID_P2B);
    CONST(DCMT_MODE_OPEN_LOOP);
    CONST(DCMT_MODE_CLOSED_POSITION);
    CONST(DCMT_MODE_CLOSED_SPEED);
    CONST(DCMT_CAP_LEVEL_1);
    CONST(DCMT_CAP_LEVEL_2);
    CONST(DCMT_CAP_LEVEL_3);
    CONST(DCMT_CAP_OPEN_LOOP_CONTROL);
    CONST(DCMT_CAP_BRAKE_CONTROL);
    CONST(DCMT_CAP_CLOSED_LOOP_POSITION);
    CONST(DCMT_CAP_CLOSED_LOOP_SPEED);
    CONST(DCMT_CAP_PID_TUNING);
    CONST(DCMT_CAP_CMD_WATCHDOG);
    CONST(DCMT_CAP_CLEAR_WATCHDOG_TRIP);
    CONST(DCMT_CAP_ESTOP_HOLD);
    CONST(DCMT_CAP_REFUSES);
    CONST(DCMT_CAP_WATCHDOG_LEASE);
    CONST(DCMT_CAP_FAULTS);
    CONST(DCMT_CAP_INPUTS);
    CONST(DCMT_CAP_SPEED_FEEDFORWARD);
    CONST(DCMT_CAP_ENCODER_M1);
    CONST(DCMT_CAP_ENCODER_M2);
    CONST(DCMT_CAP_BASELINE_FLAGS);

    fprintf(g_out, "\n  },\n");
}

/* ---------------------------------------------------------------------------
 * Encode vectors: one record per captured frame
 * ------------------------------------------------------------------------- */

/*
 * Record the frame captured by the last send helper. The frame is decoded by
 * CRUMBS itself, so the recorded type id, opcode and payload are what a
 * CRUMBS peripheral would see, not what this program assumes about the
 * frame layout.
 */
static void emit_encode(const char *name, const char *args_json,
                        const char *type_id_name, const char *opcode_name,
                        int send_rc)
{
    crumbs_message_t decoded;

    if (send_rc != 0)
        die(name);
    if (g_capture.calls != 1)
        die("send helper did not write exactly one frame");
    if (crumbs_decode_message(g_capture.frame, g_capture.len, &decoded, NULL) != 0)
        die("captured frame does not decode");

    element_begin();
    field_str("name", name, 0);
    fprintf(g_out, "      \"args\": {%s},\n", args_json);
    field_str("type_id_name", type_id_name, 0);
    field_int("type_id", decoded.type_id, 0);
    field_str("opcode_name", opcode_name, 0);
    field_int("opcode", decoded.opcode, 0);
    field_hex("payload", decoded.data, decoded.data_len, 1);
    element_end();

    memset(&g_capture, 0, sizeof(g_capture));
}

#define ARGS(buf, ...) snprintf(buf, sizeof(buf), __VA_ARGS__)

static void vec_rlht_send_set_mode(uint8_t mode)
{
    char a[64];
    ARGS(a, "\"mode\": %u", mode);
    emit_encode("rlht_send_set_mode", a, "RLHT_TYPE_ID", "RLHT_OP_SET_MODE",
                rlht_send_set_mode(&g_dev, mode));
}

static void vec_rlht_send_set_setpoints(int16_t sp1, int16_t sp2)
{
    char a[96];
    ARGS(a, "\"sp1_deci_c\": %d, \"sp2_deci_c\": %d", sp1, sp2);
    emit_encode("rlht_send_set_setpoints", a, "RLHT_TYPE_ID", "RLHT_OP_SET_SETPOINTS",
                rlht_send_set_setpoints(&g_dev, sp1, sp2));
}

static void vec_rlht_send_set_pid_x10(uint8_t kp1, uint8_t ki1, uint8_t kd1,
                                      uint8_t kp2, uint8_t ki2, uint8_t kd2)
{
    char a[160];
    ARGS(a, "\"kp1_x10\": %u, \"ki1_x10\": %u, \"kd1_x10\": %u, "
            "\"kp2_x10\": %u, \"ki2_x10\": %u, \"kd2_x10\": %u",
         kp1, ki1, kd1, kp2, ki2, kd2);
    emit_encode("rlht_send_set_pid_x10", a, "RLHT_TYPE_ID", "RLHT_OP_SET_PID",
                rlht_send_set_pid_x10(&g_dev, kp1, ki1, kd1, kp2, ki2, kd2));
}

static void vec_rlht_send_set_periods(uint16_t p1, uint16_t p2)
{
    char a[64];
    ARGS(a, "\"p1_ms\": %u, \"p2_ms\": %u", p1, p2);
    emit_encode("rlht_send_set_periods", a, "RLHT_TYPE_ID", "RLHT_OP_SET_PERIODS",
                rlht_send_set_periods(&g_dev, p1, p2));
}

static void vec_rlht_send_set_tc_select(uint8_t tc1, uint8_t tc2)
{
    char a[64];
    ARGS(a, "\"tc1\": %u, \"tc2\": %u", tc1, tc2);
    emit_encode("rlht_send_set_tc_select", a, "RLHT_TYPE_ID", "RLHT_OP_SET_TC_SELECT",
                rlht_send_set_tc_select(&g_dev, tc1, tc2));
}

static void vec_rlht_send_set_open_duty(uint8_t d1, uint8_t d2)
{
    char a[64];
    ARGS(a, "\"duty1_pct\": %u, \"duty2_pct\": %u", d1, d2);
    emit_encode("rlht_send_set_open_duty", a, "RLHT_TYPE_ID", "RLHT_OP_SET_OPEN_DUTY",
                rlht_send_set_open_duty(&g_dev, d1, d2));
}

static void vec_rlht_send_set_watchdog(uint16_t timeout_ms)
{
    char a[64];
    ARGS(a, "\"timeout_ms\": %u", timeout_ms);
    emit_encode("rlht_send_set_watchdog", a, "RLHT_TYPE_ID", "BREAD_OP_SET_WATCHDOG",
                rlht_send_set_watchdog(&g_dev, timeout_ms));
}

static void vec_rlht_send_set_pid_x1000(uint16_t kp1, uint16_t ki1, uint16_t kd1,
                                        uint16_t kp2, uint16_t ki2, uint16_t kd2)
{
    char a[224];
    ARGS(a, "\"kp1_x1000\": %u, \"ki1_x1000\": %u, \"kd1_x1000\": %u, "
            "\"kp2_x1000\": %u, \"ki2_x1000\": %u, \"kd2_x1000\": %u",
         kp1, ki1, kd1, kp2, ki2, kd2);
    emit_encode("rlht_send_set_pid_x1000", a, "RLHT_TYPE_ID", "RLHT_OP_SET_PID",
                rlht_send_set_pid_x1000(&g_dev, kp1, ki1, kd1, kp2, ki2, kd2));
}

static void vec_rlht_send_set_pid_pct(uint16_t kp1, uint16_t ki1, uint16_t kd1,
                                      uint16_t kp2, uint16_t ki2, uint16_t kd2)
{
    char a[224];
    ARGS(a, "\"kp1_x100\": %u, \"ki1_x100\": %u, \"kd1_x100\": %u, "
            "\"kp2_x100\": %u, \"ki2_x100\": %u, \"kd2_x100\": %u",
         kp1, ki1, kd1, kp2, ki2, kd2);
    emit_encode("rlht_send_set_pid_pct", a, "RLHT_TYPE_ID", "RLHT_OP_SET_PID_PCT",
                rlht_send_set_pid_pct(&g_dev, kp1, ki1, kd1, kp2, ki2, kd2));
}

static void vec_rlht_send_set_watchdog_lease(uint16_t timeout_ms, uint8_t flags)
{
    char a[64];
    ARGS(a, "\"timeout_ms\": %u, \"flags\": %u", timeout_ms, flags);
    emit_encode("rlht_send_set_watchdog_lease", a, "RLHT_TYPE_ID", "BREAD_OP_SET_WATCHDOG",
                rlht_send_set_watchdog_lease(&g_dev, timeout_ms, flags));
}

static void vec_rlht_send_clear_faults(void)
{
    emit_encode("rlht_send_clear_faults", "", "RLHT_TYPE_ID", "BREAD_OP_CLEAR_FAULTS",
                rlht_send_clear_faults(&g_dev));
}

static void vec_rlht_send_clear_watchdog_trip(void)
{
    emit_encode("rlht_send_clear_watchdog_trip", "", "RLHT_TYPE_ID", "BREAD_OP_CLEAR_WATCHDOG_TRIP",
                rlht_send_clear_watchdog_trip(&g_dev));
}

static void vec_dcmt_send_set_open_loop(int16_t m1, int16_t m2)
{
    char a[64];
    ARGS(a, "\"m1_pwm\": %d, \"m2_pwm\": %d", m1, m2);
    emit_encode("dcmt_send_set_open_loop", a, "DCMT_TYPE_ID", "DCMT_OP_SET_OPEN_LOOP",
                dcmt_send_set_open_loop(&g_dev, m1, m2));
}

static void vec_dcmt_send_set_brake(uint8_t b1, uint8_t b2)
{
    char a[64];
    ARGS(a, "\"m1_brake\": %u, \"m2_brake\": %u", b1, b2);
    emit_encode("dcmt_send_set_brake", a, "DCMT_TYPE_ID", "DCMT_OP_SET_BRAKE",
                dcmt_send_set_brake(&g_dev, b1, b2));
}

static void vec_dcmt_send_set_mode(uint8_t mode1, uint8_t mode2)
{
    char a[64];
    ARGS(a, "\"mode1\": %u, \"mode2\": %u", mode1, mode2);
    emit_encode("dcmt_send_set_mode", a, "DCMT_TYPE_ID", "DCMT_OP_SET_MODE",
                dcmt_send_set_mode(&g_dev, mode1, mode2));
}

static void vec_dcmt_send_set_setpoint(uint8_t loop, int32_t t1, int32_t t2)
{
    char a[96];
    ARGS(a, "\"loop\": %u, \"target1\": %ld, \"target2\": %ld", loop, (long)t1, (long)t2);
    emit_encode("dcmt_send_set_setpoint", a, "DCMT_TYPE_ID", "DCMT_OP_SET_SETPOINT",
                dcmt_send_set_setpoint(&g_dev, loop, t1, t2));
}

static void vec_dcmt_send_set_pid(uint8_t loop, uint16_t kp1, uint16_t ki1, uint16_t kd1,
                                  uint16_t kp2, uint16_t ki2, uint16_t kd2)
{
    char a[224];
    ARGS(a, "\"loop\": %u, \"kp1_x1000\": %u, \"ki1_x1000\": %u, \"kd1_x1000\": %u, "
            "\"kp2_x1000\": %u, \"ki2_x1000\": %u, \"kd2_x1000\": %u",
         loop, kp1, ki1, kd1, kp2, ki2, kd2);
    emit_encode("dcmt_send_set_pid", a, "DCMT_TYPE_ID", "DCMT_OP_SET_PID",
                dcmt_send_set_pid(&g_dev, loop, kp1, ki1, kd1, kp2, ki2, kd2));
}

static void vec_dcmt_send_set_speed_ff(uint8_t s1, uint16_t r1, uint8_t t1,
                                       uint8_t s2, uint16_t r2, uint8_t t2)
{
    char a[224];
    ARGS(a, "\"static1\": %u, \"rpm_per_pwm1_x1000\": %u, \"trim1\": %u, "
            "\"static2\": %u, \"rpm_per_pwm2_x1000\": %u, \"trim2\": %u",
         s1, r1, t1, s2, r2, t2);
    emit_encode("dcmt_send_set_speed_ff", a, "DCMT_TYPE_ID", "DCMT_OP_SET_SPEED_FF",
                dcmt_send_set_speed_ff(&g_dev, s1, r1, t1, s2, r2, t2));
}

static void vec_dcmt_send_set_watchdog(uint16_t timeout_ms)
{
    char a[64];
    ARGS(a, "\"timeout_ms\": %u", timeout_ms);
    emit_encode("dcmt_send_set_watchdog", a, "DCMT_TYPE_ID", "BREAD_OP_SET_WATCHDOG",
                dcmt_send_set_watchdog(&g_dev, timeout_ms));
}

static void vec_dcmt_send_set_watchdog_lease(uint16_t timeout_ms, uint8_t flags)
{
    char a[64];
    ARGS(a, "\"timeout_ms\": %u, \"flags\": %u", timeout_ms, flags);
    emit_encode("dcmt_send_set_watchdog_lease", a, "DCMT_TYPE_ID", "BREAD_OP_SET_WATCHDOG",
                dcmt_send_set_watchdog_lease(&g_dev, timeout_ms, flags));
}

static void vec_dcmt_send_clear_faults(void)
{
    emit_encode("dcmt_send_clear_faults", "", "DCMT_TYPE_ID", "BREAD_OP_CLEAR_FAULTS",
                dcmt_send_clear_faults(&g_dev));
}

static void vec_dcmt_send_clear_watchdog_trip(void)
{
    emit_encode("dcmt_send_clear_watchdog_trip", "", "DCMT_TYPE_ID", "BREAD_OP_CLEAR_WATCHDOG_TRIP",
                dcmt_send_clear_watchdog_trip(&g_dev));
}

/* Query helpers carry no arguments: [CRUMBS_TYPE_ID_ANY][CRUMBS_CMD_SET_REPLY][opcode]. */
static void vec_query(const char *name, int rc)
{
    emit_encode(name, "", "CRUMBS_TYPE_ID_ANY", "CRUMBS_CMD_SET_REPLY", rc);
}

static void emit_encode_vectors(void)
{
    array_begin("encode");

    vec_rlht_send_set_mode(RLHT_MODE_CLOSED_LOOP);
    vec_rlht_send_set_mode(RLHT_MODE_OPEN_LOOP);
    vec_rlht_send_set_mode(255);

    vec_rlht_send_set_setpoints(250, 300);
    vec_rlht_send_set_setpoints(-10, 0);
    vec_rlht_send_set_setpoints(0, 0);
    vec_rlht_send_set_setpoints(INT16_MIN, INT16_MAX);
    vec_rlht_send_set_setpoints(INT16_MAX, INT16_MIN);

    vec_rlht_send_set_pid_x10(1, 2, 3, 4, 5, 6);
    vec_rlht_send_set_pid_x10(0, 0, 0, 0, 0, 0);
    vec_rlht_send_set_pid_x10(255, 255, 255, 255, 255, 255);

    vec_rlht_send_set_periods(1000, 2000);
    vec_rlht_send_set_periods(0, 0);
    vec_rlht_send_set_periods(UINT16_MAX, 1);

    vec_rlht_send_set_tc_select(0, 1);
    vec_rlht_send_set_tc_select(3, 2);
    vec_rlht_send_set_tc_select(255, 255);

    vec_rlht_send_set_open_duty(0, 0);
    vec_rlht_send_set_open_duty(50, 100);
    vec_rlht_send_set_open_duty(255, 255);

    vec_rlht_send_set_watchdog(0);
    vec_rlht_send_set_watchdog(5000);
    vec_rlht_send_set_watchdog(UINT16_MAX);
    vec_rlht_send_clear_watchdog_trip();

    /* 1.5 / 0.2 / 0.1 and 50 / 0.01 / 0, gains with a high and a low byte
       each, zero, and extremes. */
    vec_rlht_send_set_pid_x1000(1500, 200, 100, 50000, 10, 0);
    vec_rlht_send_set_pid_x1000(0x0102, 0x0304, 0x0506, 0x0708, 0x090A, 0x0B0C);
    vec_rlht_send_set_pid_x1000(0, 0, 0, 0, 0, 0);
    vec_rlht_send_set_pid_x1000(UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX);
    vec_rlht_send_set_pid_pct(2550, 100, 0, 10000, 5, 0);
    vec_rlht_send_set_pid_pct(0x0102, 0x0304, 0x0506, 0x0708, 0x090A, 0x0B0C);
    vec_rlht_send_set_pid_pct(0, 0, 0, 0, 0, 0);
    vec_rlht_send_set_pid_pct(UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX);

    vec_rlht_send_set_watchdog_lease(5000, BREAD_WATCHDOG_FLAG_COMMANDS_ONLY);
    vec_rlht_send_set_watchdog_lease(0, 0);
    vec_rlht_send_set_watchdog_lease(UINT16_MAX, 255);
    vec_rlht_send_clear_faults();

    vec_query("rlht_query_state", rlht_query_state(&g_dev));
    vec_query("rlht_query_version", rlht_query_version(&g_dev));
    vec_query("rlht_query_caps", rlht_query_caps(&g_dev));
    vec_query("rlht_query_watchdog", rlht_query_watchdog(&g_dev));
    vec_query("rlht_query_faults", rlht_query_faults(&g_dev));

    vec_dcmt_send_set_open_loop(0, 0);
    vec_dcmt_send_set_open_loop(-255, 255);
    vec_dcmt_send_set_open_loop(INT16_MIN, INT16_MAX);

    vec_dcmt_send_set_brake(0, 0);
    vec_dcmt_send_set_brake(1, 0);
    vec_dcmt_send_set_brake(255, 255);

    vec_dcmt_send_set_mode(DCMT_MODE_OPEN_LOOP, DCMT_MODE_OPEN_LOOP);
    vec_dcmt_send_set_mode(DCMT_MODE_CLOSED_SPEED, DCMT_MODE_OPEN_LOOP);
    vec_dcmt_send_set_mode(DCMT_MODE_OPEN_LOOP, DCMT_MODE_CLOSED_POSITION);
    vec_dcmt_send_set_mode(DCMT_MODE_CLOSED_POSITION, DCMT_MODE_CLOSED_SPEED);
    vec_dcmt_send_set_mode(255, 0x80);

    /* Position and speed targets; the position range's ends; values past
       i16 with every byte distinct (catches byte order and i16 truncation);
       zero; and the i32 extremes with an undefined loop, which the codec
       packs as given and firmware refuses. */
    vec_dcmt_send_set_setpoint(DCMT_PID_LOOP_POSITION, 1234, -1234);
    vec_dcmt_send_set_setpoint(DCMT_PID_LOOP_SPEED, 300, -300);
    vec_dcmt_send_set_setpoint(DCMT_PID_LOOP_POSITION, DCMT_POSITION_TARGET_MAX, -DCMT_POSITION_TARGET_MAX);
    vec_dcmt_send_set_setpoint(DCMT_PID_LOOP_POSITION, 0x00012345, -0x00102030);
    vec_dcmt_send_set_setpoint(0, 0, 0);
    vec_dcmt_send_set_setpoint(255, INT32_MIN, INT32_MAX);

    /* DCMT's default gains 0.15 / 0.01 / 0.01 on both loops, distinct
       gains with a high and a low byte each, zero, and extremes. */
    vec_dcmt_send_set_pid(DCMT_PID_LOOP_POSITION, 150, 10, 10, 150, 10, 10);
    vec_dcmt_send_set_pid(DCMT_PID_LOOP_SPEED, 150, 10, 10, 150, 10, 10);
    vec_dcmt_send_set_pid(DCMT_PID_LOOP_POSITION, 0x0102, 0x0304, 0x0506, 0x0708, 0x090A, 0x0B0C);
    vec_dcmt_send_set_pid(0, 0, 0, 0, 0, 0, 0);
    vec_dcmt_send_set_pid(255, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX);

    /* An illustrative calibration (static 40, 0.85 RPM per PWM step, trim 60)
       with motor 2 unbounded; every field distinct, the u8s above 0x7F and
       each u16 with a high and a low byte (catches swaps and byte order);
       zero; and extremes. */
    vec_dcmt_send_set_speed_ff(40, 850, 60, 35, 920, DCMT_SPEED_FF_TRIM_UNBOUNDED);
    vec_dcmt_send_set_speed_ff(0x81, 0x0203, 0x84, 0x85, 0x0607, 0x88);
    vec_dcmt_send_set_speed_ff(0, 0, 0, 0, 0, 0);
    vec_dcmt_send_set_speed_ff(DCMT_PWM_MAX, UINT16_MAX, UINT8_MAX, DCMT_PWM_MAX, UINT16_MAX, UINT8_MAX);

    vec_dcmt_send_set_watchdog(0);
    vec_dcmt_send_set_watchdog(5000);
    vec_dcmt_send_set_watchdog(UINT16_MAX);
    vec_dcmt_send_clear_watchdog_trip();

    vec_dcmt_send_set_watchdog_lease(5000, BREAD_WATCHDOG_FLAG_COMMANDS_ONLY);
    vec_dcmt_send_set_watchdog_lease(0, 0);
    vec_dcmt_send_set_watchdog_lease(UINT16_MAX, 255);
    vec_dcmt_send_clear_faults();

    vec_query("dcmt_query_state", dcmt_query_state(&g_dev));
    vec_query("dcmt_query_version", dcmt_query_version(&g_dev));
    vec_query("dcmt_query_caps", dcmt_query_caps(&g_dev));
    vec_query("dcmt_query_watchdog", dcmt_query_watchdog(&g_dev));
    vec_query("dcmt_query_faults", dcmt_query_faults(&g_dev));
    vec_query("dcmt_query_inputs", dcmt_query_inputs(&g_dev));
    vec_query("dcmt_query_setpoints", dcmt_query_setpoints(&g_dev));

    array_end(0);
}

/* ---------------------------------------------------------------------------
 * Parse vectors: one record per (payload, parser) call
 * ------------------------------------------------------------------------- */

static void parse_header(const char *name, const char *type_id_name, uint8_t type_id,
                         const char *opcode_name, uint8_t opcode,
                         const uint8_t *payload, size_t len, int rc)
{
    element_begin();
    field_str("name", name, 0);
    field_str("type_id_name", type_id_name, 0);
    field_int("type_id", type_id, 0);
    field_str("opcode_name", opcode_name, 0);
    field_int("opcode", opcode, 0);
    field_hex("payload", payload, len, 0);
    field_int("rc", rc, 0);
    if (rc != 0)
    {
        fprintf(g_out, "      \"result\": null\n");
        element_end();
    }
}

#define RESULT_FIELD(key, value, last) \
    fprintf(g_out, "        \"%s\": %lld%s\n", key, (long long)(value), (last) ? "" : ",")

static void result_begin(void)
{
    fprintf(g_out, "      \"result\": {\n");
}

static void result_end(void)
{
    fprintf(g_out, "      }\n");
    element_end();
}

static void vec_rlht_parse_state(const crumbs_message_t *reply, uint8_t len)
{
    rlht_state_result_t r;
    int rc = rlht_parse_state_payload(reply->data, len, &r);

    parse_header("rlht_parse_state_payload", "RLHT_TYPE_ID", RLHT_TYPE_ID,
                 "RLHT_OP_GET_STATE", RLHT_OP_GET_STATE, reply->data, len, rc);
    if (rc != 0)
        return;

    result_begin();
    RESULT_FIELD("mode", r.mode, 0);
    RESULT_FIELD("flags", r.flags, 0);
    RESULT_FIELD("t1_deci_c", r.t1_deci_c, 0);
    RESULT_FIELD("t2_deci_c", r.t2_deci_c, 0);
    RESULT_FIELD("sp1_deci_c", r.sp1_deci_c, 0);
    RESULT_FIELD("sp2_deci_c", r.sp2_deci_c, 0);
    RESULT_FIELD("on1_ms", r.on1_ms, 0);
    RESULT_FIELD("on2_ms", r.on2_ms, 0);
    RESULT_FIELD("period1_ms", r.period1_ms, 0);
    RESULT_FIELD("period2_ms", r.period2_ms, 0);
    RESULT_FIELD("tc_select", r.tc_select, 0);
    RESULT_FIELD("tc1", r.tc1, 0);
    RESULT_FIELD("tc2", r.tc2, 0);
    RESULT_FIELD("estop_count", r.estop_count, 1);
    result_end();
}

static void rlht_state_reply(crumbs_message_t *m, uint8_t mode, uint8_t flags,
                             int16_t t1, int16_t t2, int16_t sp1, int16_t sp2,
                             uint16_t on1, uint16_t on2, uint16_t period1, uint16_t period2,
                             uint8_t tc_select)
{
    crumbs_msg_init(m, RLHT_TYPE_ID, RLHT_OP_GET_STATE);
    crumbs_msg_add_u8(m, mode);
    crumbs_msg_add_u8(m, flags);
    crumbs_msg_add_i16(m, t1);
    crumbs_msg_add_i16(m, t2);
    crumbs_msg_add_i16(m, sp1);
    crumbs_msg_add_i16(m, sp2);
    crumbs_msg_add_u16(m, on1);
    crumbs_msg_add_u16(m, on2);
    crumbs_msg_add_u16(m, period1);
    crumbs_msg_add_u16(m, period2);
    if (crumbs_msg_add_u8(m, tc_select) != 0)
        die("rlht state reply overflow");
}

static void vec_dcmt_parse_state(const crumbs_message_t *reply, uint8_t len)
{
    dcmt_state_result_t r;
    int rc = dcmt_parse_state_payload(reply->data, len, &r);

    parse_header("dcmt_parse_state_payload", "DCMT_TYPE_ID", DCMT_TYPE_ID,
                 "DCMT_OP_GET_STATE", DCMT_OP_GET_STATE, reply->data, len, rc);
    if (rc != 0)
        return;

    result_begin();
    RESULT_FIELD("mode1", r.mode1, 0);
    RESULT_FIELD("mode2", r.mode2, 0);
    RESULT_FIELD("flags", r.flags, 0);
    RESULT_FIELD("m1_pwm", r.m1_pwm, 0);
    RESULT_FIELD("m2_pwm", r.m2_pwm, 0);
    RESULT_FIELD("pos1", r.pos1, 0);
    RESULT_FIELD("pos2", r.pos2, 0);
    RESULT_FIELD("spd1", r.spd1, 0);
    RESULT_FIELD("spd2", r.spd2, 0);
    RESULT_FIELD("estop_count", r.estop_count, 1);
    result_end();
}

static void dcmt_state_reply(crumbs_message_t *m, uint8_t mode1, uint8_t mode2, uint8_t flags,
                             int16_t m1_pwm, int16_t m2_pwm, int32_t pos1, int32_t pos2,
                             int16_t spd1, int16_t spd2, uint8_t estop_count)
{
    crumbs_msg_init(m, DCMT_TYPE_ID, DCMT_OP_GET_STATE);
    crumbs_msg_add_u8(m, mode1);
    crumbs_msg_add_u8(m, mode2);
    crumbs_msg_add_u8(m, flags);
    crumbs_msg_add_i16(m, m1_pwm);
    crumbs_msg_add_i16(m, m2_pwm);
    crumbs_msg_add_i32(m, pos1);
    crumbs_msg_add_i32(m, pos2);
    crumbs_msg_add_i16(m, spd1);
    crumbs_msg_add_i16(m, spd2);
    if (crumbs_msg_add_u8(m, estop_count) != 0)
        die("dcmt state reply overflow");
    if (m->data_len != DCMT_STATE_FIXED_LEN)
        die("dcmt state reply length");
}

static void vec_dcmt_parse_setpoints(const crumbs_message_t *reply, uint8_t len)
{
    dcmt_setpoints_result_t r;
    int rc = dcmt_parse_setpoints_payload(reply->data, len, &r);

    parse_header("dcmt_parse_setpoints_payload", "DCMT_TYPE_ID", DCMT_TYPE_ID,
                 "DCMT_OP_GET_SETPOINTS", DCMT_OP_GET_SETPOINTS, reply->data, len, rc);
    if (rc != 0)
        return;

    result_begin();
    RESULT_FIELD("pos_sp1", r.pos_sp1, 0);
    RESULT_FIELD("pos_sp2", r.pos_sp2, 0);
    RESULT_FIELD("spd_sp1", r.spd_sp1, 0);
    RESULT_FIELD("spd_sp2", r.spd_sp2, 1);
    result_end();
}

static void dcmt_setpoints_reply(crumbs_message_t *m, int32_t pos_sp1, int32_t pos_sp2,
                                 int16_t spd_sp1, int16_t spd_sp2)
{
    crumbs_msg_init(m, DCMT_TYPE_ID, DCMT_OP_GET_SETPOINTS);
    crumbs_msg_add_i32(m, pos_sp1);
    crumbs_msg_add_i32(m, pos_sp2);
    crumbs_msg_add_i16(m, spd_sp1);
    if (crumbs_msg_add_i16(m, spd_sp2) != 0)
        die("dcmt setpoints reply overflow");
    if (m->data_len != DCMT_SETPOINTS_FIXED_LEN)
        die("dcmt setpoints reply length");
}

static void vec_dcmt_parse_inputs(const crumbs_message_t *reply, uint8_t len)
{
    dcmt_inputs_result_t r;
    int rc = dcmt_parse_inputs_payload(reply->data, len, &r);

    parse_header("dcmt_parse_inputs_payload", "DCMT_TYPE_ID", DCMT_TYPE_ID,
                 "DCMT_OP_GET_INPUTS", DCMT_OP_GET_INPUTS, reply->data, len, rc);
    if (rc != 0)
        return;

    result_begin();
    RESULT_FIELD("valid", r.valid, 0);
    RESULT_FIELD("bits", r.bits, 0);
    RESULT_FIELD("p1a", r.p1a, 0);
    RESULT_FIELD("p1b", r.p1b, 0);
    RESULT_FIELD("p2a", r.p2a, 0);
    RESULT_FIELD("p2b", r.p2b, 1);
    result_end();
}

static void dcmt_inputs_reply(crumbs_message_t *m, uint8_t valid, uint8_t bits,
                              uint16_t p1a, uint16_t p1b, uint16_t p2a, uint16_t p2b)
{
    crumbs_msg_init(m, DCMT_TYPE_ID, DCMT_OP_GET_INPUTS);
    crumbs_msg_add_u8(m, valid);
    crumbs_msg_add_u8(m, bits);
    crumbs_msg_add_u16(m, p1a);
    crumbs_msg_add_u16(m, p1b);
    crumbs_msg_add_u16(m, p2a);
    if (crumbs_msg_add_u16(m, p2b) != 0)
        die("dcmt inputs reply overflow");
    if (m->data_len != DCMT_INPUTS_FIXED_LEN)
        die("dcmt inputs reply length");
}

static void vec_bread_caps_parse(const char *type_id_name, const crumbs_message_t *reply, uint8_t len)
{
    bread_caps_result_t r;
    int rc = bread_caps_parse_payload(reply->data, len, &r);

    parse_header("bread_caps_parse_payload", type_id_name, reply->type_id,
                 "BREAD_OP_GET_CAPS", BREAD_OP_GET_CAPS, reply->data, len, rc);
    if (rc != 0)
        return;

    result_begin();
    RESULT_FIELD("schema", r.schema, 0);
    RESULT_FIELD("level", r.level, 0);
    RESULT_FIELD("flags", r.flags, 1);
    result_end();
}

static void vec_bread_watchdog_parse(const char *type_id_name, const crumbs_message_t *reply, uint8_t len)
{
    bread_watchdog_result_t r;
    int rc = bread_watchdog_parse_payload(reply->data, len, &r);

    parse_header("bread_watchdog_parse_payload", type_id_name, reply->type_id,
                 "BREAD_OP_GET_WATCHDOG", BREAD_OP_GET_WATCHDOG, reply->data, len, rc);
    if (rc != 0)
        return;

    result_begin();
    RESULT_FIELD("armed", r.armed, 0);
    RESULT_FIELD("timeout_ms", r.timeout_ms, 0);
    RESULT_FIELD("tripped", r.tripped, 0);
    RESULT_FIELD("trip_count", r.trip_count, 1);
    result_end();
}

static void vec_bread_faults_parse(const char *type_id_name, const crumbs_message_t *reply, uint8_t len)
{
    bread_faults_result_t r;
    int rc = bread_faults_parse_payload(reply->data, len, &r);

    parse_header("bread_faults_parse_payload", type_id_name, reply->type_id,
                 "BREAD_OP_GET_FAULTS", BREAD_OP_GET_FAULTS, reply->data, len, rc);
    if (rc != 0)
        return;

    result_begin();
    RESULT_FIELD("faults", r.faults, 1);
    result_end();
}

/*
 * The version reply has no opcode macro in the headers; rlht_query_version()
 * and dcmt_query_version() request the literal opcode 0x00.
 */
static void vec_bread_parse_version(const char *type_id_name, const crumbs_message_t *reply, uint8_t len)
{
    uint16_t crumbs_ver = 0;
    uint8_t mod_major = 0, mod_minor = 0, mod_patch = 0;
    int rc = bread_parse_version(reply->data, len, &crumbs_ver, &mod_major, &mod_minor, &mod_patch);

    parse_header("bread_parse_version", type_id_name, reply->type_id,
                 "BREAD_OP_GET_VERSION", 0x00, reply->data, len, rc);
    if (rc != 0)
        return;

    result_begin();
    RESULT_FIELD("crumbs_ver", crumbs_ver, 0);
    RESULT_FIELD("mod_major", mod_major, 0);
    RESULT_FIELD("mod_minor", mod_minor, 0);
    RESULT_FIELD("mod_patch", mod_patch, 1);
    result_end();
}

static void version_reply(crumbs_message_t *m, uint8_t type_id, uint16_t crumbs_ver,
                          uint8_t major, uint8_t minor, uint8_t patch)
{
    crumbs_msg_init(m, type_id, 0x00);
    crumbs_msg_add_u16(m, crumbs_ver);
    crumbs_msg_add_u8(m, major);
    crumbs_msg_add_u8(m, minor);
    crumbs_msg_add_u8(m, patch);
}

static void emit_parse_vectors(void)
{
    crumbs_message_t m;

    array_begin("parse");

    /* RLHT GET_STATE: typical, sentinel/extreme, zero, short, empty. */
    rlht_state_reply(&m, RLHT_MODE_CLOSED_LOOP, RLHT_FLAG_RELAY1_ON,
                     500, -10, 250, 300, 100, 200, 1000, 2000, 0x06);
    vec_rlht_parse_state(&m, m.data_len);
    rlht_state_reply(&m, RLHT_MODE_OPEN_LOOP, RLHT_FLAG_ESTOP | RLHT_FLAG_RELAY1_ON | RLHT_FLAG_RELAY2_ON,
                     BREAD_INVALID_I16, INT16_MAX, INT16_MIN, -1, UINT16_MAX, 0, UINT16_MAX, 1, 0xFF);
    vec_rlht_parse_state(&m, m.data_len);
    rlht_state_reply(&m, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    vec_rlht_parse_state(&m, m.data_len);
    /* Every u8 field above 0x7F and distinct from its neighbours: a parser
       that reads a byte as i8 or swaps adjacent fields cannot pass. */
    rlht_state_reply(&m, 0x80, 0x81, 1, 2, 3, 4, 5, 6, 7, 8, 0x82);
    vec_rlht_parse_state(&m, m.data_len);
    vec_rlht_parse_state(&m, (uint8_t)(m.data_len - 1));
    vec_rlht_parse_state(&m, 0);
    /* One trailing byte: rlht_parse_state_payload() reads a fixed prefix and
       accepts it, and reads the byte as estop_count (RLHT_CAP_ESTOP_COUNT). */
    rlht_state_reply(&m, RLHT_MODE_CLOSED_LOOP, RLHT_FLAG_RELAY2_ON,
                     215, 220, 250, 300, 100, 200, 1000, 2000, 0x09);
    crumbs_msg_add_u8(&m, 0xAA);
    vec_rlht_parse_state(&m, m.data_len);
    /* estop_count, as firmware with RLHT_CAP_ESTOP_COUNT appends it: zero, a
       count, and a count with a further byte, which is ignored. */
    rlht_state_reply(&m, RLHT_MODE_CLOSED_LOOP, 0, 250, 250, 250, 250, 0, 0, 1000, 1000, 0x05);
    crumbs_msg_add_u8(&m, 0);
    vec_rlht_parse_state(&m, m.data_len);
    rlht_state_reply(&m, RLHT_MODE_OPEN_LOOP, RLHT_FLAG_ESTOP, 300, 301, 0, 0, 0, 0, 1000, 1000, 0x05);
    crumbs_msg_add_u8(&m, 7);
    vec_rlht_parse_state(&m, m.data_len);
    crumbs_msg_add_u8(&m, 0xBB);
    vec_rlht_parse_state(&m, m.data_len);

    /* DCMT GET_STATE: both motors closed-speed, mixed (motor 1 speed, motor 2
       open loop, motor 2's speed the sentinel), open-loop braked and
       e-stopped with speed sentinels, positions past i16, extremes, zero,
       short, empty. */
    dcmt_state_reply(&m, DCMT_MODE_CLOSED_SPEED, DCMT_MODE_CLOSED_SPEED, DCMT_FLAG_BRAKE2, 100, -100, 1234,
                     -1234, 60, -60, 3);
    vec_dcmt_parse_state(&m, m.data_len);
    dcmt_state_reply(&m, DCMT_MODE_CLOSED_SPEED, DCMT_MODE_OPEN_LOOP, 0, 180, 120, 90000, 0, 150,
                     BREAD_INVALID_I16, 0);
    vec_dcmt_parse_state(&m, m.data_len);
    dcmt_state_reply(&m, DCMT_MODE_OPEN_LOOP, DCMT_MODE_OPEN_LOOP,
                     DCMT_FLAG_ESTOP | DCMT_FLAG_BRAKE1 | DCMT_FLAG_BRAKE2, 255, -255, 0, 0, BREAD_INVALID_I16,
                     BREAD_INVALID_I16, 1);
    vec_dcmt_parse_state(&m, m.data_len);
    dcmt_state_reply(&m, DCMT_MODE_CLOSED_POSITION, DCMT_MODE_CLOSED_POSITION, DCMT_FLAG_FAULT, 0, 0, 100000,
                     -16777216, 0, 0, 0);
    vec_dcmt_parse_state(&m, m.data_len);
    dcmt_state_reply(&m, DCMT_MODE_CLOSED_POSITION, DCMT_MODE_OPEN_LOOP, 0xFF, INT16_MIN, INT16_MAX, INT32_MIN,
                     INT32_MAX, -1, 1, 255);
    vec_dcmt_parse_state(&m, m.data_len);
    dcmt_state_reply(&m, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    vec_dcmt_parse_state(&m, m.data_len);
    /* Every u8 field above 0x7F and distinct, and each i32 with four distinct
       bytes: catches i8 reads, swaps and byte order. */
    dcmt_state_reply(&m, 0x80, 0x84, 0x81, 1, 2, 0x01020304, -0x05060708, 7, 8, 0x83);
    vec_dcmt_parse_state(&m, m.data_len);
    vec_dcmt_parse_state(&m, (uint8_t)(m.data_len - 1));
    vec_dcmt_parse_state(&m, 0);
    /* One byte short (19, the module major 4 length) and one trailing byte:
       dcmt_parse_state_payload() requires the exact length and rejects both. */
    dcmt_state_reply(&m, DCMT_MODE_CLOSED_SPEED, DCMT_MODE_CLOSED_SPEED, DCMT_FLAG_BRAKE2, 100, -100, 1234,
                     -1234, 60, -60, 3);
    vec_dcmt_parse_state(&m, (uint8_t)(m.data_len - 1));
    dcmt_state_reply(&m, DCMT_MODE_CLOSED_SPEED, DCMT_MODE_CLOSED_SPEED, DCMT_FLAG_BRAKE2, 100, -100, 1234,
                     -1234, 60, -60, 3);
    crumbs_msg_add_u8(&m, 0xAA);
    vec_dcmt_parse_state(&m, m.data_len);

    /* DCMT GET_SETPOINTS: position targets in range, past i16, the i32
       extremes (a setpoint the firmware moved to the encoder), distinct
       bytes, zero, short, empty, one trailing byte. */
    dcmt_setpoints_reply(&m, 1234, -1234, 300, -300);
    vec_dcmt_parse_setpoints(&m, m.data_len);
    dcmt_setpoints_reply(&m, DCMT_POSITION_TARGET_MAX, -DCMT_POSITION_TARGET_MAX, DCMT_SPEED_TARGET_MAX,
                         -DCMT_SPEED_TARGET_MAX);
    vec_dcmt_parse_setpoints(&m, m.data_len);
    dcmt_setpoints_reply(&m, INT32_MIN, INT32_MAX, INT16_MIN, INT16_MAX);
    vec_dcmt_parse_setpoints(&m, m.data_len);
    dcmt_setpoints_reply(&m, 0x01020304, -0x05060708, 0x0102, -0x0304);
    vec_dcmt_parse_setpoints(&m, m.data_len);
    dcmt_setpoints_reply(&m, 0, 0, 0, 0);
    vec_dcmt_parse_setpoints(&m, m.data_len);
    vec_dcmt_parse_setpoints(&m, (uint8_t)(m.data_len - 1));
    vec_dcmt_parse_setpoints(&m, 0);
    dcmt_setpoints_reply(&m, 1234, -1234, 300, -300);
    crumbs_msg_add_u8(&m, 0xAA);
    vec_dcmt_parse_setpoints(&m, m.data_len);

    /* DCMT GET_INPUTS: port 1 analog (the turbidity board, about 4.1 V and
       4.8 V at 10 bits), all four pins, none built, extremes, short, empty. */
    dcmt_inputs_reply(&m, DCMT_INPUT_VALID_P1A | DCMT_INPUT_VALID_P1B, 10, 840, 983, 0, 0);
    vec_dcmt_parse_inputs(&m, m.data_len);
    dcmt_inputs_reply(&m, DCMT_INPUT_VALID_P1A | DCMT_INPUT_VALID_P1B | DCMT_INPUT_VALID_P2A |
                              DCMT_INPUT_VALID_P2B,
                      10, 1023, 0, 512, 1);
    vec_dcmt_parse_inputs(&m, m.data_len);
    dcmt_inputs_reply(&m, 0, 10, 0, 0, 0, 0);
    vec_dcmt_parse_inputs(&m, m.data_len);
    dcmt_inputs_reply(&m, 0xFF, 0xFF, UINT16_MAX, 0, UINT16_MAX, 0);
    vec_dcmt_parse_inputs(&m, m.data_len);
    /* Both u8 fields above 0x7F and every field distinct, each u16 with a
       high and a low byte: catches i8/i16 reads, swaps and byte order. */
    dcmt_inputs_reply(&m, 0x81, 0x82, 0x0102, 0x0304, 0x8506, 0x0708);
    vec_dcmt_parse_inputs(&m, m.data_len);
    vec_dcmt_parse_inputs(&m, (uint8_t)(m.data_len - 1));
    vec_dcmt_parse_inputs(&m, 0);
    /* One trailing byte: dcmt_parse_inputs_payload() requires the exact length and rejects it. */
    dcmt_inputs_reply(&m, DCMT_INPUT_VALID_P2A, 10, 0, 0, 700, 0);
    crumbs_msg_add_u8(&m, 0xAA);
    vec_dcmt_parse_inputs(&m, m.data_len);

    /* GET_CAPS: replies built by the header's own builder. */
    if (bread_caps_build_reply(&m, RLHT_TYPE_ID, RLHT_CAP_LEVEL_3,
                               RLHT_CAP_BASELINE_FLAGS | RLHT_CAP_CMD_WATCHDOG) != 0)
        die("caps build");
    vec_bread_caps_parse("RLHT_TYPE_ID", &m, m.data_len);
    if (bread_caps_build_reply(&m, DCMT_TYPE_ID, DCMT_CAP_LEVEL_1, DCMT_CAP_BASELINE_FLAGS) != 0)
        die("caps build");
    vec_bread_caps_parse("DCMT_TYPE_ID", &m, m.data_len);
    if (bread_caps_build_reply(&m, DCMT_TYPE_ID, 255, 0xFFFFFFFFu) != 0)
        die("caps build");
    vec_bread_caps_parse("DCMT_TYPE_ID", &m, m.data_len);
    /* bread_caps_build_reply() hard-codes the schema, so a schema above 0x7F
       (and a level distinct from it) is laid out by hand: catches an i8 read
       of either byte and a schema/level swap. */
    crumbs_msg_init(&m, RLHT_TYPE_ID, BREAD_OP_GET_CAPS);
    crumbs_msg_add_u8(&m, 0x80);
    crumbs_msg_add_u8(&m, 0x81);
    crumbs_msg_add_u32(&m, 0x80000001u);
    vec_bread_caps_parse("RLHT_TYPE_ID", &m, m.data_len);
    if (bread_caps_build_reply(&m, RLHT_TYPE_ID, 0, 0) != 0)
        die("caps build");
    vec_bread_caps_parse("RLHT_TYPE_ID", &m, m.data_len);
    vec_bread_caps_parse("RLHT_TYPE_ID", &m, (uint8_t)(m.data_len - 1));
    vec_bread_caps_parse("RLHT_TYPE_ID", &m, 0);
    /* One trailing byte: bread_caps_parse_payload() reads a fixed prefix and accepts it. */
    if (bread_caps_build_reply(&m, DCMT_TYPE_ID, DCMT_CAP_LEVEL_3,
                               DCMT_CAP_BASELINE_FLAGS | DCMT_CAP_CMD_WATCHDOG) != 0)
        die("caps build");
    crumbs_msg_add_u8(&m, 0xAA);
    vec_bread_caps_parse("DCMT_TYPE_ID", &m, m.data_len);

    /* GET_WATCHDOG: replies built by the header's own builder. */
    if (bread_watchdog_build_reply(&m, DCMT_TYPE_ID, 1, 5000, 1, 3) != 0)
        die("watchdog build");
    vec_bread_watchdog_parse("DCMT_TYPE_ID", &m, m.data_len);
    if (bread_watchdog_build_reply(&m, RLHT_TYPE_ID, 0, 0, 0, 0) != 0)
        die("watchdog build");
    vec_bread_watchdog_parse("RLHT_TYPE_ID", &m, m.data_len);
    if (bread_watchdog_build_reply(&m, RLHT_TYPE_ID, 1, UINT16_MAX, 1, 255) != 0)
        die("watchdog build");
    vec_bread_watchdog_parse("RLHT_TYPE_ID", &m, m.data_len);
    /* armed != tripped in both orders, and both above 0x7F once: catches an
       armed/tripped swap and an i8 read of either byte. */
    if (bread_watchdog_build_reply(&m, DCMT_TYPE_ID, 1, 5000, 0, 2) != 0)
        die("watchdog build");
    vec_bread_watchdog_parse("DCMT_TYPE_ID", &m, m.data_len);
    if (bread_watchdog_build_reply(&m, DCMT_TYPE_ID, 0, 0, 1, 7) != 0)
        die("watchdog build");
    vec_bread_watchdog_parse("DCMT_TYPE_ID", &m, m.data_len);
    if (bread_watchdog_build_reply(&m, RLHT_TYPE_ID, 0x80, 1234, 0x81, 0x82) != 0)
        die("watchdog build");
    vec_bread_watchdog_parse("RLHT_TYPE_ID", &m, m.data_len);
    vec_bread_watchdog_parse("RLHT_TYPE_ID", &m, (uint8_t)(m.data_len - 1));
    vec_bread_watchdog_parse("RLHT_TYPE_ID", &m, 0);
    /* One trailing byte: bread_watchdog_parse_payload() requires the exact length and rejects it. */
    if (bread_watchdog_build_reply(&m, DCMT_TYPE_ID, 1, 5000, 0, 0) != 0)
        die("watchdog build");
    crumbs_msg_add_u8(&m, 0xAA);
    vec_bread_watchdog_parse("DCMT_TYPE_ID", &m, m.data_len);

    /* GET_FAULTS: replies built by the header's own builder: none, each
       family's bits, a value above 0x7F, all bits, empty, and one trailing
       byte, which bread_faults_parse_payload() ignores. */
    if (bread_faults_build_reply(&m, DCMT_TYPE_ID, 0) != 0)
        die("faults build");
    vec_bread_faults_parse("DCMT_TYPE_ID", &m, m.data_len);
    if (bread_faults_build_reply(&m, DCMT_TYPE_ID, DCMT_FAULT_M1_STALL | DCMT_FAULT_M2_STALL) != 0)
        die("faults build");
    vec_bread_faults_parse("DCMT_TYPE_ID", &m, m.data_len);
    if (bread_faults_build_reply(&m, RLHT_TYPE_ID, RLHT_FAULT_H1_OVERTEMP | RLHT_FAULT_H2_SENSOR) != 0)
        die("faults build");
    vec_bread_faults_parse("RLHT_TYPE_ID", &m, m.data_len);
    if (bread_faults_build_reply(&m, RLHT_TYPE_ID, 0x80) != 0)
        die("faults build");
    vec_bread_faults_parse("RLHT_TYPE_ID", &m, m.data_len);
    if (bread_faults_build_reply(&m, RLHT_TYPE_ID, 0xFF) != 0)
        die("faults build");
    vec_bread_faults_parse("RLHT_TYPE_ID", &m, m.data_len);
    vec_bread_faults_parse("RLHT_TYPE_ID", &m, 0);
    if (bread_faults_build_reply(&m, DCMT_TYPE_ID, DCMT_FAULT_M2_STALL) != 0)
        die("faults build");
    crumbs_msg_add_u8(&m, 0xAA);
    vec_bread_faults_parse("DCMT_TYPE_ID", &m, m.data_len);

    /* Version: 1400 (CRUMBS 0.14.0, written as a literal so the file does not
       change with the CRUMBS build) and the minimum (1200), module 1.0.0,
       distinct major/minor/patch, and extremes. */
    version_reply(&m, RLHT_TYPE_ID, 1400,
                  RLHT_MODULE_VER_MAJOR, RLHT_MODULE_VER_MINOR, RLHT_MODULE_VER_PATCH);
    vec_bread_parse_version("RLHT_TYPE_ID", &m, m.data_len);
    version_reply(&m, RLHT_TYPE_ID, 1400, 1, 2, 3);
    vec_bread_parse_version("RLHT_TYPE_ID", &m, m.data_len);
    version_reply(&m, DCMT_TYPE_ID, 0x8001, 0x80, 0x81, 0x82);
    vec_bread_parse_version("DCMT_TYPE_ID", &m, m.data_len);
    version_reply(&m, DCMT_TYPE_ID, BREAD_MIN_CRUMBS_VERSION,
                  DCMT_MODULE_VER_MAJOR, DCMT_MODULE_VER_MINOR, DCMT_MODULE_VER_PATCH);
    vec_bread_parse_version("DCMT_TYPE_ID", &m, m.data_len);
    version_reply(&m, DCMT_TYPE_ID, UINT16_MAX, 255, 255, 255);
    vec_bread_parse_version("DCMT_TYPE_ID", &m, m.data_len);
    version_reply(&m, RLHT_TYPE_ID, 0, 0, 0, 0);
    vec_bread_parse_version("RLHT_TYPE_ID", &m, m.data_len);
    vec_bread_parse_version("RLHT_TYPE_ID", &m, (uint8_t)(m.data_len - 1));
    vec_bread_parse_version("RLHT_TYPE_ID", &m, 0);
    /* One trailing byte: bread_parse_version() reads a fixed prefix and accepts it. */
    version_reply(&m, DCMT_TYPE_ID, 1400,
                  DCMT_MODULE_VER_MAJOR, DCMT_MODULE_VER_MINOR, DCMT_MODULE_VER_PATCH);
    crumbs_msg_add_u8(&m, 0xAA);
    vec_bread_parse_version("DCMT_TYPE_ID", &m, m.data_len);

    array_end(1);
}

/* ---------------------------------------------------------------------------
 * main
 * ------------------------------------------------------------------------- */

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        fprintf(stderr, "usage: %s <output.json | ->\n", argv[0]);
        return 2;
    }

    crumbs_init(&g_ctx, CRUMBS_ROLE_CONTROLLER, 0);
    g_dev.ctx = &g_ctx;
    g_dev.addr = 0x08;
    g_dev.write_fn = capture_write;
    g_dev.read_fn = NULL;
    g_dev.delay_fn = NULL;
    g_dev.io = &g_capture;

    if (strcmp(argv[1], "-") == 0)
        g_out = stdout;
    else
        g_out = fopen(argv[1], "wb");
    if (!g_out)
    {
        perror(argv[1]);
        return 1;
    }

    fprintf(g_out, "{\n");
    fprintf(g_out, "  \"schema\": 1,\n");
    fprintf(g_out, "  \"generator\": \"tests/golden_vectors/gen_vectors.c\",\n");
    emit_constants();
    emit_encode_vectors();
    emit_parse_vectors();
    fprintf(g_out, "}\n");

    if (g_out != stdout && fclose(g_out) != 0)
    {
        perror(argv[1]);
        return 1;
    }
    return 0;
}
