/* Every DCMT payload round-trips through the family's own codec: each SET
 * goes out through its controller wrapper, is decoded off the fake bus,
 * compared with the bytes the layout comment states and unpacked with the
 * unpack the Slice uses; the GET_STATE reply is packed with the pack the
 * Slice uses, served on the bus and read back through dcmt_get_state(), and
 * the GET_INPUTS reply likewise through dcmt_get_inputs(). */
#include <bread/dcmt_ops.h>

#include "fake_bus.h"

static void test_set_open_loop(void)
{
    /* [m1_pwm:i16 LE][m2_pwm:i16 LE] */
    static const uint8_t wire[] = {0x00, 0xFF, 0x01, 0xFF};
    dcmt_set_open_loop_t rx = {0};

    fake_bus_bind();
    CHECK(dcmt_send_set_open_loop(&g_dev, -256, -255) == 0, "send set_open_loop");
    CHECK(fake_bus_sent(DCMT_TYPE_ID, DCMT_OP_SET_OPEN_LOOP, wire, dcmt_set_open_loop_wire_size),
          "set_open_loop bytes");
    CHECK(dcmt_set_open_loop_unpack(g_bus.last_write.data, g_bus.last_write.data_len, &rx) == 0,
          "unpack set_open_loop");
    CHECK(rx.m1_pwm == -256, "m1_pwm");
    CHECK(rx.m2_pwm == -255, "m2_pwm");
}

static void test_set_brake(void)
{
    static const uint8_t wire[] = {1, 0};
    dcmt_set_brake_t rx = {0};

    fake_bus_bind();
    CHECK(dcmt_send_set_brake(&g_dev, 1, 0) == 0, "send set_brake");
    CHECK(fake_bus_sent(DCMT_TYPE_ID, DCMT_OP_SET_BRAKE, wire, dcmt_set_brake_wire_size), "set_brake bytes");
    CHECK(dcmt_set_brake_unpack(g_bus.last_write.data, g_bus.last_write.data_len, &rx) == 0, "unpack set_brake");
    CHECK(rx.m1_brake == 1 && rx.m2_brake == 0, "m1_brake, m2_brake");
}

static void test_set_mode(void)
{
    static const uint8_t wire[] = {DCMT_MODE_CLOSED_SPEED, DCMT_MODE_OPEN_LOOP};
    dcmt_set_mode_t rx = {0};

    fake_bus_bind();
    CHECK(dcmt_send_set_mode(&g_dev, DCMT_MODE_CLOSED_SPEED, DCMT_MODE_OPEN_LOOP) == 0, "send set_mode");
    CHECK(fake_bus_sent(DCMT_TYPE_ID, DCMT_OP_SET_MODE, wire, dcmt_set_mode_wire_size), "set_mode bytes");
    CHECK(dcmt_set_mode_wire_size == DCMT_SET_MODE_PAYLOAD_LEN, "set_mode is 2 bytes");
    CHECK(dcmt_parse_set_mode_payload(g_bus.last_write.data, g_bus.last_write.data_len, &rx) == 0,
          "parse set_mode");
    CHECK(rx.mode1 == DCMT_MODE_CLOSED_SPEED && rx.mode2 == DCMT_MODE_OPEN_LOOP, "mode1, mode2");
    rx.mode1 = 0x55;
    CHECK(dcmt_parse_set_mode_payload(wire, 1, &rx) == -1 && rx.mode1 == 0x55,
          "the major-4 1-byte form is refused and out is untouched");
    CHECK(dcmt_parse_set_mode_payload(wire, 3, &rx) == -1, "3 bytes are refused");
    CHECK(dcmt_parse_set_mode_payload(NULL, 2, &rx) == -1, "NULL payload is refused");
}

static void test_set_setpoint(void)
{
    /* [loop:u8][target1:i32 LE][target2:i32 LE]: a target past i16 with four
       distinct bytes, and -2. */
    static const uint8_t wire[] = {DCMT_PID_LOOP_POSITION, 0x04, 0x03, 0x02, 0x01, 0xFE, 0xFF, 0xFF, 0xFF};
    dcmt_set_setpoint_t rx = {0};

    fake_bus_bind();
    CHECK(dcmt_send_set_setpoint(&g_dev, DCMT_PID_LOOP_POSITION, 0x01020304, -2) == 0, "send set_setpoint");
    CHECK(dcmt_set_setpoint_wire_size == DCMT_SET_SETPOINT_PAYLOAD_LEN, "wire size is the payload length");
    CHECK(fake_bus_sent(DCMT_TYPE_ID, DCMT_OP_SET_SETPOINT, wire, dcmt_set_setpoint_wire_size),
          "set_setpoint bytes");
    CHECK(dcmt_parse_set_setpoint_payload(g_bus.last_write.data, g_bus.last_write.data_len, &rx) == 0,
          "parse set_setpoint");
    CHECK(rx.loop == DCMT_PID_LOOP_POSITION, "loop");
    CHECK(rx.target1 == 0x01020304, "target1");
    CHECK(rx.target2 == -2, "target2");
}

static void test_set_setpoint_length_rule(void)
{
    uint8_t buf[DCMT_SET_SETPOINT_PAYLOAD_LEN + 1];
    dcmt_set_setpoint_t rx;

    memset(buf, 0x11, sizeof buf);
    memset(&rx, 0x5A, sizeof rx);
    CHECK(dcmt_parse_set_setpoint_payload(buf, 4, &rx) == -1, "the major-3 4-byte form is refused");
    CHECK(dcmt_parse_set_setpoint_payload(buf, 5, &rx) == -1, "the major-3 5-byte form is refused");
    CHECK(dcmt_parse_set_setpoint_payload(buf, DCMT_SET_SETPOINT_PAYLOAD_LEN + 1, &rx) == -1,
          "a trailing byte is refused (exact-length rule)");
    CHECK(rx.loop == 0x5A, "a refused payload leaves out untouched");
    CHECK(dcmt_parse_set_setpoint_payload(buf, DCMT_SET_SETPOINT_PAYLOAD_LEN, &rx) == 0, "exact length is accepted");
    CHECK(rx.target2 == 0x11111111, "target2 is the last four bytes");
    CHECK(dcmt_parse_set_setpoint_payload(NULL, DCMT_SET_SETPOINT_PAYLOAD_LEN, &rx) == -1, "NULL payload is refused");
    CHECK(dcmt_parse_set_setpoint_payload(buf, DCMT_SET_SETPOINT_PAYLOAD_LEN, NULL) == -1, "NULL out is refused");
}

