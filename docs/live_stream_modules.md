# Live stream modules

The host polls `config/stream.live` beside the Windows executable every 250 ms.
The sender pins a validated immutable bundle for one frame. It keeps the socket,
encoder, original rate guard, FEC, and session feedback state across updates.
A missing file at startup uses original sending. A missing or rejected update
leaves the running version alone. Publish Original explicitly to disable pacing.
No Moonlight changes are required.

## Publish from PowerShell

Run from the repository root. Supply `-ConfigDir` for other installations.
The script uses the local info log to verify acceptance, saves the preceding
bundle as `stream.live.previous`, and restores the file if acknowledgement fails.
Rollback swaps the two most recent successful policies. Keep info logging enabled.
Use one publisher at a time. Publishing affects all clients on this host.

```powershell
./tools/stream-live.ps1 -Mode Original
./tools/stream-live.ps1 -Mode Adaptive
./tools/stream-live.ps1 -Bundle ./experiment.live
./tools/stream-live.ps1 -Mode Rollback
```

## Write a bundle

Use UTF-8 text with a short ASCII name on the first line. The publisher adds a
unique suffix for acknowledgement. The following example halves the adaptive
budget, limits batch size, and adds two measurements.

```text
v1 trial
budget_us auto_us 0.5 *
batch packets 3 / 4 max
log on
metric waited_percent waited 100 * sent /
metric insufficient_per_1000_sent insufficient 1000 * sent /
```

Use exactly one of `original` and `budget_us EXPRESSION`. Original keeps the
existing batch size and adds no waits. Omit `batch` in adaptive mode to calculate
it from the new budget. Keep the network lines unchanged for diagnostics-only
updates. Each bundle replaces the complete policy. Lines starting with # are comments.

Expressions use postfix notation. Numbers and inputs push values. Operators
`+ - * / min max >` combine the last two operands. For example,
`level 1 > auto_us 500 if` selects auto_us when level exceeds 1 and 500 otherwise.
Both branches are evaluated. Up to 64 tokens per expression, 16 metrics and
16 KiB per file are accepted. There are no loops, native calls or file operations.

- Network inputs are fps, kbps (negotiated video rate), bytes (encoded frame),
  packets (including parity), level (0–3), auto_us and max_batch. Feedback
  continues to update level even while original sending is selected.
  The spread is capped at 72% of one interval and 12 ms. Invalid arithmetic,
  negative spread or a batch below one restores original scheduling for that frame.
- Diagnostic inputs are sent (final send attempts), failed, dropped (queue),
  reports, missing, insufficient, wait_ms (total optional sleep time), waited
  (frames with sleeps) and skips (bypassed sleeps). Missing and insufficient
  are unknown without client reports. Undefined metrics serialize as null.
  These counters cannot establish phone display FPS or end-to-end latency.

Inspect the stream diagnostics JSON or search sunshine.log for
`Video pacing session=`. A completed five-second window is logged on the next
sending window. Exclude mixed_versions and partial windows when comparing.
`log off` suppresses these summaries while retaining the diagnostics API.
Historical windows retain their formulas. New input sources, native processing
stages and protocol changes still require a host rebuild and restart.
