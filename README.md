# btelemetry 0.5.0

Local CLI telemetry for Blood 0.0.30 on macOS arm64 and Linux x86_64.
The library uses Blood and one C11 shim for peak RSS. It needs no daemon,
network access or external libraries.

## Connect a CLI

Pin the published commit in `package.blood`, merge the FFI settings with
any existing ones and run `blood pkg lock`.

```blood
deps: [Dep {
    name: "btelemetry"
    source: .Git { url: "https://github.com/vilmerfrost/btelemetry.git", rev: "<full commit SHA>" }
    caps: [.Clock, .Env, .Fs]
    allow_ffi: true
}]
ffi: Ffi {}
```

Supply the host, libc and the native service once at the application boundary.
Blood requires `TelemetrySys` for `peak_rss_kb`. The recording functions also
need `std.os.Libc` for the append flags and single write.

```blood
namespace demo

pub fn main() fails { std.sys.IoError } {
    provide { std.sys.Host, std.os.Libc, btelemetry.TelemetrySys } {
        let span = btelemetry.begin("bgit", "commit")
        btelemetry.emit_out(mut span, "hello") { text => std.sys.Stdio.write_out(text)? }
        btelemetry.finish(span, 0)
    }
}
```

Start once. Finish once on every exit path with the CLI's actual exit code.
`with_span` does both. It records once when the body ends, returns early or fails.

```blood
let rows = btelemetry.with_span("bgit", "log") { span =>
    let found = search()?
    btelemetry.add_out_bytes(mut span, found.len())
    found
}?
```

It returns what the body returns, and needs the last `?` only when the body can fail. A success records exit 0. A failure records exit 1
with outcome `error` and passes on unchanged. Call `set_exit(mut span, code)` or
`set_outcome(mut span, outcome)` in the body to record something else. A process that
exits or traps inside the body records nothing.

Without `with_span`, count the output yourself.
Use `count_str(mut span, text)` or `add_out_bytes(mut span, n)` after a successful
write. The optional `emit_out` callback keeps stdout access with the caller.
Use `finish_with_bytes(span, bytes, code)` to replace the count,
`set_outcome(mut span, outcome)` / `finish_with_outcome(span, code, outcome)` /
`finish_with_bytes_and_outcome(span, bytes, code, outcome)` /
`record_call_with_outcome(tool, cmd, us, bytes, code, outcome)` to record a
bounded outcome (`ok`, `error`, `expected_red`, `expected_miss`, `refused`,
`timeout`, `fallback`),
or `record_call(tool, cmd, us, bytes, code)` for a premeasured call.
Use zero for unknown output. Token estimates round bytes divided by four up.

Use `Outcome.ExpectedMiss` when a lookup finds no value and that is normal.
For example, a caller can record a missing Git configuration key with
`finish_with_outcome(span, 1, .ExpectedMiss)`. This preserves exit code 1.
The `--outcome expected_miss` filter selects only explicitly labeled calls.
A nonzero exit counts as an error unless the event says `expected_miss`.
Misses stay in the call count and outcome breakdown. They count as successes
in success rates and never enter `errors_only`, `by_error` or `top_failures`.

## Connect calls across tools

Before a tool starts another one, it adds `span.child_env_pairs()` to the child's
environment. That links the two calls. `Command.env` replaces the whole environment, so
keep the other variables.

```blood
let pairs = span.child_env_pairs()
let env = ["${p.0}=${p.1}" for p in pairs]
for v in std.sys.Env.vars() {
    if !pairs.any({ p => p.0 == v.0 }) { env.push("${v.0}=${v.1}") }
}
child.env = .Some(move env)
```

The pairs are `BLOODTOOLS_TRACE_ID` for the chain, `BLOODTOOLS_PARENT_TOOL` for the
immediate caller and `BLOODTOOLS_PARENT_SPAN_ID` for the exact call. An inherited trace
goes on. Without one, the call starts a new trace and keeps its ID on the span, so finish
the same span afterwards.

All recording functions read the three variables at write time. Nonempty span labels
take precedence. A tool can also set the fields itself.