static void test_set_pid(void)
{
    /* [loop:u8][kp1][ki1][kd1][kp2][ki2][kd2], each gain u16 LE x1000:
       DCMT's defaults 0.15 / 0.01 / 0.01, then 65.535, 0 and 0.256. */
    static const uint8_t wire[] = {
        DCMT_PID_LOOP_SPEED,
        0x96, 0x00, /* kp1 = 150 */
        0x0A, 0x00, /* ki1 = 10 */
        0x0B, 0x00, /* kd1 = 11 */
        0xFF, 0xFF, /* kp2 = 65535 */
        0x00, 0x00, /* ki2 = 0 */
        0x00, 0x01, /* kd2 = 256 */
    };
    dcmt_set_pid_t rx;

    fake_bus_bind();
    CHECK(dcmt_send_set_pid(&g_dev, DCMT_PID_LOOP_SPEED, 150, 10, 11, 65535, 0, 256) == 0, "send set_pid");
    CHECK(sizeof wire == DCMT_SET_PID_PAYLOAD_LEN, "the layout comment states DCMT_SET_PID_PAYLOAD_LEN bytes");
    CHECK(fake_bus_sent(DCMT_TYPE_ID, DCMT_OP_SET_PID, wire, sizeof wire), "set_pid bytes");
    memset(&rx, 0, sizeof rx);
    CHECK(dcmt_parse_set_pid_payload(g_bus.last_write.data, g_bus.last_write.data_len, &rx) == 0,
          "parse set_pid");
    CHECK(rx.loop == DCMT_PID_LOOP_SPEED, "loop");
    CHECK(rx.kp1_x1000 == 150 && rx.ki1_x1000 == 10 && rx.kd1_x1000 == 11, "motor 1 gains");
    CHECK(rx.kp2_x1000 == 65535u && rx.ki2_x1000 == 0 && rx.kd2_x1000 == 256, "motor 2 gains");

    fake_bus_bind();
    CHECK(dcmt_send_set_pid(&g_dev, DCMT_PID_LOOP_POSITION, 1, 2, 3, 4, 5, 6) == 0, "send set_pid, position");
    CHECK(g_bus.last_write.data_len == DCMT_SET_PID_PAYLOAD_LEN &&
              g_bus.last_write.data[0] == DCMT_PID_LOOP_POSITION,
          "position loop selector is the first byte");
}

/* Firmware rejects a SET_PID payload of any other length: a short one,
   such as the 0.6.0 six-byte layout, and one with a trailing byte. */
static void test_set_pid_length_rule(void)
{
    uint8_t buf[DCMT_SET_PID_PAYLOAD_LEN + 1];
    dcmt_set_pid_t rx;

    memset(buf, 0x01, sizeof buf);
    memset(&rx, 0x5A, sizeof rx);
    CHECK(dcmt_parse_set_pid_payload(buf, 0, &rx) == -1, "empty is refused");
    CHECK(dcmt_parse_set_pid_payload(buf, 6, &rx) == -1, "the 0.6.0 6-byte layout is refused");
    CHECK(dcmt_parse_set_pid_payload(buf, DCMT_SET_PID_PAYLOAD_LEN - 1, &rx) == -1, "one byte short is refused");
    CHECK(dcmt_parse_set_pid_payload(buf, DCMT_SET_PID_PAYLOAD_LEN + 1, &rx) == -1,
          "a trailing byte is refused (exact-length rule)");
    CHECK(rx.loop == 0x5A, "a refused payload leaves out untouched");
    CHECK(dcmt_parse_set_pid_payload(buf, DCMT_SET_PID_PAYLOAD_LEN, &rx) == 0, "exact length is accepted");
    CHECK(rx.loop == 0x01 && rx.kp1_x1000 == 0x0101, "exact length parses");
    CHECK(dcmt_parse_set_pid_payload(NULL, DCMT_SET_PID_PAYLOAD_LEN, &rx) == -1, "NULL payload is refused");
    CHECK(dcmt_parse_set_pid_payload(buf, DCMT_SET_PID_PAYLOAD_LEN, NULL) == -1, "NULL out is refused");
}

