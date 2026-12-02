# Controller Compatibility

## Required Runtime Flow

For each discovered device:

1. Query version (`opcode 0x00`).
2. Query capabilities (`BREAD_OP_GET_CAPS`).
3. Gate optional commands by returned flags.
4. Use baseline fallback if caps query is unavailable.

## Baseline Fallback Policy

If `GET_CAPS` fails:

- map by type ID to baseline capability set,
- disable optional/advanced operations,
- continue only with safe baseline operations.

## Compatibility Matrix (Current)

| Device Profile | Expected Cap Level |
| --- | --- |
| DCMT Gen1 on classic Nano | DCMT level 2 |
| DCMT Gen2 on classic Nano | DCMT level 2 |
| DCMT Gen1 on Nano Every | DCMT level 3 |
| DCMT Gen2 on Nano Every | DCMT level 3 |
| RLHT Gen1 firmware | RLHT level 1 |
| RLHT Gen2 firmware | RLHT level 1 |

Generation mapping is informational only; runtime caps remain authoritative.

## DCMT Module Major 5

Contracts 0.15.0 set `DCMT_MODULE_VER_MAJOR` to 5 (#88). Control modes are
per motor, so one motor can run closed loop while the other stays open loop,
as on a board with one encoder.

- **SET_MODE** (0x03) is 2 bytes, `[mode1:u8][mode2:u8]`. It sets both
  motors in one frame, so `[0][0]` puts the board in open loop in one
  transaction.
  - A motor runs a closed mode only when the firmware has the loop
    (`DCMT_CAP_CLOSED_LOOP_*`) and the motor has an encoder
    (`DCMT_CAP_ENCODER_Mn`).
  - If either motor can't run its mode, the frame is refused and neither
    motor changes: `BREAD_REFUSE_NOT_BUILT`, or
    `BREAD_REFUSE_UNDEFINED_VALUE` for a value that is no `DCMT_MODE_*`.
  - The 1-byte form is refused `BREAD_REFUSE_MALFORMED`.
- **GET_STATE** (0x80) is 20 bytes:
  `[mode1:u8][mode2:u8][flags:u8][m1_pwm:i16][m2_pwm:i16][pos1:i32][pos2:i32][spd1:i16][spd2:i16][estop_count:u8]`.
  `spdN` is valid when `modeN` is `DCMT_MODE_CLOSED_SPEED`, and is
  `BREAD_INVALID_I16` otherwise.
- **SET_OPEN_LOOP** keeps its layout. A motor in a closed mode must be sent
  0. A nonzero PWM for it refuses the frame `BREAD_REFUSE_WRONG_MODE`, and
  neither motor's PWM is applied.
- **Unchanged:**
  - `SET_SETPOINT`, `GET_SETPOINTS`, `SET_PID` and `SET_SPEED_FF`. Both
    motors' setpoints and gains are stored whatever their modes.
  - Holds and faults stay board-wide: an e-stop, a watchdog trip or a
    latched fault brakes both motors and shows in `flags`.

**What a controller has to change.**

- Send two modes to `dcmt_send_set_mode()`.
- Read `mode1` and `mode2` in place of `mode`.
- Offer a motor a closed mode only when its encoder bit is set.

The module major guards the change: a controller built against 0.14.0
refuses major 5 firmware, and one built against 0.15.0 refuses major 4. Move
the controller and every DCMT board together. RLHT is unaffected.

## DCMT Module Major 4

Contracts 0.14.0 set `DCMT_MODULE_VER_MAJOR` to 4 (#73). Encoder positions
and position targets are 32-bit, so a long run no longer pins GET_STATE's
position at ±32767.

- **GET_STATE** (0x80) is 19 bytes:
  `[mode:u8][flags:u8][m1_pwm:i16][m2_pwm:i16][pos1:i32][pos2:i32][spd1:i16][spd2:i16][estop_count:u8]`.
  - `flags` (`DCMT_FLAG_*`) replaces `brakes` and `estop`: ESTOP 0x01,
    BRAKE1 0x02, BRAKE2 0x04, FAULT 0x08. The ESTOP and FAULT bits match
    `RLHT_FLAG_*`.
  - `pos1`/`pos2` are the encoder counts and wrap modulo 2^32. A controller
    that tracks travel over a long run takes the difference between polls
    as `int32_t`.
  - The setpoints moved to GET_SETPOINTS.
- **GET_SETPOINTS** (0x83, through SET_REPLY like GET_STATE) is 12 bytes:
  `[pos_sp1:i32][pos_sp2:i32][spd_sp1:i16][spd_sp2:i16]`.
  - Both loops' stored setpoints, whatever the mode, always valid.
  - That includes the setpoints the firmware moved itself: the hold follow,
    and the zeroing on a fault or hold.
  - The two replies are separate transactions, so a pair is not one
    snapshot. Query GET_SETPOINTS after a command, or after GET_STATE's
    mode or flags change, not at the poll rate.
- **SET_SETPOINT** (0x04) has one form, 9 bytes: `[loop:u8][target1:i32][target2:i32]`.
  - Position targets are ±`DCMT_POSITION_TARGET_MAX` (2^24 − 1) counts.
    Speed targets are ±`DCMT_SPEED_TARGET_MAX` (32767) RPM.
  - Firmware refuses a frame with either target out of range, or with an
    undefined loop, with `BREAD_REFUSE_UNDEFINED_VALUE`, and stores nothing
    for either motor. It refuses any other length with
    `BREAD_REFUSE_MALFORMED`.
  - `dcmt_send_set_setpoint()` takes `loop` in C and in Python.
  - `DCMT_CAP_SETPOINT_LOOP` (bit 9) is retired, not reused.

**Why the position range stops at 2^24.** The firmware's position loop
(DCMotorServo) computes its error in `double`, which is a 32-bit float on
AVR and exact only up to 2^24. Past that the loop cannot settle, and across
the i32 wrap it would drive away. Once an encoder count is past
±`DCMT_POSITION_TARGET_MAX`, no position target can be near the shaft until
the board resets. At 4240 counts/s that is about 66 minutes of running.
A re-zero op is tracked as #84.

**What a controller has to change.**

- Read `flags` in place of `brakes` and `estop`.
- Read setpoints through GET_SETPOINTS.
- Pass `loop` to `dcmt_send_set_setpoint()`.
- Keep position targets inside the range.

A major-1 GET_STATE was also 19 bytes, and `dcmt_state_unpack()` accepts a
longer buffer, so the length alone does not keep an old controller from
misreading the new reply. The guard is the module major: a controller
built against 0.13.0 or earlier refuses major 4 firmware
(`bread_check_module_compat()`), and one built against 0.14.0 refuses
major 3. Move the controller's contracts pin and the DCMT firmware
together. RLHT boards are unaffected.

## DCMT Module Major 3

Contracts 0.13.0 set `DCMT_MODULE_VER_MAJOR` to 3. The DCMT speed loop now
sets PWM directly, as feedforward plus a PI trim, so SET_PID's
`DCMT_PID_LOOP_SPEED` gains are read in new units: `kp` is PWM per RPM of
speed error, `ki` PWM per RPM-second, and `kd` is accepted and ignored. The
13-byte layout is unchanged, and position gains keep their meaning.

A controller built against 0.12.0 or earlier refuses major 3 firmware
(`bread_check_module_compat()`), so speed gains tuned for the old loop
are never sent to the new one. Move the controller's contracts pin and
the DCMT firmware together, and retune the speed gains in the new units;
RLHT boards are unaffected.

## DCMT Speed Feedforward

On firmware that advertises `DCMT_CAP_SPEED_FEEDFORWARD` (only together
with `DCMT_CAP_CLOSED_LOOP_SPEED`), send `DCMT_OP_SET_SPEED_FF` (0x06):
`[static1:u8][rpm_per_pwm1:u16][trim1:u8][static2:u8][rpm_per_pwm2:u16][trim2:u8]`,
8 bytes, one set per motor.

- `static` is PWM, 0 to `DCMT_PWM_MAX`.
- `rpm_per_pwm` is output RPM per PWM step above `static`, x1000 (0 to
  65.535); 0 means no speed term. It is in RPM so a controller can
  calibrate from GET_STATE's speed.
- `trim` bounds the PI trim, in PWM; `DCMT_SPEED_FF_TRIM_UNBOUNDED` (255)
  means no bound.

The values come from an open-loop PWM sweep of each motor and its load.
Firmware applies them to the next speed computation; there is no readback.
With `DCMT_CAP_REFUSES`, a wrong length is refused `BREAD_REFUSE_MALFORMED`
and a build without the speed loop `BREAD_REFUSE_NOT_BUILT`, and nothing is
stored. Until a controller sends SET_SPEED_FF, the speed loop is a plain PI
on PWM.

Without the flag, do not send SET_SPEED_FF.

## DCMT Module Major 2

Contracts 0.7.0 changed the DCMT `SET_PID` layout, appended `estop_count`
to the DCMT GET_STATE reply (20 bytes) and set
`DCMT_MODULE_VER_MAJOR` to 2. A controller built against 0.7.0 or later
refuses DCMT firmware that reports major 1, and one built against an
earlier release refuses firmware that reports major 2
(`bread_check_module_compat()`), so neither sends a `SET_PID` the other
reads in the wrong layout. Update the DCMT firmware and the controller in
the same step:

- the controller moves its contracts pin to 0.7.0 and sends the new
  `SET_PID` (for anolis-provider-bread, anolishq/anolis-provider-bread#147);
- every DCMT board is reflashed with firmware built against `^0.7.0`. A
  `^0.6.0` pin, which Slice_DCMT's `platformio.ini` carries today, does
  not resolve 0.7.0 on 0.x, so the pin changes first;
- until both sides move, the controller refuses the board: a 0.7.0
  controller refuses a board that was not reflashed (anolis-provider-bread
  reports `incompatible_module_major`), and an older controller refuses a
  reflashed one;
- RLHT boards need no reflash. RLHT stays major 1 and is wire compatible
  both ways; only `estop_count` needs RLHT firmware that advertises
  `RLHT_CAP_ESTOP_COUNT`.

## Command Watchdog Trip

What refreshes the watchdog is listed in `include/bread/bread_watchdog.h`. It
counts reads as well as commands: GET_STATE, GET_CAPS, GET_WATCHDOG and the
version read all refresh it, and so does any bare I2C read while one of them
is staged. A second reader on the bus therefore keeps a slice's watchdog fed
after the controller that armed it has stopped.

What clears a latched watchdog trip (`tripped` in the `BREAD_OP_GET_WATCHDOG`
reply) depends on the firmware, and the caps flags say which:

| Flags advertised | `SET_WATCHDOG` clears the trip | `CLEAR_WATCHDOG_TRIP` |
| --- | --- | --- |
| `*_CAP_CMD_WATCHDOG` only | yes (so does any other valid command frame, not a query) | no handler, but the frame clears the trip like any command frame; do not send |
| `*_CAP_CMD_WATCHDOG` and `*_CAP_CLEAR_WATCHDOG_TRIP` | no | clears it |

On firmware with `*_CAP_CLEAR_WATCHDOG_TRIP`, a controller may re-arm with
`BREAD_OP_SET_WATCHDOG` at any time without releasing a hold. Send
`BREAD_OP_CLEAR_WATCHDOG_TRIP` only on an explicit operator request, never
as part of startup, address recovery or re-arming. On firmware without the
flag, re-arming also clears the trip, so a controller cannot keep a trip
latched there.

A trip latches on firmware with the flag even for a controller that does
not know the flag. Such a controller (anolis-provider-bread releases that
predate it, for example) has no remote way to clear the trip: SET_WATCHDOG
no longer does, and it does not send CLEAR_WATCHDOG_TRIP. Only a reboot or
a deliberate local operator command on the slice clears it. Ship the
controller release that understands the flag with or before firmware that
advertises it.

Firmware rejects a `BREAD_OP_CLEAR_WATCHDOG_TRIP` frame with a non-empty
payload and leaves the trip set.

Clearing a trip resumes nothing. To resume on DCMT, send `SET_BRAKE(0,0)`,
then setpoints, then the mode; on RLHT, send setpoints or duties. On DCMT
firmware with `DCMT_CAP_ESTOP_HOLD`, each position setpoint keeps following
its encoder after the clear until that motor's brake is released or a new
setpoint for it arrives, as after an e-stop release.

## Command Lease

On firmware that advertises `*_CAP_WATCHDOG_LEASE`, a controller can arm the
watchdog with the 3-byte `SET_WATCHDOG` and `BREAD_WATCHDOG_FLAG_COMMANDS_ONLY`.
Only the type's actuating commands and `SET_WATCHDOG` then refresh it, so a
state poller that outlives the control path no longer keeps the slice
driving or heating. The control path re-sends `SET_WATCHDOG` as its keepalive,
inside the timeout. Without the flag, send the 2-byte form only: older
firmware reads the first 2 bytes and ignores the flags, so the lease would
silently not apply.

## DCMT Setpoints By Loop

Since module major 4, `SET_SETPOINT` always names its loop
(`DCMT_PID_LOOP_POSITION` or `DCMT_PID_LOOP_SPEED`) and writes only that
loop's setpoints, so both can be loaded before the mode. A switch into
closed-loop speed starts from the speed setpoint. GET_SETPOINTS reads both
loops back.

Under major 3, firmware that advertised `DCMT_CAP_SETPOINT_LOOP` took a
5-byte form with i16 targets and wrote the 4-byte form into the position
setpoints only; without the flag the 4-byte form wrote both, so a position
target became a speed request at the next switch to closed-loop speed.

## DCMT Analog Inputs

On firmware that advertises `DCMT_CAP_INPUTS`, query `DCMT_OP_GET_INPUTS`
(0x81) through SET_REPLY, as GET_STATE. The 10-byte reply
`[valid:u8][bits:u8][p1a:u16][p1b:u16][p2a:u16][p2b:u16]` carries the raw
averaged ADC counts of the two signal pins of each encoder header: port 1
is motor 1's header, port 2 motor 2's.

- Read a pin only when its `DCMT_INPUT_VALID_*` bit is set: the pin is
  built as analog and has a first average. A pin whose bit is clear reads 0.
- Convert with `bits`, the ADC resolution: V = counts × Vref / 2^bits, Vref
  being the board's 5 V supply.
- The terminal-to-pin mapping for each board generation is in the
  Slice_DCMT repository's `docs/hardware-revisions.md`.

Without the flag, do not query GET_INPUTS.

## RLHT Wide Gains

On firmware that advertises `RLHT_CAP_PID_X1000`, send gains with the 12-byte
`SET_PID` (u16 x1000, 0 to 65.535). Without the flag only the 6-byte u8 x10
form (0 to 25.5 in steps of 0.1) exists, and a 12-byte payload would be read
as u8 gains on firmware that does not check the length.

## RLHT Gain Units

`SET_PID`'s gains, in either form, are in milliseconds of relay on-time: kp
in ms per °C of error, ki in ms per (°C·s), kd in ms s per °C. The PID's
output is the on-time, 0 to the relay period, so the same gain is a smaller
share of a longer period. On a 10 s period the x1000 form's largest kp,
65.535, is 0.66 % of the period per °C.

On firmware that advertises `RLHT_CAP_PID_PERCENT`, send gains with
`SET_PID_PCT` (0x07) in percent of the relay period instead: six u16 gains
x100, 0 to 655.35, so kp 25.5 is 25.5 % of the period per °C. The firmware
converts them to ms at the running period, and again when the period
changes. Whichever of `SET_PID` and `SET_PID_PCT` came last sets the gains.
Without the flag, only the ms forms exist.

## RLHT Setpoint Limits

On firmware that advertises `RLHT_CAP_SETPOINT_LIMITS`, `SET_SETPOINTS` is
refused `BREAD_REFUSE_WRONG_MODE` in open loop when either setpoint is above
0, and `BREAD_REFUSE_UNDEFINED_VALUE` above the firmware's ceiling, and
nothing is stored. Switch to closed loop first, then send the setpoint;
closed loop with setpoint 0 is off.

Two setpoints at or below 0 are off. Firmware since Slice_RLHT#97 accepts
them in open loop too, so a "heaters off" frame succeeds in either mode.
Older firmware refuses them `BREAD_REFUSE_WRONG_MODE` in open loop. Both
heaters' targets are already off there, since entering open loop zeroes them
(Slice_RLHT#94), so a controller can treat that refusal of an all-off frame
in open loop as done.

## Latched Faults

On firmware that advertises `DCMT_CAP_FAULTS` or `RLHT_CAP_FAULTS`:

- query `BREAD_OP_GET_FAULTS` for the latched faults (`DCMT_FAULT_*`,
  `RLHT_FAULT_*`); RLHT also sets `RLHT_FLAG_FAULT` in GET_STATE, so the
  regular poll shows that one is latched;
- while any fault is latched, commands that could start motion or heat are
  refused `BREAD_REFUSE_FAULT`, unless an e-stop or watchdog-trip hold reports
  its own reason first;
- send `BREAD_OP_CLEAR_FAULTS` only on an operator's request, after the cause
  is dealt with. It clears every fault and resumes nothing: re-command
  afterwards, as after a watchdog trip.

## DCMT E-stop Hold

On DCMT firmware that advertises `DCMT_CAP_ESTOP_HOLD`, a hardware e-stop
leaves the board as a latched watchdog trip does: both brake flags set
(`DCMT_FLAG_BRAKE1` and `DCMT_FLAG_BRAKE2` in GET_STATE, `brakes` before
module major 4) and the position setpoints at the encoders (GET_SETPOINTS).
Motion commands and brake releases sent while the e-stop is held
(`DCMT_FLAG_ESTOP`) are refused with `BREAD_REFUSE_ESTOP`. After the release nothing moves
until the controller sends `SET_BRAKE(0,0)`, then setpoints, then the
mode, the same sequence that resumes after a watchdog trip is cleared.
Until each brake is released or a new setpoint for that motor arrives, its
position setpoint keeps following its encoder, so a brake release with no
new setpoint holds where the shaft is. A setpoint sent before
`SET_BRAKE(0,0)` ends the follow and stands as sent, so the brake release
drives to it.

On firmware without the flag, releasing the e-stop resumes the stored
mode and setpoints, and commands sent during the hold take effect at the
release. A controller that wants a release to move nothing sends its safe
state while `estop` is set, and cannot act on a press it never polled.

## RLHT E-stop Hold

On RLHT firmware that advertises `RLHT_CAP_ESTOP_HOLD`, a hardware e-stop
leaves the board as a latched watchdog trip does: both setpoints and both
open-loop on-times at 0 and the relays off. `SET_MODE`, `SET_SETPOINTS` and
`SET_OPEN_DUTY` sent while `estop` is set are refused with
`BREAD_REFUSE_ESTOP`. After the release nothing heats until the controller
sends setpoints or duties.

On current firmware without the flag, the press zeroes the same fields, but
setpoints, duties and modes sent during the hold are stored and take
effect at the release. Older RLHT firmware may also carry its PID state
across the hold, so heating can resume from where it was once a setpoint
returns.

## E-stop Wiring

A slice's e-stop may be wired two ways, and with `*_CAP_ESTOP_HOLD` both
end the same way: after a stop, nothing moves or heats until the controller
sends new commands.

- **Signal line.** The e-stop pulls the slice's e-stop input low. The
  firmware holds as above, the e-stop flag is set in GET_STATE
  (`DCMT_FLAG_ESTOP`, `RLHT_FLAG_ESTOP`) and `estop_count`
  advances (on RLHT, with `RLHT_CAP_ESTOP_COUNT`). Some slice hardware may
  also cut actuator power from the same line; on hardware without that
  cut, the firmware hold is the only stop. Check the slice's documentation
  or schematic before relying on a hardware cut.
- **Power cut.** The e-stop removes the supply. The slice reboots into its
  boot state, which moves and heats nothing: DCMT in open loop at PWM 0,
  RLHT at setpoints 0. The firmware sees no press. A slice whose logic stays
  powered from another source, such as USB, sees no stop at all and runs its
  stored commands when actuator power returns, so power the logic from the
  switched supply.

A controller sees a power-cut stop only as a reboot. The most dependable
sign, for a controller that armed the command watchdog, is
`BREAD_OP_GET_WATCHDOG` back in its boot state: disarmed, unless the
firmware is built with `*_WATCHDOG_BOOT_MS`. `estop_count` also restarts
from 0, or from 1 if a signal-wired line is still held at power-up, and
the slice stops answering for the length of the cut. The controller must
not replay commands it sent before the reboot without an operator's
go-ahead.

## E-stop Count

`estop_count` in GET_STATE counts hardware e-stop presses since boot and
wraps at 255. A controller compares it with the previous poll, modulo 256,
to see presses that started and ended between polls; a reboot resets it
to 0. DCMT major 2 and later always carry it. RLHT carries it when
`RLHT_CAP_ESTOP_COUNT` is advertised; without the flag, ignore the parsed
value.

## Refused Commands

CRUMBS 0.16.0's GET_ACK says whether the peripheral applied, refused or
rejected the last command. A slice that declines a SET refuses it with one
of the `BREAD_REFUSE_*` reasons in `bread_refuse.h`. What a controller does
with each:

- `BREAD_REFUSE_MALFORMED`, `BREAD_REFUSE_UNDEFINED_VALUE`,
  `BREAD_REFUSE_UNKNOWN_OP`: the controller built a frame the contract does
  not allow. Resending it will not help. A GET opcode is a query: read it
  through SET_REPLY. Sent as a command frame, it is refused with
  `BREAD_REFUSE_UNKNOWN_OP`.

A slice that declares its family's `type_id` to CRUMBS rejects a command
frame of another type before acting on it, and GET_ACK reports it rejected
(`CRUMBS_ACK_REJECT_TYPE`), not refused. Send commands with the family's
`type_id`, as the builders here do, or `0x00`.
- `BREAD_REFUSE_NOT_BUILT`: the command needs a feature this build leaves
  out. Gate it on the capability flag that names the feature.
- `BREAD_REFUSE_WATCHDOG_TRIP`, `BREAD_REFUSE_ESTOP`: the slice is holding
  its safe state. Clear the trip, or wait for the e-stop release, before
  resending. On firmware with `*_CAP_ESTOP_HOLD`, with both held the
  reason is `BREAD_REFUSE_ESTOP`, since clearing the trip does not lift the
  e-stop hold; firmware without the flag never refuses with
  `BREAD_REFUSE_ESTOP`. A command that only asks
  for the safe value, such as `SET_OPEN_LOOP(0,0)` or `SET_SETPOINTS` 0/0,
  is refused the same way: the slice is already at least that safe, so do
  not retry it.
- `BREAD_REFUSE_WRONG_MODE`: set the mode the command needs first.

A reason from `0x80` up is the family's own; the family header defines it.

Applied means every part of the frame was acted on as sent. Refused does
not mean nothing changed. A frame the firmware can act on in part applies
those parts and is refused with the reason of its first ignored part, in
payload order:

- DCMT SET_BRAKE while a hold is in force engages any brake it names,
  since an engage is always safe, and is refused with the hold's reason
  (`BREAD_REFUSE_WATCHDOG_TRIP`, or `BREAD_REFUSE_ESTOP` on firmware with
  `DCMT_CAP_ESTOP_HOLD`) if it asked for a release.
- RLHT SET_TC_SELECT with one channel other than 1 or 2 sets the other
  channel and is refused with `BREAD_REFUSE_UNDEFINED_VALUE`.
- A field outside its stated range is a value the contract does not
  define, so it is left unchanged and the frame is refused with
  `BREAD_REFUSE_UNDEFINED_VALUE`, while the in-range field beside it still
  applies. The ranges are inclusive: RLHT SET_OPEN_DUTY 0 to
  `RLHT_OPEN_DUTY_MAX_PCT` (100) percent, RLHT SET_PERIODS
  `RLHT_PERIOD_MIN_MS` (100) to `RLHT_PERIOD_MAX_MS` (10000) ms, DCMT
  SET_OPEN_LOOP `-DCMT_PWM_MAX` to `DCMT_PWM_MAX` (255). Firmware without
  the REFUSES flag clamps such a value instead. Check the range before
  sending; the codec's encoders check only the wire type.

After any refusal, read GET_STATE to see what took effect before resending.

Trust "applied" only when GET_CAPS advertises `DCMT_CAP_REFUSES` or
`RLHT_CAP_REFUSES`. Firmware without the flag never refuses: it dispatches
every frame through `on_message`, so GET_ACK reports each one applied,
including commands the firmware ignored. On such firmware, "applied" means
only that the frame arrived, and a controller confirms the effect in
GET_STATE.

## Error Handling Expectations

Controllers should:

- report unsupported commands clearly,
- avoid sending commands behind missing capability flags,
- tolerate unknown capability flags.
