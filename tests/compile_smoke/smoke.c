#include <bread/bread_ops.h>

int bread_contracts_smoke(void)
{
    int ok = 0;

    ok += (RLHT_TYPE_ID == 0x01) ? 0 : 1;
    ok += (DCMT_TYPE_ID == 0x02) ? 0 : 1;
    ok += (BREAD_OP_GET_CAPS == 0x7F) ? 0 : 1;
    ok += (DCMT_CAP_BASELINE_FLAGS != 0u) ? 0 : 1;
    ok += (RLHT_CAP_BASELINE_FLAGS != 0u) ? 0 : 1;

    /* Refuse reasons are wire values: once released they never move. */
    ok += (BREAD_REFUSE_MALFORMED == 0x01) ? 0 : 1;
    ok += (BREAD_REFUSE_WATCHDOG_TRIP == 0x02) ? 0 : 1;
    ok += (BREAD_REFUSE_ESTOP == 0x03) ? 0 : 1;
    ok += (BREAD_REFUSE_UNDEFINED_VALUE == 0x04) ? 0 : 1;
    ok += (BREAD_REFUSE_NOT_BUILT == 0x05) ? 0 : 1;
    ok += (BREAD_REFUSE_WRONG_MODE == 0x06) ? 0 : 1;
    ok += (BREAD_REFUSE_UNKNOWN_OP == 0x07) ? 0 : 1;

    /* Field ranges (#48): firmware refuses a value outside them, so they are
       part of the contract. Each fits its field's wire type. */
    ok += (RLHT_OPEN_DUTY_MAX_PCT == 100 && RLHT_OPEN_DUTY_MAX_PCT <= UINT8_MAX) ? 0 : 1;
    ok += (RLHT_PERIOD_MIN_MS == 100 && RLHT_PERIOD_MAX_MS == 10000) ? 0 : 1;
    ok += (RLHT_PERIOD_MIN_MS < RLHT_PERIOD_MAX_MS && RLHT_PERIOD_MAX_MS <= UINT16_MAX) ? 0 : 1;
    ok += (DCMT_PWM_MAX == 255 && DCMT_PWM_MAX <= INT16_MAX) ? 0 : 1;

    ok += (bread_check_crumbs_compat((uint16_t)BREAD_MIN_CRUMBS_VERSION) == 0) ? 0 : 1;
    /* DCMT major 4: i32 positions, GET_STATE flags and GET_SETPOINTS in
       0.14.0 (major 3: the SET_PID speed gains changed units in 0.13.0;
       major 2: the SET_PID layout changed in 0.7.0). */
    ok += (DCMT_MODULE_VER_MAJOR == 5 && RLHT_MODULE_VER_MAJOR == 1) ? 0 : 1;
    ok += (bread_check_module_compat(1, 2, 1, 1) == 0) ? 0 : 1;
    ok += (bread_check_module_compat(2, 0, 1, 0) == -1) ? 0 : 1;
    /* The major alone decides: an older or newer minor is compatible. */
    ok += (bread_check_module_compat(1, 0, 1, 1) == 0) ? 0 : 1;
    ok += (bread_check_module_compat(1, 0, 1, 255) == 0) ? 0 : 1;
    ok += (bread_check_module_compat(0, 9, 1, 0) == -1) ? 0 : 1;

    /* State payload parsers: valid fixed-layout payloads round-trip; short
       or NULL payloads are rejected. */
    {
        uint8_t dcmt_payload[DCMT_STATE_FIXED_LEN] = {0};
        dcmt_state_result_t dcmt_state;
        dcmt_payload[DCMT_STATE_OFF_MODE1] = DCMT_MODE_CLOSED_SPEED;
        dcmt_payload[DCMT_STATE_OFF_MODE2] = DCMT_MODE_OPEN_LOOP;
        dcmt_payload[DCMT_STATE_OFF_M1_PWM] = 0x2A; /* 42 LE */
        dcmt_payload[DCMT_STATE_OFF_FLAGS] = DCMT_FLAG_BRAKE1;
        dcmt_payload[DCMT_STATE_OFF_POS1] = 0x00; /* 16777216 (2^24) LE: past i16 */
        dcmt_payload[DCMT_STATE_OFF_POS1 + 3] = 0x01;
        ok += (dcmt_parse_state_payload(dcmt_payload, DCMT_STATE_FIXED_LEN, &dcmt_state) == 0) ? 0 : 1;
        ok += (dcmt_state.mode1 == DCMT_MODE_CLOSED_SPEED && dcmt_state.mode2 == DCMT_MODE_OPEN_LOOP) ? 0 : 1;
        ok += (dcmt_state.m1_pwm == 42) ? 0 : 1;
        ok += (dcmt_state.flags == DCMT_FLAG_BRAKE1) ? 0 : 1;
        ok += (dcmt_state.pos1 == 16777216 && dcmt_state.pos2 == 0) ? 0 : 1;
        ok += (dcmt_parse_state_payload(dcmt_payload, DCMT_STATE_FIXED_LEN - 1, &dcmt_state) == -1) ? 0 : 1;
        ok += (dcmt_parse_state_payload(dcmt_payload, DCMT_STATE_FIXED_LEN + 1, &dcmt_state) == -1) ? 0 : 1;
        ok += (dcmt_parse_state_payload(NULL, DCMT_STATE_FIXED_LEN, &dcmt_state) == -1) ? 0 : 1;
        /* The flags are distinct bits, ESTOP and FAULT where RLHT has them. */
        ok += ((DCMT_FLAG_ESTOP | DCMT_FLAG_BRAKE1 | DCMT_FLAG_BRAKE2 | DCMT_FLAG_FAULT) == 0x0F &&
               DCMT_FLAG_ESTOP == RLHT_FLAG_ESTOP)
                  ? 0
                  : 1;
    }
    /* DCMT GET_SETPOINTS: an opcode of its own and the exact-length parser
       rule. SET_SETPOINT: one 9-byte form, i32 targets, and target ranges
       that fit the firmware's float position loop and the i16 speed
       setpoints. */
    {
        uint8_t sp_payload[DCMT_SETPOINTS_FIXED_LEN] = {0};
        uint8_t ss_payload[DCMT_SET_SETPOINT_PAYLOAD_LEN] = {0};
        dcmt_setpoints_result_t sp;
        dcmt_set_setpoint_t ss;
        ok += (DCMT_OP_GET_SETPOINTS == 0x83 && DCMT_OP_GET_SETPOINTS != DCMT_OP_GET_INPUTS) ? 0 : 1;
        sp_payload[DCMT_SETPOINTS_OFF_POS_SP2] = 0xFF; /* -1 LE */
        sp_payload[DCMT_SETPOINTS_OFF_POS_SP2 + 1] = 0xFF;
        sp_payload[DCMT_SETPOINTS_OFF_POS_SP2 + 2] = 0xFF;
        sp_payload[DCMT_SETPOINTS_OFF_POS_SP2 + 3] = 0xFF;
        sp_payload[DCMT_SETPOINTS_OFF_SPD_SP1] = 0x2C; /* 300 LE */
        sp_payload[DCMT_SETPOINTS_OFF_SPD_SP1 + 1] = 0x01;
        ok += (dcmt_parse_setpoints_payload(sp_payload, DCMT_SETPOINTS_FIXED_LEN, &sp) == 0) ? 0 : 1;
        ok += (sp.pos_sp1 == 0 && sp.pos_sp2 == -1 && sp.spd_sp1 == 300 && sp.spd_sp2 == 0) ? 0 : 1;
        ok += (dcmt_parse_setpoints_payload(sp_payload, DCMT_SETPOINTS_FIXED_LEN - 1, &sp) == -1) ? 0 : 1;
        ok += (dcmt_parse_setpoints_payload(NULL, DCMT_SETPOINTS_FIXED_LEN, &sp) == -1) ? 0 : 1;

        ok += (DCMT_POSITION_TARGET_MAX == (1L << 24) - 1 && DCMT_SPEED_TARGET_MAX == INT16_MAX) ? 0 : 1;
        ss_payload[0] = DCMT_PID_LOOP_POSITION;
        ss_payload[1] = 0xFF; /* DCMT_POSITION_TARGET_MAX LE */
        ss_payload[2] = 0xFF;
        ss_payload[3] = 0xFF;
        ok += (dcmt_parse_set_setpoint_payload(ss_payload, DCMT_SET_SETPOINT_PAYLOAD_LEN, &ss) == 0) ? 0 : 1;
        ok += (ss.loop == DCMT_PID_LOOP_POSITION && ss.target1 == DCMT_POSITION_TARGET_MAX && ss.target2 == 0)
                  ? 0
                  : 1;
        /* The old 4- and 5-byte forms are refused. */
        ok += (dcmt_parse_set_setpoint_payload(ss_payload, 4, &ss) == -1) ? 0 : 1;
        ok += (dcmt_parse_set_setpoint_payload(ss_payload, 5, &ss) == -1) ? 0 : 1;
        ok += (dcmt_parse_set_setpoint_payload(NULL, DCMT_SET_SETPOINT_PAYLOAD_LEN, &ss) == -1) ? 0 : 1;
    }
    /* DCMT GET_INPUTS: an opcode of its own, a cap bit outside every other
       DCMT flag, and the same exact-length parser rule as GET_STATE. */
    {
        uint8_t in_payload[DCMT_INPUTS_FIXED_LEN] = {0};
        dcmt_inputs_result_t in;
        ok += (DCMT_OP_GET_INPUTS == 0x81 && DCMT_OP_GET_INPUTS != DCMT_OP_GET_STATE) ? 0 : 1;
        ok += (DCMT_CAP_INPUTS == ((uint32_t)1u << 12)) ? 0 : 1;
        ok += ((DCMT_CAP_INPUTS &
                (DCMT_CAP_OPEN_LOOP_CONTROL | DCMT_CAP_BRAKE_CONTROL | DCMT_CAP_CLOSED_LOOP_POSITION |
                 DCMT_CAP_CLOSED_LOOP_SPEED | DCMT_CAP_PID_TUNING | DCMT_CAP_CMD_WATCHDOG |
                 DCMT_CAP_CLEAR_WATCHDOG_TRIP | DCMT_CAP_ESTOP_HOLD | DCMT_CAP_REFUSES |
                 ((uint32_t)1u << 9) /* reserved */ | DCMT_CAP_WATCHDOG_LEASE | DCMT_CAP_FAULTS |
                 DCMT_CAP_BASELINE_FLAGS)) == 0u)
                  ? 0
                  : 1;
        in_payload[DCMT_INPUTS_OFF_VALID] = DCMT_INPUT_VALID_P1A;
        in_payload[DCMT_INPUTS_OFF_BITS] = 10;
        in_payload[DCMT_INPUTS_OFF_P1A] = 0x48; /* 840 LE */
        in_payload[DCMT_INPUTS_OFF_P1A + 1] = 0x03;
        ok += (dcmt_parse_inputs_payload(in_payload, DCMT_INPUTS_FIXED_LEN, &in) == 0) ? 0 : 1;
        ok += (in.valid == DCMT_INPUT_VALID_P1A && in.bits == 10 && in.p1a == 840 && in.p2b == 0) ? 0 : 1;
        ok += (dcmt_parse_inputs_payload(in_payload, DCMT_INPUTS_FIXED_LEN - 1, &in) == -1) ? 0 : 1;
        ok += (dcmt_parse_inputs_payload(NULL, DCMT_INPUTS_FIXED_LEN, &in) == -1) ? 0 : 1;
    }
    /* DCMT SET_SPEED_FF: an opcode of its own, a cap bit outside every other
       DCMT flag, and the exact-length parser rule of SET_PID. */
    {
        uint8_t ff_payload[DCMT_SET_SPEED_FF_PAYLOAD_LEN] = {0};
        dcmt_set_speed_ff_t ff;
        ok += (DCMT_OP_SET_SPEED_FF == 0x06 && DCMT_OP_SET_SPEED_FF != DCMT_OP_SET_PID) ? 0 : 1;
        ok += (DCMT_CAP_SPEED_FEEDFORWARD == ((uint32_t)1u << 13)) ? 0 : 1;
        ok += ((DCMT_CAP_SPEED_FEEDFORWARD &
                (DCMT_CAP_OPEN_LOOP_CONTROL | DCMT_CAP_BRAKE_CONTROL | DCMT_CAP_CLOSED_LOOP_POSITION |
                 DCMT_CAP_CLOSED_LOOP_SPEED | DCMT_CAP_PID_TUNING | DCMT_CAP_CMD_WATCHDOG |
                 DCMT_CAP_CLEAR_WATCHDOG_TRIP | DCMT_CAP_ESTOP_HOLD | DCMT_CAP_REFUSES |
                 ((uint32_t)1u << 9) /* reserved */ | DCMT_CAP_WATCHDOG_LEASE | DCMT_CAP_FAULTS |
                 DCMT_CAP_INPUTS | DCMT_CAP_BASELINE_FLAGS)) == 0u)
                  ? 0
                  : 1;
        ok += (DCMT_SPEED_FF_TRIM_UNBOUNDED == UINT8_MAX) ? 0 : 1;
        ff_payload[DCMT_SET_SPEED_FF_OFF_STATIC1] = 40;
        ff_payload[DCMT_SET_SPEED_FF_OFF_RPM_PER_PWM1] = 0x52; /* 850 LE */
        ff_payload[DCMT_SET_SPEED_FF_OFF_RPM_PER_PWM1 + 1] = 0x03;
        ff_payload[DCMT_SET_SPEED_FF_OFF_TRIM2] = DCMT_SPEED_FF_TRIM_UNBOUNDED;
        ok += (dcmt_parse_set_speed_ff_payload(ff_payload, DCMT_SET_SPEED_FF_PAYLOAD_LEN, &ff) == 0) ? 0 : 1;
        ok += (ff.static1 == 40 && ff.rpm_per_pwm1_x1000 == 850 && ff.trim1 == 0 &&
               ff.trim2 == DCMT_SPEED_FF_TRIM_UNBOUNDED)
                  ? 0
                  : 1;
        ok += (dcmt_parse_set_speed_ff_payload(ff_payload, DCMT_SET_SPEED_FF_PAYLOAD_LEN - 1, &ff) == -1) ? 0 : 1;
        ok += (dcmt_parse_set_speed_ff_payload(NULL, DCMT_SET_SPEED_FF_PAYLOAD_LEN, &ff) == -1) ? 0 : 1;
    }
    /* DCMT per-motor encoder flags: bits 15 and 16, distinct from each other
       and from every other DCMT flag and the reserved bits 9 and 14. */
    {
        const uint32_t others =
            DCMT_CAP_OPEN_LOOP_CONTROL | DCMT_CAP_BRAKE_CONTROL | DCMT_CAP_CLOSED_LOOP_POSITION |
            DCMT_CAP_CLOSED_LOOP_SPEED | DCMT_CAP_PID_TUNING | DCMT_CAP_CMD_WATCHDOG |
            DCMT_CAP_CLEAR_WATCHDOG_TRIP | DCMT_CAP_ESTOP_HOLD | DCMT_CAP_REFUSES | ((uint32_t)1u << 9) |
            DCMT_CAP_WATCHDOG_LEASE | DCMT_CAP_FAULTS | DCMT_CAP_INPUTS | DCMT_CAP_SPEED_FEEDFORWARD |
            ((uint32_t)1u << 14) | DCMT_CAP_BASELINE_FLAGS;
        ok += (DCMT_CAP_ENCODER_M1 == ((uint32_t)1u << 15)) ? 0 : 1;
        ok += (DCMT_CAP_ENCODER_M2 == ((uint32_t)1u << 16)) ? 0 : 1;
        ok += ((DCMT_CAP_ENCODER_M1 & DCMT_CAP_ENCODER_M2) == 0u) ? 0 : 1;
        ok += (((DCMT_CAP_ENCODER_M1 | DCMT_CAP_ENCODER_M2) & others) == 0u) ? 0 : 1;
    }
    /* Shared watchdog ops: build_reply/parse round-trip; short and NULL
       payloads rejected; caps flags outside both baseline sets. */
    {
        crumbs_message_t wd_reply;
        bread_watchdog_result_t wd;
        ok += (BREAD_OP_SET_WATCHDOG == 0x7E) ? 0 : 1;
        ok += (BREAD_OP_GET_WATCHDOG == 0x7D) ? 0 : 1;
        ok += ((DCMT_CAP_CMD_WATCHDOG & DCMT_CAP_BASELINE_FLAGS) == 0u) ? 0 : 1;
        ok += ((RLHT_CAP_CMD_WATCHDOG & RLHT_CAP_BASELINE_FLAGS) == 0u) ? 0 : 1;
        /* CLEAR_WATCHDOG_TRIP: its own opcode below the other shared ops,
           and a cap bit that overlaps no other flag of its family. */
        ok += (BREAD_OP_CLEAR_WATCHDOG_TRIP == 0x7C) ? 0 : 1;
        ok += (BREAD_WATCHDOG_CLEAR_TRIP_PAYLOAD_LEN == 0) ? 0 : 1;
        ok += ((DCMT_CAP_CLEAR_WATCHDOG_TRIP &
                (DCMT_CAP_OPEN_LOOP_CONTROL | DCMT_CAP_BRAKE_CONTROL | DCMT_CAP_CLOSED_LOOP_POSITION |
                 DCMT_CAP_CLOSED_LOOP_SPEED | DCMT_CAP_PID_TUNING | DCMT_CAP_CMD_WATCHDOG)) == 0u &&
               DCMT_CAP_CLEAR_WATCHDOG_TRIP != 0u)
                  ? 0
                  : 1;
        ok += ((RLHT_CAP_CLEAR_WATCHDOG_TRIP &
                (RLHT_CAP_MODE_CONTROL | RLHT_CAP_SETPOINT_CONTROL | RLHT_CAP_PID_TUNING |
                 RLHT_CAP_PERIOD_CONTROL | RLHT_CAP_TC_SELECT | RLHT_CAP_OPEN_DUTY_CONTROL |
                 RLHT_CAP_CMD_WATCHDOG)) == 0u &&
               RLHT_CAP_CLEAR_WATCHDOG_TRIP != 0u)
                  ? 0
                  : 1;
        /* ESTOP_HOLD: a cap bit that overlaps no other DCMT flag and is
           outside the baseline set. */
        ok += ((DCMT_CAP_ESTOP_HOLD &
                (DCMT_CAP_OPEN_LOOP_CONTROL | DCMT_CAP_BRAKE_CONTROL | DCMT_CAP_CLOSED_LOOP_POSITION |
                 DCMT_CAP_CLOSED_LOOP_SPEED | DCMT_CAP_PID_TUNING | DCMT_CAP_CMD_WATCHDOG |
                 DCMT_CAP_CLEAR_WATCHDOG_TRIP | DCMT_CAP_BASELINE_FLAGS)) == 0u &&
               DCMT_CAP_ESTOP_HOLD != 0u)
                  ? 0
                  : 1;
        /* RLHT ESTOP_COUNT: a cap bit that overlaps no other RLHT flag and
           is outside the baseline set. */
        ok += ((RLHT_CAP_ESTOP_COUNT &
                (RLHT_CAP_MODE_CONTROL | RLHT_CAP_SETPOINT_CONTROL | RLHT_CAP_PID_TUNING |
                 RLHT_CAP_PERIOD_CONTROL | RLHT_CAP_TC_SELECT | RLHT_CAP_OPEN_DUTY_CONTROL |
                 RLHT_CAP_CMD_WATCHDOG | RLHT_CAP_CLEAR_WATCHDOG_TRIP | RLHT_CAP_BASELINE_FLAGS)) == 0u &&
               RLHT_CAP_ESTOP_COUNT != 0u)
                  ? 0
                  : 1;
        /* REFUSES: a cap bit per family that overlaps no other flag of its
           family and is outside the baseline set. */
        ok += ((DCMT_CAP_REFUSES &
                (DCMT_CAP_OPEN_LOOP_CONTROL | DCMT_CAP_BRAKE_CONTROL | DCMT_CAP_CLOSED_LOOP_POSITION |
                 DCMT_CAP_CLOSED_LOOP_SPEED | DCMT_CAP_PID_TUNING | DCMT_CAP_CMD_WATCHDOG |
                 DCMT_CAP_CLEAR_WATCHDOG_TRIP | DCMT_CAP_ESTOP_HOLD | DCMT_CAP_BASELINE_FLAGS)) == 0u &&
               DCMT_CAP_REFUSES != 0u)
                  ? 0
                  : 1;
        ok += ((RLHT_CAP_REFUSES &
                (RLHT_CAP_MODE_CONTROL | RLHT_CAP_SETPOINT_CONTROL | RLHT_CAP_PID_TUNING |
                 RLHT_CAP_PERIOD_CONTROL | RLHT_CAP_TC_SELECT | RLHT_CAP_OPEN_DUTY_CONTROL |
                 RLHT_CAP_CMD_WATCHDOG | RLHT_CAP_CLEAR_WATCHDOG_TRIP | RLHT_CAP_ESTOP_COUNT |
                 RLHT_CAP_BASELINE_FLAGS)) == 0u &&
               RLHT_CAP_REFUSES != 0u)
                  ? 0
                  : 1;
        /* RLHT ESTOP_HOLD: a cap bit that overlaps no other RLHT flag and is
           outside the baseline set, like DCMT_CAP_ESTOP_HOLD. */
        ok += ((RLHT_CAP_ESTOP_HOLD &
                (RLHT_CAP_MODE_CONTROL | RLHT_CAP_SETPOINT_CONTROL | RLHT_CAP_PID_TUNING |
                 RLHT_CAP_PERIOD_CONTROL | RLHT_CAP_TC_SELECT | RLHT_CAP_OPEN_DUTY_CONTROL |
                 RLHT_CAP_CMD_WATCHDOG | RLHT_CAP_CLEAR_WATCHDOG_TRIP | RLHT_CAP_ESTOP_COUNT |
                 RLHT_CAP_REFUSES | RLHT_CAP_BASELINE_FLAGS)) == 0u &&
               RLHT_CAP_ESTOP_HOLD != 0u)
                  ? 0
                  : 1;
        ok += (bread_watchdog_build_reply(&wd_reply, DCMT_TYPE_ID, 1, 5000, 1, 3) == 0) ? 0 : 1;
        ok += (wd_reply.type_id == DCMT_TYPE_ID && wd_reply.opcode == BREAD_OP_GET_WATCHDOG) ? 0 : 1;
        ok += (wd_reply.data_len == BREAD_WATCHDOG_FIXED_LEN) ? 0 : 1;
        ok += (bread_watchdog_parse_payload(wd_reply.data, wd_reply.data_len, &wd) == 0) ? 0 : 1;
        ok += (wd.armed == 1 && wd.timeout_ms == 5000 && wd.tripped == 1 && wd.trip_count == 3) ? 0 : 1;
        ok += (bread_watchdog_parse_payload(wd_reply.data, BREAD_WATCHDOG_FIXED_LEN - 1, &wd) == -1) ? 0 : 1;
        ok += (bread_watchdog_parse_payload(NULL, BREAD_WATCHDOG_FIXED_LEN, &wd) == -1) ? 0 : 1;
    }
    {
        uint8_t rlht_payload[19] = {0};
        rlht_state_result_t rlht_state;
        rlht_payload[0] = RLHT_MODE_CLOSED_LOOP;
        rlht_payload[1] = RLHT_FLAG_RELAY1_ON;
        rlht_payload[2] = 0xF4; /* t1 = 500 deci-C LE */
        rlht_payload[3] = 0x01;
        rlht_payload[18] = 0x06; /* tc_select: tc1=2, tc2=1 */
        ok += (rlht_parse_state_payload(rlht_payload, sizeof(rlht_payload), &rlht_state) == 0) ? 0 : 1;
        ok += (rlht_state.flags == RLHT_FLAG_RELAY1_ON) ? 0 : 1;
        ok += (rlht_state.t1_deci_c == 500) ? 0 : 1;
        ok += (rlht_state.tc1 == 2 && rlht_state.tc2 == 1) ? 0 : 1;
        ok += (rlht_parse_state_payload(rlht_payload, 18, &rlht_state) != 0) ? 0 : 1;
        ok += (rlht_parse_state_payload(NULL, sizeof(rlht_payload), &rlht_state) == -1) ? 0 : 1;
    }

    /* RLHT SET_PID_PCT: an opcode of its own, a cap bit outside every other
       RLHT flag, and an exact-length parser. */
    {
        uint8_t pct[RLHT_SET_PID_PCT_PAYLOAD_LEN] = {0};
        rlht_set_pid_pct_t g;
        const uint32_t others =
            RLHT_CAP_MODE_CONTROL | RLHT_CAP_SETPOINT_CONTROL | RLHT_CAP_PID_TUNING | RLHT_CAP_PERIOD_CONTROL |
            RLHT_CAP_TC_SELECT | RLHT_CAP_OPEN_DUTY_CONTROL | RLHT_CAP_CMD_WATCHDOG | RLHT_CAP_CLEAR_WATCHDOG_TRIP |
            RLHT_CAP_ESTOP_COUNT | RLHT_CAP_REFUSES | RLHT_CAP_ESTOP_HOLD | RLHT_CAP_WATCHDOG_LEASE |
            RLHT_CAP_PID_X1000 | RLHT_CAP_FAULTS | RLHT_CAP_SETPOINT_LIMITS | RLHT_CAP_BASELINE_FLAGS;
        ok += (RLHT_OP_SET_PID_PCT == 0x07 && RLHT_OP_SET_PID_PCT != RLHT_OP_SET_PID) ? 0 : 1;
        ok += (RLHT_CAP_PID_PERCENT == ((uint32_t)1u << 15) && (RLHT_CAP_PID_PERCENT & others) == 0u) ? 0 : 1;
        pct[0] = 0xF6; /* kp1 2550 LE: 25.50 % per C */
        pct[1] = 0x09;
        pct[10] = 0x05; /* kd2 5 */
        ok += (rlht_parse_set_pid_pct_payload(pct, RLHT_SET_PID_PCT_PAYLOAD_LEN, &g) == 0) ? 0 : 1;
        ok += (g.kp1_x100 == 2550 && g.ki1_x100 == 0 && g.kd2_x100 == 5) ? 0 : 1;
        ok += (rlht_parse_set_pid_pct_payload(pct, RLHT_SET_PID_PCT_PAYLOAD_LEN - 1, &g) == -1) ? 0 : 1;
        ok += (rlht_parse_set_pid_pct_payload(pct, RLHT_SET_PID_PCT_PAYLOAD_LEN + 1, &g) == -1) ? 0 : 1;
        ok += (rlht_parse_set_pid_pct_payload(NULL, RLHT_SET_PID_PCT_PAYLOAD_LEN, &g) == -1) ? 0 : 1;
    }
    return ok;
}

int main(void)
{
    return bread_contracts_smoke();
}