static void test_set_speed_ff(void)
{
    /* [static1:u8][rpm_per_pwm1:u16 LE][trim1:u8][static2:u8][rpm_per_pwm2:u16 LE][trim2:u8]:
       every field distinct, the u8s above 0x7F, each u16 with a distinct
       high and low byte, so a swapped, shifted or byte-reversed field cannot
       pass. */
    static const uint8_t wire[] = {
        0x81,       /* static1 = 129 */
        0x03, 0x02, /* rpm_per_pwm1 = 0x0203 */
        0x84,       /* trim1 = 132 */
        0x85,       /* static2 = 133 */
        0x07, 0x06, /* rpm_per_pwm2 = 0x0607 */
        DCMT_SPEED_FF_TRIM_UNBOUNDED, /* trim2 */
    };
    dcmt_set_speed_ff_t rx;

    fake_bus_bind();
    CHECK(dcmt_send_set_speed_ff(&g_dev, 0x81, 0x0203, 0x84, 0x85, 0x0607, DCMT_SPEED_FF_TRIM_UNBOUNDED) == 0,
          "send set_speed_ff");
    CHECK(sizeof wire == DCMT_SET_SPEED_FF_PAYLOAD_LEN,
          "the layout comment states DCMT_SET_SPEED_FF_PAYLOAD_LEN bytes");
    CHECK(fake_bus_sent(DCMT_TYPE_ID, DCMT_OP_SET_SPEED_FF, wire, sizeof wire), "set_speed_ff bytes");
    memset(&rx, 0, sizeof rx);
    CHECK(dcmt_parse_set_speed_ff_payload(g_bus.last_write.data, g_bus.last_write.data_len, &rx) == 0,
          "parse set_speed_ff");
    CHECK(rx.static1 == 0x81 && rx.rpm_per_pwm1_x1000 == 0x0203 && rx.trim1 == 0x84, "motor 1 feedforward");
    CHECK(rx.static2 == 0x85 && rx.rpm_per_pwm2_x1000 == 0x0607 && rx.trim2 == DCMT_SPEED_FF_TRIM_UNBOUNDED,
          "motor 2 feedforward");
}

/* DCMT_SET_SPEED_FF_OFF_* name the same bytes the field list packs. */
static void test_set_speed_ff_offsets(void)
{
    dcmt_set_speed_ff_t tx;
    crumbs_message_t m;
    uint8_t u8v = 0;
    uint16_t u16v = 0;

    tx.static1 = 0x81;
    tx.rpm_per_pwm1_x1000 = 0x0203;
    tx.trim1 = 0x84;
    tx.static2 = 0x85;
    tx.rpm_per_pwm2_x1000 = 0x0607;
    tx.trim2 = 0x88;
    crumbs_msg_init(&m, DCMT_TYPE_ID, DCMT_OP_SET_SPEED_FF);
    CHECK(dcmt_set_speed_ff_pack(&m, &tx) == 0, "pack set_speed_ff");
    CHECK(crumbs_msg_read_u8(m.data, m.data_len, DCMT_SET_SPEED_FF_OFF_STATIC1, &u8v) == 0 && u8v == tx.static1,
          "OFF_STATIC1");
    CHECK(crumbs_msg_read_u16(m.data, m.data_len, DCMT_SET_SPEED_FF_OFF_RPM_PER_PWM1, &u16v) == 0 &&
              u16v == tx.rpm_per_pwm1_x1000,
          "OFF_RPM_PER_PWM1");
    CHECK(crumbs_msg_read_u8(m.data, m.data_len, DCMT_SET_SPEED_FF_OFF_TRIM1, &u8v) == 0 && u8v == tx.trim1,
          "OFF_TRIM1");
    CHECK(crumbs_msg_read_u8(m.data, m.data_len, DCMT_SET_SPEED_FF_OFF_STATIC2, &u8v) == 0 && u8v == tx.static2,
          "OFF_STATIC2");
    CHECK(crumbs_msg_read_u16(m.data, m.data_len, DCMT_SET_SPEED_FF_OFF_RPM_PER_PWM2, &u16v) == 0 &&
              u16v == tx.rpm_per_pwm2_x1000,
          "OFF_RPM_PER_PWM2");
    CHECK(crumbs_msg_read_u8(m.data, m.data_len, DCMT_SET_SPEED_FF_OFF_TRIM2, &u8v) == 0 && u8v == tx.trim2,
          "OFF_TRIM2");
    CHECK(m.data_len == DCMT_SET_SPEED_FF_PAYLOAD_LEN, "PAYLOAD_LEN");
}

/* Firmware refuses a SET_SPEED_FF payload of any other length with
   BREAD_REFUSE_MALFORMED and stores nothing. */
static void test_set_speed_ff_length_rule(void)
{
    uint8_t buf[DCMT_SET_SPEED_FF_PAYLOAD_LEN + 1];
    dcmt_set_speed_ff_t rx;

    memset(buf, 0x11, sizeof buf);
    memset(&rx, 0x5A, sizeof rx);
    CHECK(dcmt_parse_set_speed_ff_payload(buf, 0, &rx) == -1, "set_speed_ff: empty is refused");
    CHECK(dcmt_parse_set_speed_ff_payload(buf, 4, &rx) == -1, "set_speed_ff: one motor's 4 bytes are refused");
    CHECK(dcmt_parse_set_speed_ff_payload(buf, DCMT_SET_SPEED_FF_PAYLOAD_LEN - 1, &rx) == -1,
          "set_speed_ff: one byte short is refused");
    CHECK(dcmt_parse_set_speed_ff_payload(buf, DCMT_SET_SPEED_FF_PAYLOAD_LEN + 1, &rx) == -1,
          "set_speed_ff: a trailing byte is refused (exact-length rule)");
    CHECK(rx.static1 == 0x5A && rx.trim2 == 0x5A, "set_speed_ff: a refused payload leaves out untouched");
    CHECK(dcmt_parse_set_speed_ff_payload(buf, DCMT_SET_SPEED_FF_PAYLOAD_LEN, &rx) == 0,
          "set_speed_ff: exact length is accepted");
    CHECK(rx.static1 == 0x11 && rx.rpm_per_pwm2_x1000 == 0x1111 && rx.trim2 == 0x11,
          "set_speed_ff: exact length parses");
    CHECK(dcmt_parse_set_speed_ff_payload(NULL, DCMT_SET_SPEED_FF_PAYLOAD_LEN, &rx) == -1,
          "set_speed_ff: NULL payload is refused");
    CHECK(dcmt_parse_set_speed_ff_payload(buf, DCMT_SET_SPEED_FF_PAYLOAD_LEN, NULL) == -1,
          "set_speed_ff: NULL out is refused");
}

