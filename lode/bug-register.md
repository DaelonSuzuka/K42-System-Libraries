# OS Module Bug Register

Full audit of all .c and .h files completed 2026-05-05. Findings organized by severity.
Fix clear defects during review. Trace downstream effects of shared changes (especially timing), test, and adopt in the active product only.

## Critical

### tasks.c — check_task updates local copy, cooldown never persists
`task_t task = registry.taskList[taskID]` copies by value. `task.lastAttempt` update is lost.
Fix: write back `registry.taskList[taskID] = task` after update, or use pointer.
**Dead code** — no project uses this module. Abandoned in favor of the `attempt_*`
pattern (manual schedule). The header has no declarations. Safe to remove.

### records.c — resolved in the descriptor API
The former ID-based `get_record_address()` returned the first slot on blank EEPROM.
[The lap journal](../records.c) now returns false from `load_record()` without
changing the destination; [host replay](../records_test.c) covers blank media and cuts.
The AT-200ProIIv2 used a private lap journal before adopting this API, not the old
ID implementation. AT-100ProIIv2 at `d2788d9` uses IDs on its older OS pin. Its
inverted data and extra validity byte are not compatible with this format.

## Builder contract

`add_nodes` needs a sentinel-terminated list, including when empty. There is no
source length argument. `print_message` drops requests that leave no space for
`endNode` and resets the builder. See [JUDI](judi.md).

## Low / Code Smell

- judi.c: `find_key` returns 0 on failure — safe by construction (gperf perfect hash + enum layout: keywords at 5+, jsmn types at 0–4, token 0 hash=1 never matches), but ambiguous API
- judi.h: `judi_is_recieving` misspelled (should be receiving) — kept for API stability
- judi.c: `LOG_LEVEL` variable shadows the type name from logging.h
- libs/str_len.c: 70+ lines of commented-out dead code
- hash_function.c: returns -1 from potentially unsigned hash_value_t
- buttons.c: no bounds check on button index
- shell_keys.c: busy-wait in intercept_escape_sequence blocks system
- shell_utils.h: some macros use printf (stdout) instead of sh_print (serial port)

## Resolved

- **JUDI and shell (2026-12-19)** — [framing and idle recovery](judi.md),
  message IDs and float widths corrected. [Host test](../json/json_print_test.c)
  checks nested lists with optional fields. `ver` passes strings, not pointers
  to arrays. The supposed duplicate UART global was a false positive: the UART
  macro declares static instances; AT-200 links both ports together.

- **Shell editing and registration (2026-12-19)** — insert at column 0 wrapped its
  `uint8_t` shift loop; the history head used `(head - 1) % 4`, which only C90 XC8
  folds to 3; the AT-200 dev build registered 21 commands into 20 slots, so `uptime`
  overran `commandList`. Registration is now bounded (24 slots, overridable) and
  reports a dropped command. The guard accepts `SHELL_ENABLED` or `LOGGING_ENABLED`,
  because several products define only the latter. ctype input is cast to
  `unsigned char`. [Host test](../shell/shell_cursor_test.c) covers column-0 insert.

- **[Stopwatch](../stopwatch.c) Timer0 wraps** count 65,536 ticks, not 65,535.
  After stopping and masking Timer0, `us_stopwatch_end()` accounts for one
  pending flag. In MPLAB SIM, counter `0x1234` with one wrap gives `0x11234`
  whether the ISR ran or not. Two unserviced wraps still share a single flag.

- **[serial_port.c](../serial_port.c) `putch`** now calls `uart.tx_char` directly.
  The string workaround (`f1b6061`, 2021) dropped NUL. WREG corruption in
  an older indirect-call trampoline remains a hypothesis; XC8 v2.45 reloads
  WREG before the jump. In MPLAB SIM on the AT-200 development target,
  formatted text and `00 80 FF` arrived intact in the UART2 software ring.
  Both versions produced simulated FIFO warnings. Confirm readable shell
  output on hardware; ring contents do not prove transmission on the wire.

- **SKIP_JUDI_ENUMS guard** — judi.h duplicated `jsmntok_t`/`jsmntype_t` from jsmn.h, with a `#ifndef SKIP_JUDI_ENUMS` guard. Broke on newer XC8 (duplicate struct definitions). Fixed by splitting jsmn into `jsmn_types.h` (types only, no config) + `jsmn.h` (adds parser + functions). judi.h now includes `jsmn_types.h` directly; SKIP_JUDI_ENUMS deleted entirely.