```blood
let span = btelemetry.begin("bcode", "search")
btelemetry.with_trace_id(mut span, "Run:42")
btelemetry.with_parent_tool(mut span, "bprep")
btelemetry.with_handle_kind(mut span, "cursor")
btelemetry.with_cache_hit(mut span, false)
btelemetry.finish(span, 0)
```

- `trace_id` preserves case and accepts 1–64 ASCII bytes from
  `[A-Za-z0-9._:-]`. Use `trace_id_label` to validate it. A single dot,
  double dots, paths and common credential patterns are rejected. Long
  mixed alphanumeric runs are rejected except for hexadecimal IDs.
- `span_id` and `parent_span_id` are 8 lowercase hex digits. `begin` makes the first one
  and `with_parent_span_id` can set the second. Both are written only inside a trace.
  The ID is a hash of the command and its start time. Two calls of one command that start
  in the same clock tick get the same ID, and the call tree then also uses `parent_tool`.
- `parent_tool` and `handle_kind` use the 32-byte tool label rules below
  with the same credential checks. Pass a kind such as `prep` or `diff`.
  Never pass handle contents or secrets. Invalid labels are omitted.
- `cache_state` is `cold` for a measured miss and `warm` for a hit. Leave
  it unset when cache state is unknown. The key is then absent. A cache
  miss and a lookup with outcome `expected_miss` are independent.
- `selftest` is written as `"selftest":true` when a call is marked with
  `with_selftest(mut span, true)`, when `BLOODTOOLS_SELFTEST=1` or
  `BTEST_SELFTEST=1` is set, when the command is a torture, mutation, parity
  or selftest runner (`torture-check`, `torture`, `mutate-check`, `selftest`,
  `selftests`, `verify-parity`), or when the working directory sits inside a
  temporary directory (`/tmp`, `/private/tmp`, `/var/folders`, `$TMPDIR`) under
  a known bloodtools synthetic fixture prefix (such as `btest-torture-*`,
  `bbrain-qa*`, `bsynth-torture-*`, or `bsynth-qa*`). Real repositories and
  non-fixture paths (such as `selftest-demo`, `/tmp/bsynth-release-1`, or
  `/tmp/bsynth-v0701/tests/fixtures`) stay visible and omit the key.

## Attribute calls

Set any of these variables for the process that runs the CLI. The recording
functions read them, so the CLI needs no change.

| Variable | JSON key | Example |
|---|---|---|
| `BLOODTOOLS_TELEMETRY_MODEL` | `model` | `claude-opus-5-6` |
| `BLOODTOOLS_TELEMETRY_ACCOUNT` | `account` | `claude-personal` |
| `BLOODTOOLS_TELEMETRY_PROVIDER` | `provider` | `claude` |
| `BLOODTOOLS_TELEMETRY_SESSION` | `session` | `t3-9a374f44` |
| `BLOODTOOLS_TELEMETRY_WORKTREE` | `worktree` | `wt-wave1` |

`attribution_label` (used for model, account, and provider) safely strips one
optional trailing bracket suffix such as `[1m]` or `[high]`, normalizes ASCII
to lowercase, and accepts 1 to 48 bytes from `[a-z0-9._-]` starting with
`[a-z0-9]`. `session_label` and `worktree_label` apply the same lowercase and
length rules without bracket stripping and strictly reject raw filesystem paths.
Any suspicious value — credentials (`sk-*`, `ghp_*`, `AKIA*`, `xox*`, etc.),
emails, paths with `/`, `..`, whitespace, runs of 20+ mixed letters and digits,
or blobs longer than 48 bytes — is rejected to `""` without dropping the event.
An empty value leaves no key. For an event that a program writes itself, use
`env_attribution()`, `attribution_label(value)`, `session_label(value)`,
`worktree_label(value)`, and `outcome_label(value)`.

## Local data

```json
{"ts":1798537000,"tool":"bgit","cmd":"commit","project":"my-repo","us":4120,"rss_kb":4208,"out_bytes":184,"est_tokens":46,"exit":0}
{"ts":1798537004,"tool":"btest","cmd":"pytest","project":"my-repo","us":950,"rss_kb":4112,"out_bytes":96,"est_tokens":24,"exit":1,"model":"claude-opus-5-6","account":"claude-personal","provider":"claude","session":"t3-9a374f44","worktree":"wt-wave1","outcome":"expected_red"}
```