/* A state with every field distinct, so a swapped or shifted field cannot
   pass; every signed field negative, so an unsigned member cannot either;
   and each position past i16 with four distinct bytes, so an i16 member or a
   byte-order slip cannot. */
static dcmt_state_t distinct_state(void)
{
    dcmt_state_t s;
    s.mode1 = DCMT_MODE_CLOSED_SPEED;
    s.mode2 = DCMT_MODE_CLOSED_POSITION;
    s.flags = DCMT_FLAG_ESTOP | DCMT_FLAG_BRAKE2;
    s.m1_pwm = -200;
    s.m2_pwm = -201;
    s.pos1 = -0x01020304;
    s.pos2 = -0x00405060;
    s.spd1 = -300;
    s.spd2 = -301;
    s.estop_count = 0x83;
    return s;
}

static void test_clear_watchdog_trip(void)
{
    /* [type_id][opcode][data_len = 0][crc8]: no payload at all. */
    static const uint8_t header[] = {0x02, 0x7C, 0x00};
    static const uint8_t empty[1] = {0};

    fake_bus_bind();
    CHECK(dcmt_send_clear_watchdog_trip(&g_dev) == 0, "send clear_watchdog_trip");
    CHECK(g_bus.writes == 1, "one frame written");
    CHECK(fake_bus_sent(DCMT_TYPE_ID, BREAD_OP_CLEAR_WATCHDOG_TRIP, empty, 0), "clear_watchdog_trip decodes");
    CHECK(g_bus.last_frame_len == sizeof header + 1 && memcmp(g_bus.last_frame, header, sizeof header) == 0,
          "clear_watchdog_trip frame bytes");
    CHECK(dcmt_send_clear_watchdog_trip(NULL) == -1, "NULL device is refused");
}

/* A version reply too short for the parser fails with -1 and leaves *out as
 * it was. */
static void test_get_version_short_reply(void)
{
    dcmt_version_result_t ver, before;
    crumbs_message_t reply;

    fake_bus_bind();
    memset(&ver, 0x5A, sizeof ver);
    before = ver;
    crumbs_msg_init(&reply, DCMT_TYPE_ID, 0x00);
    crumbs_msg_add_u8(&reply, 0x40);
    crumbs_msg_add_u8(&reply, 0x06);
    fake_bus_serve(&reply);
    CHECK(dcmt_get_version(&g_dev, &ver) == -1, "a two-byte version reply is refused");
    CHECK(memcmp(&ver, &before, sizeof ver) == 0, "out is untouched");
}

/* Serve a frame of this type and opcode, empty, and require the getter to
 * report it as a mismatch, or not: the identity check runs before any parse,
 * so an empty reply of the right identity fails the parse instead. */
#define CHECK_GET_MISMATCH(call, type, op, what)                               \
    do                                                                         \
    {                                                                          \
        crumbs_message_t m_;                                                   \
        crumbs_msg_init(&m_, (type), (op));                                    \
        fake_bus_serve(&m_);                                                   \
        CHECK((call) == CRUMBS_RX_REPLY_MISMATCH, what);                       \
    } while (0)

#define CHECK_GET_IDENTITY_MATCHES(call, type, op, what)                       \
    do                                                                         \
    {                                                                          \
        crumbs_message_t m_;                                                   \
        crumbs_msg_init(&m_, (type), (op));                                    \
        fake_bus_serve(&m_);                                                   \
        CHECK((call) != CRUMBS_RX_REPLY_MISMATCH, what);                       \
    } while (0)

/* Every getter: its own type and opcode is not a mismatch; its own opcode
 * under another type, and another opcode under its own type, are. */
