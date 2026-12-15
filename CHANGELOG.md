# Changelog

## [Unreleased]

### Fixed

- `rlht_get_version()` and `dcmt_get_version()` parse into a copy, so a version reply too short for the parser returns `-1` with `*out` untouched; they wrote `crumbs_version` before failing on the module fields (#100).

### Changed

- Each header documents its getters' return codes in one comment above the first getter: `0`; the query's send code as `crumbs_controller_send()` returned it, which can be positive; `CRUMBS_RX_REPLY_MISMATCH` (`-7`); `-2` for a CRC failure; `-1` for a bad argument or device, a failed or short read, a bad header, or a payload of a length the parser refuses. `-1` and `-2` can also come from the send (#100).

## [0.17.0] - 2026-12-14

### Changed

- **The C getters report a reply of another type or opcode as
  `CRUMBS_RX_REPLY_MISMATCH` (`-7`), not `-1`.** All twelve
  (`rlht_get_state`, `_version`, `_caps`, `_watchdog`, `_faults`;
  `dcmt_get_state`, `_setpoints`, `_inputs`, `_version`, `_caps`,
  `_watchdog`, `_faults`) now read through CRUMBS'
  `crumbs_controller_read_expect()` instead of `crumbs_controller_read()`
  and a hand-written type and opcode comparison. A caller that tests for
  non-zero is unaffected; one that compares with `-1` must also accept
  `-7`. The other return codes are unchanged. `tests/payload_roundtrip/`
  serves every getter its own identity, its own opcode under another type,
  and another opcode under its own type.
- Accepts CRUMBS 0.18: `library.json` declares `>=0.16.0,<0.19.0`, so a
  project that pins CRUMBS `^0.18.0`, for the reserved `0x00` (protocol
  1.2), can take these contracts as well. 0.16 still resolves:
  `crumbs_controller_read_expect()` exists since CRUMBS 0.13.0, and the
  headers use nothing newer. `find_package(crumbs 0.16)` already accepts
  0.18. CI and the release build against the CRUMBS 0.18.0 release, and
  the README Quick Start pins CRUMBS `^0.18.0`.
- The family-header comments in `rlht_ops.h` and `dcmt_ops.h` list every
  opcode CRUMBS refuses: `0xFD` and `0xFE`, and `0x00` from 0.18.0.

## [0.16.0] - 2026-12-01

### Added

- RLHT `SET_PID_PCT` (`RLHT_OP_SET_PID_PCT`, 0x07) behind
  `RLHT_CAP_PID_PERCENT` (bit 15). It takes six u16 gains x100 (0 to 655.35)
  in percent of the relay period: kp in % per °C, ki in % per (°C·s), kd in
  % s per °C. Firmware converts them to ms at the running period, and again
  when the period changes. `SET_PID` keeps its ms gains, whose x1000 maximum
  of 65.535 ms per °C is 0.66 % of a 10 s period per °C. The last of the two
  sets the gains.
  - C: `rlht_set_pid_pct_t`, `RLHT_SET_PID_PCT_PAYLOAD_LEN`,
    `rlht_send_set_pid_pct()` and `rlht_parse_set_pid_pct_payload()` (exact
    length).
  - Python: `rlht_send_set_pid_pct()` and the constants.
  - The ms units of `SET_PID` are now written down, in `rlht_ops.h` and
    `controller-compatibility.md`.

### Changed

- RLHT `SET_SETPOINTS` text: on firmware with `RLHT_CAP_SETPOINT_LIMITS`,
  open loop refuses it only when a setpoint is above 0. Two at or below 0
  are off, and firmware since Slice_RLHT#97 accepts them in open loop.
  Older firmware refuses them; a controller can treat that refusal of an
  all-off frame in open loop as done. No wire or constant changes, and the
  vectors are unchanged.

## [0.15.0] - 2026-12-01

### Changed

- **Breaking, DCMT:** `DCMT_MODULE_VER_MAJOR` is 5. Control modes are per
  motor, so one motor can run closed loop while the other stays open loop
  (#88).
  - **SET_MODE** is 2 bytes, `[mode1:u8][mode2:u8]`. If either motor can't
    run its mode, the frame is refused (`NOT_BUILT` or `UNDEFINED_VALUE`) and
    neither motor changes. The 1-byte form is refused `MALFORMED`.
    - C: `dcmt_send_set_mode(dev, mode1, mode2)`, `DCMT_SET_MODE_PAYLOAD_LEN`
      and `dcmt_parse_set_mode_payload()` (exact length) for the firmware.
    - Python: `dcmt_send_set_mode(mode1, mode2)` and
      `DCMT_SET_MODE_PAYLOAD_LEN`.
  - **GET_STATE** is 20 bytes:
    `[mode1:u8][mode2:u8][flags:u8][m1_pwm:i16][m2_pwm:i16][pos1:i32][pos2:i32][spd1:i16][spd2:i16][estop_count:u8]`.
    `spdN` is valid when `modeN` is `DCMT_MODE_CLOSED_SPEED`.
    `DCMT_STATE_OFF_MODE` is replaced by `DCMT_STATE_OFF_MODE1` and `_MODE2`,
    and every later offset moves by one.
  - **SET_OPEN_LOOP** keeps its layout. A motor in a closed mode must be sent
    0; a nonzero PWM for it refuses the frame `WRONG_MODE` with neither PWM
    applied.
  - **Caps:** `DCMT_CAP_CLOSED_LOOP_POSITION` and `_SPEED` mean the firmware
    has the loop. A motor may run it only when its `DCMT_CAP_ENCODER_Mn` is
    also set.
  - **What breaks for controllers:** reading `mode` from GET_STATE, and
    calling `dcmt_send_set_mode()` with one mode. A controller built against
    0.14.0 refuses major 5 firmware. RLHT is unchanged.
  - **The golden vectors that change:** the `DCMT_MODULE_VER_MAJOR`
    constant, the SET_MODE encode vectors, every GET_STATE parse vector and
    the state offsets. Added: `DCMT_SET_MODE_PAYLOAD_LEN` and a mixed-mode
    GET_STATE vector.

## [0.14.0] - 2026-11-30

### Changed

- **Breaking, DCMT:** `DCMT_MODULE_VER_MAJOR` is 4. Encoder positions and
  position targets are 32-bit (#73).
  - **GET_STATE** is 19 bytes:
    `[mode:u8][flags:u8][m1_pwm:i16][m2_pwm:i16][pos1:i32][pos2:i32][spd1:i16][spd2:i16][estop_count:u8]`.
    `flags` (`DCMT_FLAG_ESTOP` 0x01, `BRAKE1` 0x02, `BRAKE2` 0x04, `FAULT`
    0x08; ESTOP and FAULT where RLHT has them) replaces `brakes` and
    `estop`. `pos1`/`pos2` are the encoder counts and wrap modulo 2^32. The
    setpoints moved to GET_SETPOINTS, and `DCMT_STATE_OFF_*` moved with the
    layout.
  - **SET_SETPOINT** has one 9-byte form,
    `[loop:u8][target1:i32][target2:i32]`. Position targets are
    ±`DCMT_POSITION_TARGET_MAX` (2^24 − 1) counts, where the firmware's
    float position error is exact. Speed targets are
    ±`DCMT_SPEED_TARGET_MAX` (32767) RPM. Firmware refuses a frame with
    either target out of range, storing nothing for either motor. The 4-
    and 5-byte forms are gone.
    - C: `dcmt_send_set_setpoint(dev, loop, int32_t, int32_t)`, and
      `dcmt_send_set_setpoint_loop()` and `dcmt_set_setpoint_loop_t` are
      removed.
    - Python: `dcmt_send_set_setpoint(loop, target1, target2)`, and
      `dcmt_send_set_setpoint_loop()` is removed.
  - **`DCMT_CAP_SETPOINT_LOOP`** (bit 9) is removed. The bit is reserved,
    not reused.
  - **The guard is the module major, not the length.** A major-1 GET_STATE
    was also 19 bytes, so a 0.6-era parser would accept the new reply.
    `bread_check_module_compat()` refuses it: a controller built against
    0.13.0 or earlier refuses major 4 firmware, and one built against this
    release refuses major 3. Move the controller and the DCMT firmware
    together.
  - **What breaks for controllers:** reading `brakes`, `estop`, `sp1` or
    `sp2` from GET_STATE, and calling `dcmt_send_set_setpoint()` without
    `loop`. RLHT is unchanged.
  - **The golden vectors that change:** the `DCMT_MODULE_VER_MAJOR`
    constant, every GET_STATE parse vector and the state offsets, the
    SET_SETPOINT encode vectors (the `dcmt_send_set_setpoint_loop` ones
    removed), and the removed `DCMT_CAP_SETPOINT_LOOP` and
    `DCMT_SET_SETPOINT_LOOP_PAYLOAD_LEN` constants. The new constants and
    the GET_SETPOINTS vectors are added.

### Added

- DCMT `GET_SETPOINTS` (`DCMT_OP_GET_SETPOINTS`, 0x83), through SET_REPLY
  (#73). The 12-byte reply is
  `[pos_sp1:i32][pos_sp2:i32][spd_sp1:i16][spd_sp2:i16]`.
  - Both loops' stored setpoints, whatever the mode, always valid. That
    includes the ones the firmware moved itself, through a hold or a fault.
  - C: `dcmt_setpoints_t`, `DCMT_SETPOINTS_OFF_*`, `DCMT_SETPOINTS_FIXED_LEN`,
    `dcmt_query_setpoints()`, `dcmt_parse_setpoints_payload()` (exact
    length) and `dcmt_get_setpoints()`. Python: `dcmt_query_setpoints()`,
    `dcmt_parse_setpoints_payload()` and `DcmtSetpointsResult`.
- `dcmt_parse_set_setpoint_payload()`, an exact-length SET_SETPOINT parser
  for the firmware.
- `DCMT_CAP_ENCODER_M1` (bit 15) and `DCMT_CAP_ENCODER_M2` (bit 16): that
  motor's encoder header is built as an encoder input, so GET_STATE's
  `pos1` or `pos2` is its count. Set from the build, independent of the
  closed-loop flags, so an open-loop build with one encoder advertises that
  motor's bit only. Without it, that motor's position reads 0. Bit 14 stays
  free for the input window (#81).
- Python `_wire.i32()`, the i32 range check.

## [0.13.0] - 2026-11-06

### Changed

- **Breaking, DCMT:** `DCMT_MODULE_VER_MAJOR` is 3, because SET_PID's
  `DCMT_PID_LOOP_SPEED` gains are read in new units (#75). The speed loop
  now sets PWM directly, as feedforward plus a PI trim, instead of adding a
  PID output in encoder counts to the position target: `kp` is PWM per RPM
  of speed error, `ki` PWM per RPM-second, and `kd` is accepted and ignored.
  The wire layout is unchanged (u16 x1000), so this reinterprets an
  existing payload, which `docs/protocol-versioning.md` makes a module
  major bump: a controller built for major 2 refuses major 3 firmware
  instead of sending speed gains tuned for the old loop. Position gains,
  every other opcode and every reply keep their meaning. The golden
  vectors that change are the `DCMT_MODULE_VER_MAJOR` constant and the two
  version-reply parse vectors built from it.

### Added

- DCMT `SET_SPEED_FF` (`DCMT_OP_SET_SPEED_FF`, 0x06), behind
  `DCMT_CAP_SPEED_FEEDFORWARD` (bit 13), which is advertised only together
  with `DCMT_CAP_CLOSED_LOOP_SPEED` (#75). The 8-byte payload
  `[static1:u8][rpm_per_pwm1:u16][trim1:u8][static2:u8][rpm_per_pwm2:u16][trim2:u8]`
  sets each motor's speed feedforward: `static` PWM (0 to `DCMT_PWM_MAX`),
  output RPM per PWM step above it x1000 (0 means no speed term), and the
  PI trim's bound in PWM (`DCMT_SPEED_FF_TRIM_UNBOUNDED`, 255, means no
  bound). Firmware stores them per motor; with `DCMT_CAP_REFUSES` it
  refuses a wrong length `MALFORMED` and a build without the speed loop
  `NOT_BUILT`, storing nothing. No readback (#61). C: `dcmt_set_speed_ff_t`,
  `DCMT_SET_SPEED_FF_OFF_*`, `DCMT_SET_SPEED_FF_PAYLOAD_LEN`,
  `dcmt_send_set_speed_ff()` and `dcmt_parse_set_speed_ff_payload()` (exact
  length). Python: `dcmt_send_set_speed_ff()`.

## [0.12.0] - 2026-11-04

### Added

Additive and behind a new capability bit; no existing opcode, payload or
reply length changes, `DCMT_MODULE_VER_MAJOR` stays 2, and every existing
golden vector is unchanged.

- DCMT `GET_INPUTS` (`DCMT_OP_GET_INPUTS`, 0x81), a SET_REPLY query like
  GET_STATE, behind `DCMT_CAP_INPUTS` (bit 12). The 10-byte reply
  `[valid:u8][bits:u8][p1a:u16][p1b:u16][p2a:u16][p2b:u16]` carries the raw
  averaged ADC counts of each encoder header's two signal pins, a
  `DCMT_INPUT_VALID_*` bit per pin and the ADC resolution
  (feastorg/Slice_DCMT#106). C: `dcmt_inputs_t`, `DCMT_INPUTS_OFF_*`,
  `DCMT_INPUTS_FIXED_LEN`, `dcmt_query_inputs()`,
  `dcmt_parse_inputs_payload()` (exact length) and `dcmt_get_inputs()`.
  Python: `dcmt_query_inputs()`, `dcmt_parse_inputs_payload()` and
  `DcmtInputsResult`.

## [0.11.1] - 2026-10-26

### Changed

- Accepts CRUMBS 0.17: `library.json` now declares `>=0.16.0,<0.18.0`, so
  a project that pins CRUMBS `^0.17.0`, for `crumbs_has_handler()`, can take
  these contracts as well. 0.16 still resolves. `find_package(crumbs 0.16)`
  already accepted 0.17. CI and the release build against the CRUMBS 0.17.0
  release, and the README Quick Start pins CRUMBS `^0.17.0`.

## [0.11.0] - 2026-10-24

### Added

All additive and behind new capability bits; no existing opcode, payload or
reply length changes, and every golden vector from 0.10.0 is unchanged.

- Latched faults, shared by both families (`bread_faults.h`):
  `BREAD_OP_GET_FAULTS` (0x7A, reply `[faults:u8]`), `BREAD_OP_CLEAR_FAULTS`
  (0x7B, empty), and `BREAD_REFUSE_FAULT` (0x08). While any fault is latched
  the slice holds its safe state and refuses commands that could start
  motion or heat; clearing resumes nothing. DCMT reports `DCMT_FAULT_M1_STALL`
  and `_M2_STALL` behind `DCMT_CAP_FAULTS` (bit 11, feastorg/Slice_DCMT#64);
  RLHT reports over-temperature, no-rise and sensor faults per heater
  (`RLHT_FAULT_*`) and `RLHT_FLAG_FAULT` in GET_STATE behind `RLHT_CAP_FAULTS`
  (bit 13, feastorg/Slice_RLHT#48). Both opcodes join `BREAD_COMMON_OPS`, so a
  family opcode equal to either fails to build.
- A command lease for the watchdog: `SET_WATCHDOG` takes
  `[timeout_ms:u16][flags:u8]` with `BREAD_WATCHDOG_FLAG_COMMANDS_ONLY`, behind
  `DCMT_CAP_WATCHDOG_LEASE` (bit 10) and `RLHT_CAP_WATCHDOG_LEASE` (bit 11).
  Only actuating commands and `SET_WATCHDOG` then refresh it (#63).
- DCMT `SET_SETPOINT` takes `[loop:u8][target1:i16][target2:i16]`, which
  writes only that loop's setpoints, behind `DCMT_CAP_SETPOINT_LOOP` (bit 9).
  With the flag the 4-byte form writes the position setpoints only
  (feastorg/Slice_DCMT#57).
- RLHT `SET_PID` takes six u16 gains x1000 (12 bytes) beside the 6-byte form,
  behind `RLHT_CAP_PID_X1000` (bit 12) (#64).
- `RLHT_CAP_SETPOINT_LIMITS` (bit 14): `SET_SETPOINTS` is refused in open
  loop and above the firmware's ceiling (feastorg/Slice_RLHT#47).
- The two changes to existing payloads, `DCMT_CAP_SETPOINT_LOOP`'s 4-byte
  `SET_SETPOINT` and `RLHT_CAP_SETPOINT_LIMITS`'s refusals, are listed as
  fail-safe exceptions in `capabilities.md`, like `*_CAP_CLEAR_WATCHDOG_TRIP`
  and `*_CAP_ESTOP_HOLD`: the controller that understands them ships with or
  before the firmware that sets them.
- Python codec: `bread_faults`, the new constants, and
  `dcmt_send_set_setpoint_loop`, `dcmt_send_set_watchdog_lease`,
  `dcmt_send_clear_faults`, `dcmt_query_faults`, `rlht_send_set_pid_x1000`,
  `rlht_send_set_watchdog_lease`, `rlht_send_clear_faults`,
  `rlht_query_faults`, each with golden vectors.

### Changed

- `bread_watchdog.h` lists what refreshes the command watchdog, as both
  Slices implement it: every frame CRUMBS hands to `on_message`, every reply
  build for a registered query, and any serial line; and what doesn't. A
  bare I2C read re-runs the last staged reply, so a second reader keeps the
  watchdog fed. The README said "any valid inbound frame" and now points at
  the header, as `controller-compatibility.md` does (#62). Whether it should
  track commands rather than traffic is #63.
- `rlht_ops.h` and the Python codec list `t1` and `t2` as sentinel-eligible:
  `BREAD_INVALID_I16` while that thermocouple reads open (#65).

- `BREAD_REFUSE_UNKNOWN_OP` is worded as "not a family or bread-common
  command", in `bread_refuse.h`, the Python codec and the README: a GET
  opcode sent as a command frame, instead of through SET_REPLY, is refused
  with it. Its value is unchanged. `controller-compatibility.md` says so,
  and that a slice
  declaring its `type_id` rejects a command of another type with
  `CRUMBS_ACK_REJECT_TYPE`.

## [0.10.0] - 2026-10-20

### Added

- `RLHT_CAP_ESTOP_HOLD` (bit 10): a hardware e-stop holds the way a
  latched watchdog trip does. Setpoints and open-loop on-times go to 0 and
  the relays off, as the press already does, and while e-stopped the
  firmware refuses `SET_MODE`, `SET_SETPOINTS` and `SET_OPEN_DUTY` with
  `BREAD_REFUSE_ESTOP`, so a release heats nothing. Advertised only
  together with `RLHT_CAP_REFUSES`. Without the flag, current firmware
  stores commands sent during the hold and they heat at the release. The
  Python codec mirrors it; pinned in the compile smoke test and in
  `vectors.json`. Not in the baseline set; no other caps bit, opcode or
  payload changes.
- `controller-compatibility.md`: an RLHT e-stop hold section, and an
  e-stop wiring section. A signal-wired e-stop and a power cut both end
  with nothing moving or heating until the controller sends new commands.
  Under a power cut the slice reboots into its boot state and the logic
  must lose power too, and the controller must not replay commands from
  before the reboot without an operator's go-ahead; `GET_WATCHDOG` back in
  its boot state is the dependable sign of a reboot. The watchdog section
  now gives the resume order after a clear.

### Changed

- The PlatformIO package carries only `include/`, `README.md`,
  `CHANGELOG.md` and `LICENSE` (`export` in `library.json`, #56). Earlier
  versions packed the whole repository, the Python codec, CI files, CMake
  files and the Linux controller examples included.
- `DCMT_CAP_ESTOP_HOLD`, which no firmware advertises yet: each motor's
  position setpoint keeps following its encoder until that motor's brake
  is released or a new setpoint for it arrives, through the e-stop
  release and after a watchdog trip is cleared, so a brake release with no
  new setpoint holds where the shaft is instead of driving back by the
  distance it crept. A setpoint the controller sends ends the follow and
  stands as sent. The refusals name `BREAD_REFUSE_ESTOP`, and the flag is
  advertised only together with `DCMT_CAP_REFUSES`.
- `bread_refuse.h`: on firmware with `*_CAP_ESTOP_HOLD`, with an e-stop
  and a watchdog trip both held, the refusal reason is
  `BREAD_REFUSE_ESTOP`, since clearing the trip does not lift the e-stop
  hold. `controller-compatibility.md` says so, and that a command asking
  only for the safe value is refused during a hold too. The partial
  SET_BRAKE examples name the hold's reason instead of the trip's alone.
- `bread_refuse.py`: the `BREAD_REFUSE_MALFORMED` comment now matches the
  header's wire-size definition from 0.9.0 (#52).
- `capabilities.md`: the exception to additive-only flags now covers both
  `*_CAP_ESTOP_HOLD` flags beside the `*_CAP_CLEAR_WATCHDOG_TRIP` pair,
  including DCMT's follow after a cleared trip. Ship the controller
  release that understands them with or before firmware that advertises
  them.

## [0.9.1] - 2026-10-19

### Changed

- Relicensed from AGPL-3.0-or-later to MPL-2.0 (`LICENSE`, `library.json`, `pyproject.toml`), together with CRUMBS and linux-wire (feastorg/linux-wire#8). A controller or firmware that compiles against these headers can carry any licence; changes to the headers themselves stay open. Versions released before this change remain under AGPL-3.0-or-later.

## [0.9.0] - 2026-10-19

### Added

- The three SET field ranges the firmware enforces, as constants (#48):
  `RLHT_OPEN_DUTY_MAX_PCT` (100) for SET_OPEN_DUTY, `RLHT_PERIOD_MIN_MS`
  (100) and `RLHT_PERIOD_MAX_MS` (10000) for SET_PERIODS, and
  `DCMT_PWM_MAX` (255) for SET_OPEN_LOOP, inclusive. Firmware advertising
  `*_CAP_REFUSES` leaves a value outside its range unchanged and refuses
  with `BREAD_REFUSE_UNDEFINED_VALUE`; older firmware clamps it, as
  before. The Python codec mirrors them, and its encoders still check
  only the wire type. Pinned in the compile smoke test and in
  `vectors.json`. No opcode, payload or caps bit changes.

- `bread_refuse.h`: the reason bytes a slice passes to `crumbs_refuse()`
  when it declines a SET, shared by both families and mirrored in the
  Python codec's `bread_refuse` module (#46). `0x01` malformed payload,
  `0x02` watchdog trip held, `0x03` e-stop held, `0x04` undefined value,
  `0x05` not built, `0x06` wrong mode, `0x07` unknown opcode. `0x00` is
  never a refusal reason, and `0x80`-`0xFF` are left to the families.
  `bread_common_ops.h` and `bread_ops.h` include it. The values are
  pinned in the compile smoke test and in `vectors.json`. Malformed
  means shorter than the opcode's wire size, or not the exact length of
  DCMT SET_PID or CLEAR_WATCHDOG_TRIP; a longer payload for any other
  opcode is accepted, since CRUMBS extends a layout with trailing bytes.
- `DCMT_CAP_REFUSES` (bit 8) and `RLHT_CAP_REFUSES` (bit 9): the firmware
  refuses a SET it does not act on in full with a `BREAD_REFUSE_*`
  reason, so GET_ACK's applied means every part was acted on as sent. A
  frame acted on in part applies what it can and is refused with the
  reason of its first ignored part in payload order. Firmware without the
  flag reports every frame applied, including ones it ignored. Neither
  flag is in its family's baseline set, and no other caps bit, opcode or
  payload changes.

## [0.8.0] - 2026-10-18

### Changed

- Requires CRUMBS 0.16.0: `library.json` `^0.16.0`, and
  `find_package(crumbs 0.16)` in the build, the installed package config
  and both examples. CI and the release workflow build against the CRUMBS
  0.16.0 release. CRUMBS 0.16.0 adds SET acknowledgement
  (`CRUMBS_CMD_GET_ACK`). It needs both the Slice firmware and the
  controller on 0.16.0: a controller checks the peripheral's version
  reply against `CRUMBS_ACK_MIN_VERSION` (1600). Older pairs keep working
  without it. On 0.x the old `^0.14.0` range does not admit 0.16.0. No
  header, opcode or payload changes, and `vectors.json` is unchanged; no
  contract opcode is 0xFD, which CRUMBS 0.16.0 reserves for GET_ACK.

### Fixed

- A family opcode equal to a bread-common opcode (0x7C-0x7F: the three
  watchdog ops and `BREAD_OP_GET_CAPS`) now fails the build (#32).
  `CRUMBS_DEFINE_FAMILY` checks a family's opcodes against each other
  only, so such an opcode built and collided with an operation every
  Slice implements. The new `bread_common_ops.h` lists the common
  opcodes in `BREAD_COMMON_OPS(X)`, and `BREAD_CHECK_FAMILY_OPS(PREFIX,
  OPS)`, called after the family declaration in `dcmt_ops.h` and
  `rlht_ops.h`, fails with a duplicate case value on a clash. No opcode,
  payload or wire byte changes, and `vectors.json` is unchanged. A
  compile-fail ctest declares a family with each common opcode in turn.

## [0.7.0] - 2026-10-15

### Changed

- **Breaking, DCMT:** `DCMT_OP_SET_PID` carries u16 gains x1000 (0 to
  65.535) and a loop selector, and `DCMT_MODULE_VER_MAJOR` is 2 (#22). The
  payload is `[loop:u8][kp1][ki1][kd1][kp2][ki2][kd2]`, each gain u16 LE,
  13 bytes (`DCMT_SET_PID_PAYLOAD_LEN`); it was six u8 gains x10, which
  could not represent DCMT's default gains of 0.15 / 0.01 / 0.01. `loop`
  is `DCMT_PID_LOOP_POSITION` or `DCMT_PID_LOOP_SPEED`, and the other loop
  keeps its gains (feastorg/Slice_DCMT#29). `dcmt_send_set_pid()` takes
  `loop` and six `uint16_t` gains; `dcmt_set_pid_t` has `loop` and
  `kp1_x1000` ... `kd2_x1000`. Firmware rejects a payload whose length is
  not 13 and a `loop` it does not define. A controller built against this
  release refuses major-1 DCMT firmware and an older controller refuses
  major-2 firmware, so DCMT firmware and controller update together:
  - anolis-provider-bread bumps its contracts pin to 0.7.0 and takes the
    new `set_pid` (anolishq/anolis-provider-bread#147);
  - every DCMT board is reflashed with Slice_DCMT built against
    `^0.7.0`. Its `platformio.ini` pins `^0.6.0`, which on 0.x does not
    resolve 0.7.0, so the pin has to change first;
  - a 0.7.0 provider refuses a board that was not reflashed
    (`incompatible_module_major`), and an older provider refuses a
    reflashed one;
  - RLHT boards need no reflash: RLHT stays major 1 and is wire
    compatible both ways. Only `estop_count` needs RLHT firmware that
    advertises `RLHT_CAP_ESTOP_COUNT`.
  RLHT's `SET_PID` and module major are unchanged.
- **Breaking, DCMT:** the GET_STATE reply appends `estop_count` (u8,
  hardware e-stop presses since boot, wrapping at 255) and is 20 bytes
  (`DCMT_STATE_FIXED_LEN`), within the same module major 2
  (feastorg/Slice_RLHT#15). `dcmt_parse_state_payload()` still requires
  the exact length, so it refuses a major-1 19-byte reply.
  `DCMT_STATE_OFF_ESTOP_COUNT` is 19; `dcmt_state_t` and the Python
  `DcmtStateResult` gain `estop_count`.
- `rlht_parse_state_payload()` reads byte 19, when present, as
  `estop_count` (0 when the reply is 19 bytes) and still ignores any byte
  after it. `rlht_state_result_t` and the Python `RlhtStateResult` gain
  `estop_count`.
- `bread_check_module_compat()` checks the module major only (#23). It
  returns 0 when the majors match and -1 when they differ; the minors are
  ignored, so a device at 1.0 checked against an expected 1.1 is now
  compatible (it returned -2). Nothing returns -2 any more, and the
  signature is unchanged. The Python `bread_check_module_compat()` follows.
- The README, `docs/protocol-versioning.md` and `docs/capabilities.md`
  state the compatibility rule: the module major is the wire-compatibility
  number, optional features are caps flags whose absence means the old
  behaviour, and controllers key on the major and the flags, never on the
  minor or patch.

### Added

- `DCMT_CAP_ESTOP_HOLD` (bit 7) for DCMT firmware that holds a hardware
  e-stop the way it holds a latched watchdog trip (feastorg/Slice_DCMT#30):
  brakes set, position setpoints synced to the encoders, motion commands
  and brake releases refused while e-stopped, and nothing moves at the
  release until `SET_BRAKE(0,0)`, setpoints and the mode. Without the bit,
  a release resumes the stored state, as before. Outside
  `DCMT_CAP_BASELINE_FLAGS`; Python exports it and `vectors.json` gains
  the constant.
- `RLHT_CAP_ESTOP_COUNT` (bit 8) and `RLHT_STATE_OFF_ESTOP_COUNT` (19):
  RLHT firmware that advertises the flag appends `estop_count` to its
  19-byte GET_STATE reply. Additive: the RLHT module major stays 1, and
  older controllers ignore the trailing byte as before. Outside
  `RLHT_CAP_BASELINE_FLAGS`.
- `tests/golden_vectors/vectors.json`: every DCMT state record carries
  `estop_count` and is 20 bytes; every RLHT state record gains
  `estop_count` (0, or 170 for the existing one-trailing-byte record);
  three RLHT records add a count of 0, a count of 7 and a byte after the
  count. The Python length-rule test reads the RLHT optional byte.
- `dcmt_parse_set_pid_payload()`: the Slice-side SET_PID parser. It
  requires exactly `DCMT_SET_PID_PAYLOAD_LEN` bytes, where
  `dcmt_set_pid_unpack()` accepts trailing bytes.
- `DCMT_SET_PID_PAYLOAD_LEN`, `DCMT_PID_LOOP_POSITION` (0x01) and
  `DCMT_PID_LOOP_SPEED` (0x02), with their Python equivalents. The Python
  `dcmt_send_set_pid()` takes `loop` and six u16 gains.
- `tests/golden_vectors/vectors.json`: the DCMT `SET_PID` vectors use the
  new layout, the DCMT module major is 2 in the constants and in the
  version vectors built from it, and the new constants are added. No other
  record changes.

## [0.6.0] - 2026-10-05

### Changed

- `rlht_ops.h` and `dcmt_ops.h` declare their type and opcodes once with
  CRUMBS' `CRUMBS_DEFINE_FAMILY` and every payload layout once with
  `CRUMBS_DEFINE_PAYLOAD` (#18). The build now fails on a duplicate
  opcode or a field list that does not sum to its stated size. The bytes
  on the wire are unchanged for every opcode: each `*_send_*` and
  `*_query_*` helper writes the same frame as 0.5.0 and each state parser
  returns the same result for the same payload, and
  `tests/golden_vectors/vectors.json` regenerates without a difference.
- The `*_send_*` wrappers keep their scalar parameters and pack through
  the generated payload structs; their signatures are unchanged.
- `RLHT_TYPE_ID`, `DCMT_TYPE_ID` and the `RLHT_OP_*` / `DCMT_OP_*` opcodes
  are enum constants instead of macros, with the same values. They no
  longer work in `#if`. In C++ each family's constants have their own
  unnamed enum type, so mixing two families now warns where the macros
  did not: `r ? RLHT_TYPE_ID : DCMT_TYPE_ID` and comparing an RLHT
  opcode with a DCMT one raise `-Wenum-compare` (on by default in g++),
  and adding them raises `-Wdeprecated-enum-enum-conversion` in C++20.
- The headers stop with `#error` on CRUMBS older than 0.14.0, whose
  `crumbs_ops.h` lacks the family and payload macros.
- `dcmt_state_result_t` is a typedef of the generated `dcmt_state_t`, with
  the same members in the same order. `DCMT_STATE_OFF_*` and
  `DCMT_STATE_FIXED_LEN` stay, and a test holds them to the field list.
- `rlht_parse_state_payload()` leaves `out` untouched when it rejects a
  payload; it used to fill the fields before the first one that did not
  fit. Return codes and the length rules are unchanged:
  `rlht_parse_state_payload()` ignores trailing bytes and
  `dcmt_parse_state_payload()` requires exactly 19.
- The Python opcode-coverage test reads the opcode list and type of each
  `CRUMBS_DEFINE_FAMILY` as well as `#define`s, so an opcode added to a
  list without a golden vector still fails it.
- Requires CRUMBS 0.14.0 or newer for `crumbs_ops.h` (`library.json`
  `^0.14.0`, `find_package(crumbs 0.14)`), and so C11 or C++11.

### Added

- `BREAD_OP_CLEAR_WATCHDOG_TRIP` (0x7C, empty payload,
  `BREAD_WATCHDOG_CLEAR_TRIP_PAYLOAD_LEN` 0) in `bread_watchdog.h`, so
  re-arming the watchdog and clearing a trip are separate operations
  (feastorg/Slice_DCMT#26). It clears `tripped` and nothing else: it does
  not arm, disarm or change the timeout, and `trip_count` is kept. Sent by
  `dcmt_send_clear_watchdog_trip()` / `rlht_send_clear_watchdog_trip()`.
- Capability flags `DCMT_CAP_CLEAR_WATCHDOG_TRIP` (bit 6) and
  `RLHT_CAP_CLEAR_WATCHDOG_TRIP` (bit 7). Firmware that advertises one
  latches the trip until `BREAD_OP_CLEAR_WATCHDOG_TRIP`, a deliberate
  local operator command on the slice (firmware-defined, not any serial
  input), or a reboot; `BREAD_OP_SET_WATCHDOG` and ordinary frames no
  longer clear it there, and a non-empty CLEAR payload is rejected.
  Firmware without the flag behaves as before: `BREAD_OP_SET_WATCHDOG`
  and any other valid command frame clear the trip, so
  `BREAD_OP_CLEAR_WATCHDOG_TRIP` must not be sent to it. The `tripped`
  documentation in `bread_watchdog.h` says so. Opcode and payload bytes
  are unchanged; `tests/golden_vectors/vectors.json` gains the new
  constants and one send vector per family, and every existing record
  is unchanged.
- **Not purely additive for controllers:** on firmware that advertises
  the new flag, `BREAD_OP_SET_WATCHDOG` no longer clears a trip, so a
  controller that predates the flag (including released
  anolis-provider-bread) cannot clear a trip remotely; only a reboot or
  a local operator command does. Ship the controller release that
  understands the flag with or before such firmware. The capabilities
  Extension Policy records this exception.
- The Python codec exports the new opcode, payload length, flags and
  `dcmt_send_clear_watchdog_trip()` / `rlht_send_clear_watchdog_trip()`.
- Generated payload structs and codecs for Slice firmware to unpack SETs
  and pack replies with: `rlht_set_mode`, `rlht_set_setpoints`,
  `rlht_set_pid`, `rlht_set_periods`, `rlht_set_tc_select`,
  `rlht_set_open_duty`, `rlht_state`, `dcmt_set_open_loop`,
  `dcmt_set_brake`, `dcmt_set_mode`, `dcmt_set_setpoint`, `dcmt_set_pid`
  and `dcmt_state`, each with `_t`, `_wire_size`, `_pack()` and
  `_unpack()`.
- `tests/payload_roundtrip/`: one round-trip test per family. Each SET goes
  through its wrapper onto a fake bus, is checked against the bytes its
  layout comment states and unpacked with the Slice-side `_unpack()`; each
  GET_STATE reply is packed with the Slice-side `_pack()` and read back
  through the getter.
- The compile smoke test also builds as C++11 with `-Wall -Wextra -Werror`
  when a C++ compiler is available.

## [0.5.0] - 2026-10-03

### Added

- Added a pure-Python codec for the contracts (#20) in `bindings/python`,
  distributed as `bread-crumbs-contracts` (import `bread_crumbs_contracts`),
  Python 3.11+, no runtime dependencies. One module per header, named after
  the C helpers: an encoder per `*_send_*` and `*_query_*` helper returning
  the payload bytes, a parser per reply (`rlht_parse_state_payload()`,
  `dcmt_parse_state_payload()`, `bread_caps_parse_payload()`,
  `bread_watchdog_parse_payload()`, `bread_parse_version()`) returning a
  frozen dataclass, and every `#define` constant. Encoders raise
  `ValueError` on out-of-range arguments; each parser applies the length
  rule of its C namesake (`dcmt_parse_state_payload()` and
  `bread_watchdog_parse_payload()` require the exact length, the others
  read a fixed prefix and ignore trailing bytes) until #18 makes the rule
  uniform.
- Added `tests/golden_vectors/gen_vectors.c`, built with the test targets as
  `bread_contracts_gen_vectors`, which calls every C send helper through a
  capturing write function and every C parser on known replies and writes
  the tracked `tests/golden_vectors/vectors.json`. The Python tests check
  every constant, encoder and parser against it, and fail on a header
  opcode or a Python codec function with no vector.
- CI gained a `golden-vectors` job that regenerates `vectors.json` and
  fails on any difference, and a `python` job that runs ruff, pyright and
  pytest through uv.
- Added `bread_crumbs_contracts.__version__`, read from the installed
  distribution's metadata, and a test that holds it equal to the version in
  `library.json`, `library.properties` and `CMakeLists.txt`, so a bump that
  misses one of them fails CI.
- The release workflow now publishes the Python package (#21). On a `v*`
  tag it checks that the tag names the version in `library.json`,
  `library.properties`, `pyproject.toml` and `CMakeLists.txt`, runs the
  Python tests, builds the sdist and the universal wheel with uv and
  attaches them to the GitHub release, publishes them to PyPI through
  Trusted Publishing from the `pypi` environment, and then installs the
  released version from PyPI into a clean environment, imports it and checks
  `__version__`, one encoder and one parser. The README install line is
  `pip install bread-crumbs-contracts`.

### Changed

- CI and release workflows now build against CRUMBS `0.14.0` and linux-wire
  `0.1.3` (the version CRUMBS 0.14.0 builds with) while keeping the public
  package dependency range at `^0.12.0`.

## [0.4.5] - 2026-07-17

### Added

- Added the shared bus-liveness command-watchdog vocabulary (#14,
  feastorg/Slice_DCMT#6, feastorg/Slice_RLHT#5) in `bread_watchdog.h`:
  `BREAD_OP_SET_WATCHDOG` (0x7E, `[timeout_ms:u16]`, 0 = disarm) and
  `BREAD_OP_GET_WATCHDOG` (0x7D,
  `[armed:u8][timeout_ms:u16][tripped:u8][trip_count:u8]`) with
  `bread_watchdog_result_t`, `bread_watchdog_parse_payload()`, and
  `bread_watchdog_build_reply()`. Per-type wrappers
  `dcmt_send_set_watchdog()` / `dcmt_query_watchdog()` /
  `dcmt_get_watchdog()` and the RLHT equivalents, gated by new capability
  flags `DCMT_CAP_CMD_WATCHDOG` (bit 5) and `RLHT_CAP_CMD_WATCHDOG`
  (bit 6). Firmware boots disarmed, so standalone/serial use is
  unaffected; controllers must feature-detect the flag before sending
  `BREAD_OP_SET_WATCHDOG`. GET_STATE layouts are unchanged.

## [0.4.4] - 2026-07-14

### Added

- Added a tracked installed-package consumer smoke fixture and wired CI to use
  it after installing `bread-crumbs-contracts`, CRUMBS, and linux-wire.
- Added `dcmt_parse_state_payload()` and `rlht_parse_state_payload()`, the
  GET_STATE payload parsers previously inlined in `dcmt_get_state()` /
  `rlht_get_state()`. Controllers that run the query round-trip through their
  own transport (retry, locking, configurable delay) can now parse replies
  through the contracts instead of duplicating the wire layout. The `_get_*`
  round-trip helpers delegate to the new parsers with no behavior change.
- Extended the compile smoke test to exercise both state parsers at runtime
  (valid payload round-trip, short-payload and NULL rejection).

## [0.4.3] - 2026-06-11

### Fixed

- Updated bundled Linux controller examples to print the current fixed-layout DCMT state fields (`m1_pwm`, `m2_pwm`, `sp1`, `sp2`, `pos1`, `pos2`, `spd1`, `spd2`) instead of removed `target1`, `target2`, `value1`, and `value2` fields.
- Display sentinel-only DCMT state fields as `n/a` in controller examples when they contain `BREAD_INVALID_I16`.
- Aligned CMake, PlatformIO, and Arduino package metadata on version `0.4.3`.

### Added

- Added a tracked compile/link smoke target for `tests/compile_smoke/smoke.c`.
- Added CI coverage for both bundled Linux controller examples.

### Changed

- CI and release workflows now verify linux-wire and CRUMBS release artifact checksums before extraction.
- CI and release workflows now build against CRUMBS `0.12.4` while keeping the public package dependency range at `^0.12.0`.
- Release workflow now runs the compile/link smoke test before packaging.

## [0.4.2] - 2026-04-20

### Fixed

- Guard `find_package(crumbs)` with `if(NOT TARGET crumbs AND NOT TARGET crumbs::crumbs)` so that consumers using `add_subdirectory` to bring in both CRUMBS and bread-crumbs-contracts (e.g. anolis-provider-bread) no longer fail when the `crumbs` target is already in scope from the parent build.

## [0.4.0] - 2026-03-18

### Added

- `BREAD_INVALID_I16` (`-32768` / `INT16_MIN`) sentinel constant in `bread_caps.h`: protocol-wide encoding for "field not applicable in current mode or build configuration".
- `BREAD_INVALID_U8` (`0xFF`) sentinel for unsigned 8-bit fields.
- `BREAD_IS_VALID_I16(v)` and `BREAD_IS_VALID_U8(v)` helper macros for side-effect-free validity checks.

### Breaking (0.4.0)

- `dcmt_state_result_t` fields renamed and expanded:
  - Removed `target1`, `target2`, `value1`, `value2` (mode-normalized abstraction).
  - Added `m1_pwm`, `m2_pwm`, `sp1`, `sp2`, `pos1`, `pos2`, `spd1`, `spd2` as explicit raw fields matching the wire layout.
  - `sp1`/`sp2` will be `BREAD_INVALID_I16` when `mode == DCMT_MODE_OPEN_LOOP`.
  - `spd1`/`spd2` will be `BREAD_INVALID_I16` unless `mode == DCMT_MODE_CLOSED_SPEED`.
  - Use `BREAD_IS_VALID_I16()` before consuming these fields.
- `dcmt_get_state` parser now performs a direct byte-to-struct copy; mode-branching interpretation removed. Callers are responsible for field validity checks.

## [0.3.0] - 2026-03-18

### Changed

- Replaced docs set with canonical, task-oriented names and rewritten content:
  - `docs/overview.md`
  - `docs/contract-model.md`
  - `docs/capabilities.md`
  - `docs/controller-compatibility.md`
  - `docs/type-ids.md`
  - `docs/protocol-versioning.md`
- Removed legacy planning/policy doc names from `docs/` and aligned README links/layout.
- Updated DCMT capability documentation to reflect additive level semantics:
  - Level 2: closed-position + PID
  - Level 3: Level 2 + closed-speed
- Updated controller compatibility matrix for DCMT MCU performance profiles (classic Nano vs Nano Every).
- Standardized DCMT `GET_STATE` parsing support for fixed-layout payloads via explicit field offsets/length constants.

### Breaking

- Enforced fixed-layout DCMT `GET_STATE` parsing in `dcmt_get_state`; legacy variable-length payload parsing has been removed.

## [0.2.0] - 2026-03-14

### Added (0.2.0)

- Shared capability contract header: `include/bread/bread_caps.h`.
- Canonical `GET_CAPS` contract support in device headers:
  - `dcmt_query_caps` / `dcmt_get_caps`
  - `rlht_query_caps` / `rlht_get_caps`
- Capability constants for DCMT and RLHT (levels + flags).
- Controller examples now expose `caps` commands and capability-aware command gating.

### Breaking (0.2.0)

- Removed generation-scoped include paths from the public API:
  - `include/bread/gen1/*`
  - `include/bread/gen2/*`
  - `include/bread/gen3/*`

### Changed (0.2.0)

- Public include surface is now generation-free and capability-oriented.
- `bread_ops.h` now includes canonical top-level headers:
  - `bread_caps.h`
  - `bread_version_helpers.h`
  - `dcmt_ops.h`
  - `rlht_ops.h`
- README and docs aligned to capability-first model.

## [0.1.0] - 2026-03-10

### Added (0.1.0)

- Initial repository bootstrap.
- Header-only contract layout under `include/bread/`.
- Family include header `bread_ops.h`.
- Device contract headers:
  - `dcmt_ops.h`
  - `rlht_ops.h`
- Shared version parse and compatibility helpers.
- Governance docs for versioning, type IDs, and compatibility policy.
- Package metadata for PlatformIO/Arduino/CMake consumers.