Lines from 0.1.0, 0.2.x, 0.3.0 and 0.4.0 stay valid, and older readers skip the
span keys. Missing optional fields default to empty strings. A record with no optional labels emits the exact
bytes of version 0.1.0.

Use constant tool and command names from the CLI dispatcher. **Never pass
argv, flags, paths, output or user input as labels.** Labels accept a lowercase
letter followed by lowercase letters, digits, underscores or hyphens, up to 32
bytes. Invalid commands become empty. Invalid tools skip recording.
Use `""`, `"help"` or `"version"` for calls without a subcommand.

`detect_project(cwd)` uses the nearest directory with a `.git` file or directory,
or the working directory outside Git. Only its last component is kept. It
replaces characters outside ASCII letters, digits, dot, underscore and hyphen
with underscores and limits the result to 64 bytes.

Recording never writes the last component of `HOME` as a project, whatever its letter
case, trailing slashes, links or `..` parts, also when the home directory is itself a
repository. The file system resolves the path, so `link/..` means the parent of the target. A
project with the same name as the home directory is hidden too. `detect_project` cannot
read `HOME`, so a program that calls it must make that check itself.

Names with @, a token prefix at the start of a word (`sk-`, `ghp_`, `glpat-`, `npm_`,
`xox`, `AKIA` and others, in any letter case) or a run of 20 or more mixed letters and
digits are suppressed. A scratch or fixture name keeps the part before such a run, so the
`exclude_tmp` and selftest rules still work. Readers apply the same rule to records from
older versions and keep the rest of the record. A folder name can still identify a person
or contain sensitive information. Disable recording in such folders.

- Set `BTELEMETRY_OFF=1`, `BLOODTOOLS_TELEMETRY=0` or `BLOODTOOLS_NO_TELEMETRY=1` to
  skip recording. Then no baseline file is written either.
- `default_log_path()` uses `BLOODTOOLS_TELEMETRY_FILE`, then
  `$XDG_CACHE_HOME/bloodtools/telemetry.jsonl`, then
  `$HOME/.cache/bloodtools/telemetry.jsonl`. Use a dedicated file in a trusted
  directory. Parent directory symlinks follow normal OS rules.
- Each event uses one `O_APPEND` write of at most 512 bytes including LF. As a
  safeguard, a longer record first shortens the project, then drops worktree,
  session, handle kind, command, provider, account, parent tool and model in
  order. The trace ID, span IDs, cache state, outcome and selftest flag stay intact. The writer
  opens with `O_NOFOLLOW`, checks for a single-link regular file and enforces
  mode `0600`. It silently skips errors and never retries a short write.
- Before a record would exceed 10 MiB, the writer renames the current file
  over `.1`. There is one backup. The writer first takes a non-blocking `flock` on the
  open file and checks that the path still names that file and that it is still full. So
  one writer rotates, and a late one cannot replace the full backup with a new log.
- A writer that finds the lock taken does not wait. It appends to the full file until that
  is 16 KiB past the limit, and then drops the record. Appends take no lock, so parallel
  writers can pass that mark together. The other 16 KiB hold 32 of the longest records, which
  keeps the file within 32 KiB past the limit.
- On a filesystem without `flock`, rotation works without it and can race. Versions
  before 0.5.0 do not take the lock, so one old tool on the same log can still lose the
  backup. Update all tools that share a log. These logs are best effort.

## Read

```blood
let now = std.sys.Clock.wall().ns / 1000000000
let w = btelemetry.parse_window("24h", "", now)?
let s = btelemetry.query_stats(btelemetry.default_log_path(), btelemetry.StatsQuery {
    since_ts: .Some(w.since_ts)
    until_ts: .Some(w.until_ts)
    model: "claude-opus-5-6"
    exclude_tmp: true
    top_n: 10
}, now)
```