static void test_every_getter_checks_reply_identity(void)
{
    dcmt_state_result_t r0;
    dcmt_setpoints_result_t r1;
    dcmt_inputs_result_t r2;
    dcmt_version_result_t r3;
    dcmt_caps_result_t r4;
    bread_watchdog_result_t r5;
    bread_faults_result_t r6;

    fake_bus_bind();
    CHECK_GET_IDENTITY_MATCHES(dcmt_get_state(&g_dev, &r0), DCMT_TYPE_ID, DCMT_OP_GET_STATE, "dcmt_get_state: its own identity");
    CHECK_GET_MISMATCH(dcmt_get_state(&g_dev, &r0), 0x42, DCMT_OP_GET_STATE, "dcmt_get_state: another type");
    CHECK_GET_MISMATCH(dcmt_get_state(&g_dev, &r0), DCMT_TYPE_ID, (DCMT_OP_GET_STATE) ^ 0x01, "dcmt_get_state: another opcode");
    CHECK_GET_IDENTITY_MATCHES(dcmt_get_setpoints(&g_dev, &r1), DCMT_TYPE_ID, DCMT_OP_GET_SETPOINTS, "dcmt_get_setpoints: its own identity");
    CHECK_GET_MISMATCH(dcmt_get_setpoints(&g_dev, &r1), 0x42, DCMT_OP_GET_SETPOINTS, "dcmt_get_setpoints: another type");
    CHECK_GET_MISMATCH(dcmt_get_setpoints(&g_dev, &r1), DCMT_TYPE_ID, (DCMT_OP_GET_SETPOINTS) ^ 0x01, "dcmt_get_setpoints: another opcode");
    CHECK_GET_IDENTITY_MATCHES(dcmt_get_inputs(&g_dev, &r2), DCMT_TYPE_ID, DCMT_OP_GET_INPUTS, "dcmt_get_inputs: its own identity");
    CHECK_GET_MISMATCH(dcmt_get_inputs(&g_dev, &r2), 0x42, DCMT_OP_GET_INPUTS, "dcmt_get_inputs: another type");
    CHECK_GET_MISMATCH(dcmt_get_inputs(&g_dev, &r2), DCMT_TYPE_ID, (DCMT_OP_GET_INPUTS) ^ 0x01, "dcmt_get_inputs: another opcode");
    CHECK_GET_IDENTITY_MATCHES(dcmt_get_version(&g_dev, &r3), DCMT_TYPE_ID, 0x00, "dcmt_get_version: its own identity");
    CHECK_GET_MISMATCH(dcmt_get_version(&g_dev, &r3), 0x42, 0x00, "dcmt_get_version: another type");
    CHECK_GET_MISMATCH(dcmt_get_version(&g_dev, &r3), DCMT_TYPE_ID, (0x00) ^ 0x01, "dcmt_get_version: another opcode");
    CHECK_GET_IDENTITY_MATCHES(dcmt_get_caps(&g_dev, &r4), DCMT_TYPE_ID, BREAD_OP_GET_CAPS, "dcmt_get_caps: its own identity");
    CHECK_GET_MISMATCH(dcmt_get_caps(&g_dev, &r4), 0x42, BREAD_OP_GET_CAPS, "dcmt_get_caps: another type");
    CHECK_GET_MISMATCH(dcmt_get_caps(&g_dev, &r4), DCMT_TYPE_ID, (BREAD_OP_GET_CAPS) ^ 0x01, "dcmt_get_caps: another opcode");
    CHECK_GET_IDENTITY_MATCHES(dcmt_get_watchdog(&g_dev, &r5), DCMT_TYPE_ID, BREAD_OP_GET_WATCHDOG, "dcmt_get_watchdog: its own identity");
    CHECK_GET_MISMATCH(dcmt_get_watchdog(&g_dev, &r5), 0x42, BREAD_OP_GET_WATCHDOG, "dcmt_get_watchdog: another type");
    CHECK_GET_MISMATCH(dcmt_get_watchdog(&g_dev, &r5), DCMT_TYPE_ID, (BREAD_OP_GET_WATCHDOG) ^ 0x01, "dcmt_get_watchdog: another opcode");
    CHECK_GET_IDENTITY_MATCHES(dcmt_get_faults(&g_dev, &r6), DCMT_TYPE_ID, BREAD_OP_GET_FAULTS, "dcmt_get_faults: its own identity");
    CHECK_GET_MISMATCH(dcmt_get_faults(&g_dev, &r6), 0x42, BREAD_OP_GET_FAULTS, "dcmt_get_faults: another type");
    CHECK_GET_MISMATCH(dcmt_get_faults(&g_dev, &r6), DCMT_TYPE_ID, (BREAD_OP_GET_FAULTS) ^ 0x01, "dcmt_get_faults: another opcode");
}

/* A reply of another type or opcode is reported as CRUMBS_RX_REPLY_MISMATCH,
 * through crumbs_controller_read_expect(), not parsed. */
static void test_get_reply_mismatch(void)
{
    dcmt_state_t tx;
    dcmt_state_result_t rx;
    dcmt_version_result_t ver;
    crumbs_message_t reply;

    fake_bus_bind();
    memset(&tx, 0, sizeof tx);
    crumbs_msg_init(&reply, DCMT_TYPE_ID, DCMT_OP_GET_STATE);
    CHECK(dcmt_state_pack(&reply, &tx) == 0, "pack state");
    fake_bus_serve(&reply);
    CHECK(dcmt_get_state(&g_dev, &rx) == 0, "the matching reply is read");

    reply.opcode = BREAD_OP_GET_CAPS;
    fake_bus_serve(&reply);
    CHECK(dcmt_get_state(&g_dev, &rx) == CRUMBS_RX_REPLY_MISMATCH, "another opcode is a mismatch");

    reply.opcode = DCMT_OP_GET_STATE;
    reply.type_id = 0x42;
    fake_bus_serve(&reply);
    CHECK(dcmt_get_state(&g_dev, &rx) == CRUMBS_RX_REPLY_MISMATCH, "another type is a mismatch");

    CHECK(crumbs_build_version_reply(&reply, DCMT_TYPE_ID, 1, 2, 3) == 0, "build version reply");
    fake_bus_serve(&reply);
    CHECK(dcmt_get_version(&g_dev, &ver) == 0, "the matching version reply is read");
    reply.type_id = 0x42;
    fake_bus_serve(&reply);
    CHECK(dcmt_get_version(&g_dev, &ver) == CRUMBS_RX_REPLY_MISMATCH, "another type's version reply is a mismatch");
}

static void test_get_state(void)
{
    static const uint8_t wire[20] = {
        0x02,                   /* mode1 */
        0x01,                   /* mode2 */
        0x05,                   /* flags = ESTOP | BRAKE2 */
        0x38, 0xFF,             /* m1_pwm = -200 */
        0x37, 0xFF,             /* m2_pwm = -201 */
        0xFC, 0xFC, 0xFD, 0xFE, /* pos1 = -0x01020304 */
        0xA0, 0xAF, 0xBF, 0xFF, /* pos2 = -0x00405060 */
        0xD4, 0xFE,             /* spd1 = -300 */
        0xD3, 0xFE,             /* spd2 = -301 */
        0x83,                   /* estop_count = 131 */
    };
    dcmt_state_t tx = distinct_state();
    dcmt_state_result_t rx;
    crumbs_message_t reply;

    fake_bus_bind();
    crumbs_msg_init(&reply, DCMT_TYPE_ID, DCMT_OP_GET_STATE);
    CHECK(dcmt_state_pack(&reply, &tx) == 0, "pack state");
    CHECK(reply.data_len == DCMT_STATE_FIXED_LEN && memcmp(reply.data, wire, sizeof wire) == 0,
          "state bytes, as the layout comment states");
    fake_bus_serve(&reply);

    memset(&rx, 0, sizeof rx);
    CHECK(dcmt_get_state(&g_dev, &rx) == 0, "get state");
    CHECK(g_bus.last_write.type_id == 0 && g_bus.last_write.opcode == CRUMBS_CMD_SET_REPLY &&
              g_bus.last_write.data_len == 1 && g_bus.last_write.data[0] == DCMT_OP_GET_STATE,
          "the query selected GET_STATE");
    /* Compared with literals: tx went through the same member types. */
    CHECK(rx.mode1 == DCMT_MODE_CLOSED_SPEED && rx.mode2 == DCMT_MODE_CLOSED_POSITION, "mode1, mode2");
    CHECK(rx.flags == (DCMT_FLAG_ESTOP | DCMT_FLAG_BRAKE2), "flags");
    CHECK(rx.m1_pwm == -200, "m1_pwm");
    CHECK(rx.m2_pwm == -201, "m2_pwm");
    CHECK(rx.pos1 == -0x01020304, "pos1");
    CHECK(rx.pos2 == -0x00405060, "pos2");
    CHECK(rx.spd1 == -300, "spd1");
    CHECK(rx.spd2 == -301, "spd2");
    CHECK(rx.estop_count == 0x83, "estop_count");
}

/* DCMT_STATE_OFF_* name the same bytes the field list packs. */
static void test_state_offsets(void)
{
    dcmt_state_t tx = distinct_state();
    crumbs_message_t m;
    uint8_t u8v = 0;
    int16_t i16v = 0;
    int32_t i32v = 0;

    crumbs_msg_init(&m, DCMT_TYPE_ID, DCMT_OP_GET_STATE);
    CHECK(dcmt_state_pack(&m, &tx) == 0, "pack state");
    CHECK(crumbs_msg_read_u8(m.data, m.data_len, DCMT_STATE_OFF_MODE1, &u8v) == 0 && u8v == tx.mode1, "OFF_MODE1");
    CHECK(crumbs_msg_read_u8(m.data, m.data_len, DCMT_STATE_OFF_MODE2, &u8v) == 0 && u8v == tx.mode2, "OFF_MODE2");
    CHECK(crumbs_msg_read_u8(m.data, m.data_len, DCMT_STATE_OFF_FLAGS, &u8v) == 0 && u8v == tx.flags, "OFF_FLAGS");
    CHECK(crumbs_msg_read_i16(m.data, m.data_len, DCMT_STATE_OFF_M1_PWM, &i16v) == 0 && i16v == tx.m1_pwm,
          "OFF_M1_PWM");
    CHECK(crumbs_msg_read_i16(m.data, m.data_len, DCMT_STATE_OFF_M2_PWM, &i16v) == 0 && i16v == tx.m2_pwm,
          "OFF_M2_PWM");
    CHECK(crumbs_msg_read_i32(m.data, m.data_len, DCMT_STATE_OFF_POS1, &i32v) == 0 && i32v == tx.pos1, "OFF_POS1");
    CHECK(crumbs_msg_read_i32(m.data, m.data_len, DCMT_STATE_OFF_POS2, &i32v) == 0 && i32v == tx.pos2, "OFF_POS2");
    CHECK(crumbs_msg_read_i16(m.data, m.data_len, DCMT_STATE_OFF_SPD1, &i16v) == 0 && i16v == tx.spd1, "OFF_SPD1");
    CHECK(crumbs_msg_read_i16(m.data, m.data_len, DCMT_STATE_OFF_SPD2, &i16v) == 0 && i16v == tx.spd2, "OFF_SPD2");
    CHECK(crumbs_msg_read_u8(m.data, m.data_len, DCMT_STATE_OFF_ESTOP_COUNT, &u8v) == 0 && u8v == tx.estop_count,
          "OFF_ESTOP_COUNT");
    CHECK(m.data_len == DCMT_STATE_FIXED_LEN, "FIXED_LEN");
}

static void test_state_length_rule(void)
{
    uint8_t buf[22];
    dcmt_state_result_t rx;

    memset(buf, 0x11, sizeof buf);
    CHECK(dcmt_parse_state_payload(buf, 19, &rx) == -1, "the major-4 19-byte reply is refused");
    CHECK(dcmt_parse_state_payload(buf, 20, &rx) == 0, "exact length is accepted");
    CHECK(rx.estop_count == 0x11, "estop_count is the last byte");
    CHECK(dcmt_parse_state_payload(buf, 21, &rx) == -1, "one trailing byte is refused");
    CHECK(dcmt_parse_state_payload(buf, 22, &rx) == -1, "two trailing bytes are refused (exact-length rule)");
    CHECK(dcmt_parse_state_payload(NULL, 20, &rx) == -1, "NULL payload is refused");
}

/* Every field distinct and negative; each i32 with four distinct bytes. */
static dcmt_setpoints_t distinct_setpoints(void)
{
    dcmt_setpoints_t s;
    s.pos_sp1 = -0x01020304;
    s.pos_sp2 = 0x00405060;
    s.spd_sp1 = -300;
    s.spd_sp2 = -301;
    return s;
}