`query_stats(path, query, now_ts)` reads both generations once over one frozen
inclusive `[since, until]` window. When `top_n` is `0` (unrestricted), each
listed breakdown (`by_model`, `by_account`, `by_provider`, `by_session`, `by_worktree`,
`by_day`, and `by_outcome`) sums to `total_calls`; when `top_n` is set, each breakdown keeps
at most `top_n` rows while `total_calls` still covers all matched calls. Every
`StatsQuery` field is optional and filters intersect.
Readers decode escaped JSON keys before checking for duplicate fields and wrong
value types. A failed decode counts as one malformed line, even when a filter
would exclude the record.

| Field | Selects |
|---|---|
| `days`, `since_ts`, `until_ts` | An inclusive window in Unix seconds. The later start wins. The end defaults to `now_ts`. |
| `tool`, `project`, `model`, `account`, `provider`, `session`, `worktree` | Exact names |
| `kind` | Coarse class: `"tool"`, `"shim"`, or `"fallback"` |
| `outcome` | Exact outcome label, such as `"expected_miss"`. Records without a label still use `ok`, `error` or `fallback`. |
| `trace_id` | Exact case-sensitive chain ID |
| `cold_only`, `warm_only` | Only explicitly cold or warm calls. Setting both selects no calls. |
| `sla_threshold_ms` | Strict upper bound in whole milliseconds, default 1000. Changes the cold counts without filtering calls. |
| `errors_only` | Nonzero exits except explicit `expected_miss` |
| `exclude_tmp` | `--exclude-tmp` skips names starting with `tmp`, `.tmp`, `bmerge-testcopy-` or `amem-summary-`, and names containing `.blood-tmp-`. Other dot directories such as `.demo` stay visible. |
| `include_selftest` | `--include-selftest` includes selftest, torture, mutation and synthetic fixture events that are excluded from production summaries by default. |
| `only_selftest` | `--only-selftest` selects only selftest, torture, mutation and synthetic fixture events (overrides `include_selftest`). |
| `top_n` | The busiest rows of each breakdown (`by_day` keeps the most recent days). Totals still cover all calls. |

`parse_duration` returns seconds for a whole number with a unit: `s`, `m`, `h`,
`d` or `w`. `parse_timestamp(text, now_ts)` accepts relative durations, RFC3339
UTC/offset timestamps, UTC `YYYY-MM-DD` dates, or nonnegative Unix seconds.
`parse_window(since, until, now_ts)` validates and returns a frozen `TimeWindow`.
`utc_day_string(ts)` formats Unix seconds as UTC `YYYY-MM-DD`.

The summary holds totals, the resolved frozen window (`window_since_ts`,
`window_until_ts`), the bytes read, the malformed lines before filtering,
the excluded selftest/torture count (`selftest_excluded`) and these breakdowns:

| Field | One row per |
|---|---|
| `by_tool`, `by_project` | Tool or project, with latency, RSS, output and tokens. First-seen order unless `top_n` is set. |
| `by_cmd` | Tool and command, with errors, latency, RSS, output, tokens and `fallbacks` |
| `by_error` | Tool and command that failed, with the error rate and the count of each exit code. `errors_only` does not distort the rate. |
| `top_failures` | Tool, command and exit code |
| `by_model`, `by_account`, `by_provider`, `by_session`, `by_worktree` | Model, account, provider, session, or worktree, with success and error rates, latency, tokens and shim hit rate. The empty name holds calls without attribution. |
| `by_day` | UTC calendar day (`YYYY-MM-DD`) in chronological order, with latency, error rate, tokens and shim hit rate |
| `by_outcome` | Effective outcome with call share and latency |
| `by_trace` | Nonempty `trace_id`, with `calls`, distinct `tools` in first-seen order, `total_us`, `total_ms`, `errors` and `expected_miss` |

Trace rows sort by descending calls, then ID. They sum call durations.
Concurrent or nested calls can overlap. Untraced calls remain in the totals.

For the cold SLA, read `cold_under`, `cold_over`, `cold_under_pct` and
`cold_over_pct` on each tool or project. Only matched cold calls enter the
denominator. Both percentages are zero with no cold samples. At the default
`sla_threshold_ms`, 999,999 µs passes and 1,000,000 µs counts as over.
Use `StatsQuery { cold_only: true, kind: "tool" }` to see cold tool latency
without shim and fallback rows.