static void test_get_setpoints(void)
{
    static const uint8_t wire[12] = {
        0xFC, 0xFC, 0xFD, 0xFE, /* pos_sp1 = -0x01020304 */
        0x60, 0x50, 0x40, 0x00, /* pos_sp2 = 0x00405060 */
        0xD4, 0xFE,             /* spd_sp1 = -300 */
        0xD3, 0xFE,             /* spd_sp2 = -301 */
    };
    dcmt_setpoints_t tx = distinct_setpoints();
    dcmt_setpoints_result_t rx;
    crumbs_message_t reply;

    fake_bus_bind();
    crumbs_msg_init(&reply, DCMT_TYPE_ID, DCMT_OP_GET_SETPOINTS);
    CHECK(dcmt_setpoints_pack(&reply, &tx) == 0, "pack setpoints");
    CHECK(reply.data_len == DCMT_SETPOINTS_FIXED_LEN && memcmp(reply.data, wire, sizeof wire) == 0,
          "setpoints bytes, as the layout comment states");
    fake_bus_serve(&reply);

    memset(&rx, 0, sizeof rx);
    CHECK(dcmt_get_setpoints(&g_dev, &rx) == 0, "get setpoints");
    CHECK(g_bus.last_write.type_id == 0 && g_bus.last_write.opcode == CRUMBS_CMD_SET_REPLY &&
              g_bus.last_write.data_len == 1 && g_bus.last_write.data[0] == DCMT_OP_GET_SETPOINTS,
          "the query selected GET_SETPOINTS");
    CHECK(rx.pos_sp1 == -0x01020304, "pos_sp1");
    CHECK(rx.pos_sp2 == 0x00405060, "pos_sp2");
    CHECK(rx.spd_sp1 == -300, "spd_sp1");
    CHECK(rx.spd_sp2 == -301, "spd_sp2");

    /* A reply carrying another opcode is not taken for GET_SETPOINTS. */
    fake_bus_bind();
    crumbs_msg_init(&reply, DCMT_TYPE_ID, DCMT_OP_GET_STATE);
    CHECK(dcmt_setpoints_pack(&reply, &tx) == 0, "pack setpoints under GET_STATE");
    fake_bus_serve(&reply);
    CHECK(dcmt_get_setpoints(&g_dev, &rx) == CRUMBS_RX_REPLY_MISMATCH, "a reply with the wrong opcode is refused");
}

/* DCMT_SETPOINTS_OFF_* name the same bytes the field list packs. */
static void test_setpoints_offsets(void)
{
    dcmt_setpoints_t tx = distinct_setpoints();
    crumbs_message_t m;
    int16_t i16v = 0;
    int32_t i32v = 0;

    crumbs_msg_init(&m, DCMT_TYPE_ID, DCMT_OP_GET_SETPOINTS);
    CHECK(dcmt_setpoints_pack(&m, &tx) == 0, "pack setpoints");
    CHECK(crumbs_msg_read_i32(m.data, m.data_len, DCMT_SETPOINTS_OFF_POS_SP1, &i32v) == 0 && i32v == tx.pos_sp1,
          "OFF_POS_SP1");
    CHECK(crumbs_msg_read_i32(m.data, m.data_len, DCMT_SETPOINTS_OFF_POS_SP2, &i32v) == 0 && i32v == tx.pos_sp2,
          "OFF_POS_SP2");
    CHECK(crumbs_msg_read_i16(m.data, m.data_len, DCMT_SETPOINTS_OFF_SPD_SP1, &i16v) == 0 && i16v == tx.spd_sp1,
          "OFF_SPD_SP1");
    CHECK(crumbs_msg_read_i16(m.data, m.data_len, DCMT_SETPOINTS_OFF_SPD_SP2, &i16v) == 0 && i16v == tx.spd_sp2,
          "OFF_SPD_SP2");
    CHECK(m.data_len == DCMT_SETPOINTS_FIXED_LEN, "FIXED_LEN");
}

static void test_setpoints_length_rule(void)
{
    uint8_t buf[DCMT_SETPOINTS_FIXED_LEN + 1];
    dcmt_setpoints_result_t rx;

    memset(buf, 0x11, sizeof buf);
    memset(&rx, 0x5A, sizeof rx);
    CHECK(dcmt_parse_setpoints_payload(buf, 0, &rx) == -1, "empty is refused");
    CHECK(dcmt_parse_setpoints_payload(buf, DCMT_SETPOINTS_FIXED_LEN - 1, &rx) == -1, "one byte short is refused");
    CHECK(dcmt_parse_setpoints_payload(buf, DCMT_SETPOINTS_FIXED_LEN + 1, &rx) == -1,
          "a trailing byte is refused (exact-length rule)");
    CHECK(rx.spd_sp2 == 0x5A5A, "a refused payload leaves out untouched");
    CHECK(dcmt_parse_setpoints_payload(buf, DCMT_SETPOINTS_FIXED_LEN, &rx) == 0, "exact length is accepted");
    CHECK(rx.spd_sp2 == 0x1111, "spd_sp2 is the last two bytes");
    CHECK(dcmt_parse_setpoints_payload(NULL, DCMT_SETPOINTS_FIXED_LEN, &rx) == -1, "NULL payload is refused");
    CHECK(dcmt_parse_setpoints_payload(buf, DCMT_SETPOINTS_FIXED_LEN, NULL) == -1, "NULL out is refused");
}

/* Every field distinct, each u16 with a distinct high and low byte, so a
   swapped, shifted or byte-reversed field cannot pass. */
static dcmt_inputs_t distinct_inputs(void)
{
    dcmt_inputs_t s;
    s.valid = DCMT_INPUT_VALID_P1A | DCMT_INPUT_VALID_P1B | DCMT_INPUT_VALID_P2B;
    s.bits = 10;
    s.p1a = 0x0348; /* 840, about 4.1 V */
    s.p1b = 0x03D7; /* 983, about 4.8 V */
    s.p2a = 0;      /* not analog: 0, valid bit clear */
    s.p2b = 0x0102;
    return s;
}