The shim hit rate is the share of calls that Blood answered: calls to `bgit`,
`bcode`, `btest` and `bjq`, direct ones included, against the `bshim` rows that
the bloodtools shims log. A Blood attempt that a shim then retried counts only
as a fallback. The retry must match the attempt's fallback label, project,
model, account, provider, session and trace ID within the fallback's time span.
`tool`, `kind`, `outcome`, `cold_only`, `warm_only` and `errors_only` can
hide one side, so they give `.None`.
Fallback rows without a reason come from old shims and never match an attempt.

`fallbacks` on a tool, project or command counts the calls that ended in a stock tool: the
shims' own rows, the Blood attempts that they retried, and calls with outcome `fallback`.

Latency uses monotonic microseconds. Peak RSS uses KiB. Percentiles (`p50_us`, `p95_us`
and `p99_us`) use the exact nearest rank. With fewer than 100 calls `p99_us` is the
slowest call. Sums saturate at the unsigned limit.

Use `selftest_excluded_notice(summary.selftest_excluded)` to render the
transparent count line in text reports (`(N selftest/torture events excluded;
pass --include-selftest to include)`, or `""` when zero). `StatsSummary`
serializes `selftest_excluded` directly in JSON via `std.json.encode`. Use
`is_selftest_event(event)`, `is_selftest_cmd(cmd)`,
`is_selftest_project(project)`, `is_selftest_path(path)` and `env_selftest()`
to share the exact classification across consumers. Real repositories and
non-fixture worktrees (such as `/tmp/bsynth-v0701`) remain visible.

`load_stats(path, days, tool, project, now_ts)` is the 0.1.0 call. It runs
`query_stats` with these filters. Pass zero days for all history and empty
strings for all names.

## Compare two windows

```blood
let d = btelemetry.compare_windows(path,
    btelemetry.StatsQuery { until_ts: .Some(release_ts) },
    btelemetry.StatsQuery { since_ts: .Some(release_ts + 1) })
```

`by_cmd` and `by_tool` hold a `baseline`, `current`, `change` and `change_pct` for
`p50_us`, `p95_us`, `p99_us`, `p50_rss_kb`, `error_rate_pct`, `tokens_per_call` and
`fallback_rate_pct`. Each has a `breach` flag, and rows with a breach come first.
`breaches` counts the commands with one.

By default latency, RSS and tokens must rise by 25% and by 1 ms, 1 MiB or 50 tokens.
Rates must rise by 5 percentage points. Each window needs 5 calls, and 100 for `p99_us`.
`compare_windows_at(path, baseline, current, limits, now_ts)` takes your own `DeltaLimits`.

## Pulse: call trees and anomalies

`build_turn_flamegraph(path, trace_id, now_ts)` rebuilds one trace as a call tree.
`build_flamegraphs(path, query, now_ts)` does it for every trace in a window, slowest
first. Encode a `TurnFlamegraph` with `std.json.encode`, or draw it with
`render_flamegraph(graph)`:

```text
trace T  wall 500.0ms  calls 6  errors 1  peak 40.0MB  tokens 110
cold 1 (+0us)  fallback 0 (0us)  orphans 0
*broute plan  500.0ms (self 100.0ms)  100% ##########  2.0MB  100tok
`- *bcomp run  400.0ms (self 100.0ms)  80% #########  2.0MB  2tok
   |- bcode search  30.0ms (self 30.0ms)  6% #  40.0MB  2tok  cold
   |- *bgit commit  250.0ms (self 50.0ms)  50% ######  2.0MB  2tok
   |  `- *btest run  200.0ms (self 200.0ms)  40% #####  2.0MB  2tok  exit 1
   `- bmerge apply  20.0ms (self 20.0ms)  4% #  2.0MB  2tok