static void test_get_inputs(void)
{
    static const uint8_t wire[10] = {
        0x0B,       /* valid = P1A | P1B | P2B */
        0x0A,       /* bits = 10 */
        0x48, 0x03, /* p1a = 840 */
        0xD7, 0x03, /* p1b = 983 */
        0x00, 0x00, /* p2a = 0 */
        0x02, 0x01, /* p2b = 258 */
    };
    dcmt_inputs_t tx = distinct_inputs();
    dcmt_inputs_result_t rx;
    crumbs_message_t reply;

    fake_bus_bind();
    crumbs_msg_init(&reply, DCMT_TYPE_ID, DCMT_OP_GET_INPUTS);
    CHECK(dcmt_inputs_pack(&reply, &tx) == 0, "pack inputs");
    CHECK(reply.data_len == DCMT_INPUTS_FIXED_LEN && memcmp(reply.data, wire, sizeof wire) == 0,
          "inputs bytes, as the layout comment states");
    fake_bus_serve(&reply);

    memset(&rx, 0, sizeof rx);
    CHECK(dcmt_get_inputs(&g_dev, &rx) == 0, "get inputs");
    CHECK(g_bus.last_write.type_id == 0 && g_bus.last_write.opcode == CRUMBS_CMD_SET_REPLY &&
              g_bus.last_write.data_len == 1 && g_bus.last_write.data[0] == DCMT_OP_GET_INPUTS,
          "the query selected GET_INPUTS");
    CHECK(rx.valid == (DCMT_INPUT_VALID_P1A | DCMT_INPUT_VALID_P1B | DCMT_INPUT_VALID_P2B), "valid");
    CHECK((rx.valid & DCMT_INPUT_VALID_P2A) == 0, "P2A valid bit clear");
    CHECK(rx.bits == 10, "bits");
    CHECK(rx.p1a == 840, "p1a");
    CHECK(rx.p1b == 983, "p1b");
    CHECK(rx.p2a == 0, "p2a");
    CHECK(rx.p2b == 0x0102, "p2b");

    /* A reply carrying another opcode is not taken for GET_INPUTS. */
    fake_bus_bind();
    crumbs_msg_init(&reply, DCMT_TYPE_ID, DCMT_OP_GET_STATE);
    CHECK(dcmt_inputs_pack(&reply, &tx) == 0, "pack inputs under GET_STATE");
    fake_bus_serve(&reply);
    CHECK(dcmt_get_inputs(&g_dev, &rx) == CRUMBS_RX_REPLY_MISMATCH, "a reply with the wrong opcode is refused");
}

/* DCMT_INPUTS_OFF_* name the same bytes the field list packs. */
static void test_inputs_offsets(void)
{
    dcmt_inputs_t tx = distinct_inputs();
    crumbs_message_t m;
    uint8_t u8v = 0;
    uint16_t u16v = 0;

    crumbs_msg_init(&m, DCMT_TYPE_ID, DCMT_OP_GET_INPUTS);
    CHECK(dcmt_inputs_pack(&m, &tx) == 0, "pack inputs");
    CHECK(crumbs_msg_read_u8(m.data, m.data_len, DCMT_INPUTS_OFF_VALID, &u8v) == 0 && u8v == tx.valid,
          "OFF_VALID");
    CHECK(crumbs_msg_read_u8(m.data, m.data_len, DCMT_INPUTS_OFF_BITS, &u8v) == 0 && u8v == tx.bits, "OFF_BITS");
    CHECK(crumbs_msg_read_u16(m.data, m.data_len, DCMT_INPUTS_OFF_P1A, &u16v) == 0 && u16v == tx.p1a, "OFF_P1A");
    CHECK(crumbs_msg_read_u16(m.data, m.data_len, DCMT_INPUTS_OFF_P1B, &u16v) == 0 && u16v == tx.p1b, "OFF_P1B");
    CHECK(crumbs_msg_read_u16(m.data, m.data_len, DCMT_INPUTS_OFF_P2A, &u16v) == 0 && u16v == tx.p2a, "OFF_P2A");
    CHECK(crumbs_msg_read_u16(m.data, m.data_len, DCMT_INPUTS_OFF_P2B, &u16v) == 0 && u16v == tx.p2b, "OFF_P2B");
    CHECK(m.data_len == DCMT_INPUTS_FIXED_LEN, "FIXED_LEN");
}

static void test_inputs_length_rule(void)
{
    uint8_t buf[DCMT_INPUTS_FIXED_LEN + 1];
    dcmt_inputs_result_t rx;

    memset(buf, 0x11, sizeof buf);
    memset(&rx, 0x5A, sizeof rx);
    CHECK(dcmt_parse_inputs_payload(buf, 0, &rx) == -1, "empty is refused");
    CHECK(dcmt_parse_inputs_payload(buf, DCMT_INPUTS_FIXED_LEN - 1, &rx) == -1, "one byte short is refused");
    CHECK(dcmt_parse_inputs_payload(buf, DCMT_INPUTS_FIXED_LEN + 1, &rx) == -1,
          "a trailing byte is refused (exact-length rule)");
    CHECK(rx.valid == 0x5A, "a refused payload leaves out untouched");
    CHECK(dcmt_parse_inputs_payload(buf, DCMT_INPUTS_FIXED_LEN, &rx) == 0, "exact length is accepted");
    CHECK(rx.p2b == 0x1111, "p2b is the last two bytes");
    CHECK(dcmt_parse_inputs_payload(NULL, DCMT_INPUTS_FIXED_LEN, &rx) == -1, "NULL payload is refused");
    CHECK(dcmt_parse_inputs_payload(buf, DCMT_INPUTS_FIXED_LEN, NULL) == -1, "NULL out is refused");
}

int main(void)
{
    test_set_open_loop();
    test_set_brake();
    test_set_mode();
    test_set_setpoint();
    test_set_setpoint_length_rule();
    test_set_pid();
    test_set_pid_length_rule();
    test_set_speed_ff();
    test_set_speed_ff_offsets();
    test_set_speed_ff_length_rule();
    test_clear_watchdog_trip();
    test_get_state();
    test_state_offsets();
    test_state_length_rule();
    test_get_setpoints();
    test_setpoints_offsets();
    test_setpoints_length_rule();
    test_get_inputs();
    test_inputs_offsets();
    test_inputs_length_rule();
    test_get_reply_mismatch();
    test_every_getter_checks_reply_identity();
    test_get_version_short_reply();
    if (g_failures)
    {
        printf("dcmt_roundtrip: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("dcmt_roundtrip: PASS\n");
    return 0;
}