critical broute plan > bcomp run > bgit commit > btest run
```

- `*` marks the critical path: the slowest root, then the slowest child at each level.
- `child_us` sums the direct children and can pass `total_us` when they ran in parallel.
  `self_us` is the rest, never below zero.
- A call whose named parent is not in the log is an `orphan` and becomes a root. A record
  without a parent span links by tool name and time, and its node says `inferred`.
- `cold_penalty_us` is the extra time of cold calls over the mean warm call of the same
  command in the window. All warm calls weigh the same. It is zero without a warm call to
  compare with.
- `fallback_tax_us` is the time in calls that ended in a stock tool.
- `wall_us` is exact for one root. With several it is an estimate, because records hold
  whole seconds.
- The window, `trace_id` and the selftest rules choose records. Every other filter
  chooses whole turns with a matching call, so a tree never loses its parents.

`detect_anomalies(path, window_s, now_ts)` compares the last seconds with everything
before them. It returns each command whose mean time, RSS or tokens, or whose error or
fallback rate, is more than three standard deviations worse. Each `PulseAnomaly` has a
`metric`, `severity` (`critical` from six deviations), `baseline`, `observed`, `z` and a
`hint` about the likely cause.

- The baseline is `telemetry.jsonl.baseline.json` beside `telemetry.jsonl`, with mode `0600`.
  `baseline_path(path)` adds `.baseline.json` to the full name, so two logs never share one.
  It holds tool and command names, counts, means and variances, and the device, inode, size
  and a hash of the log files that it has read. Both functions that use it bring it up to
  date, and no process runs in between.
- The window never counts as normal, also when `update_baseline` already added its records.
  The file keeps the state from before each generation of the log, and detection reads the
  records up to the window again. Only records that two rotations removed stay in for good.
- When the newer log is emptied or removed while the backup stays, detection still reads the
  backup again. The file keeps the means of the lost records apart. They count as history for
  a command once its last call is older than the window.
- `update_baseline(path, until_ts)` adds new records up to that second. Each counts once,
  also when it arrives late or shares its second with others. Pass a second that is already
  over. An earlier second than last time takes nothing out.
- A log with other bytes than before, for example one that was emptied in place, is a new
  log. Its records are added to the history. The hash covers every byte read, so a rewrite
  in the middle that keeps the length shows as well.
- With recording switched off, `update_baseline` does nothing and returns the stored baseline.
  `detect_anomalies` still answers, and writes no file. Both need `std.sys.Env` for this.
- Old samples fade after 500 calls. One extreme call counts as four deviations at most.
- A command needs 20 baseline calls. A rate alarm also needs 3 bad calls. The deviation is
  at least 10% of the mean for time and tokens, 5% for RSS, and 500 µs, 512 KiB or 16
  tokens, so a command without noise does not alarm on a small change.
- A missing, damaged or stale file, such as one without entries, is rebuilt from the log.
  Without a file that can be written, the history is only as long as the log. Nothing here
  fails.

`flamegraphs_of(events)`, `fold_baseline(mut baseline, events)` and
`anomalies_of(baseline, events)` do the same work on events in memory.

## Reset

- `reset_log(path)` removes both generations and the baseline. It checks all names first.
- `reset_tool(path, tool)` removes the records of one tool.
- `reset_before(path, cutoff_ts)` removes records older than the cutoff.

The last two return the number of removed records. They keep the bytes and order
of all other lines, malformed ones too, and replace each file with one rename and
mode `0600`. If they removed a record, they also remove the baseline, and the next update
rebuilds it. Appends take no lock, so an event written in the instant of that
rename can be lost. A log that keeps being replaced fails after eight attempts.

Missing logs are fine. Symlinks, multiply linked files and non-files fail with
`std.sys.IoError`.

## Verify

On macOS arm64 and Linux x86_64 run `blood check`, `blood lint`,
`BLOOD_NO_VERDICT_CACHE=1 blood test`,
`BLOOD_NO_VERDICT_CACHE=1 blood test --release` and `bsynth scan --repo . --json`.
On macOS also run `blint check --repo . --pack blood --json` and
`blint check --repo . --pack docs --json`. Add `--show-output` to the tests for
the native RSS sample and the 500-write benchmark. It checks the correlated
records and requires a median below 100 µs. The release goal is below 50 µs.

MIT. See [LICENSE](LICENSE).
