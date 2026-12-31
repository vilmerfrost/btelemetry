# btelemetry 0.4.0

Local CLI telemetry for Blood 0.0.28 on macOS arm64 and Linux x86_64.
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

Set `BLOODTOOLS_TRACE_ID` for the chain and `BLOODTOOLS_PARENT_TOOL` for the
immediate caller. All recording functions read both at write time. Nonempty
span labels take precedence. A tool can also set all four fields.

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

Lines from 0.1.0, 0.2.x and 0.3.0 stay valid. Missing optional fields
default to empty strings. A record with no optional labels emits the exact
bytes of version 0.1.0.

Use constant tool and command names from the CLI dispatcher. **Never pass
argv, flags, paths, output or user input as labels.** Labels accept a lowercase
letter followed by lowercase letters, digits, underscores or hyphens, up to 32
bytes. Invalid commands become empty. Invalid tools skip recording.
Use `""`, `"help"` or `"version"` for calls without a subcommand.

`detect_project(cwd)` uses the nearest directory with a `.git` file or directory,
or the working directory outside Git. Only its last component is kept. It
replaces characters outside ASCII letters, digits, dot, underscore and hyphen
with underscores and limits the result to 64 bytes. Recording omits the home
directory name when run from home. Names containing @ or common credential
patterns are suppressed. A folder name can itself identify a person or contain
sensitive information. Disable recording in such folders.

- Set `BLOODTOOLS_TELEMETRY=0` or `BLOODTOOLS_NO_TELEMETRY=1` to skip recording.
- `default_log_path()` uses `BLOODTOOLS_TELEMETRY_FILE`, then
  `$XDG_CACHE_HOME/bloodtools/telemetry.jsonl`, then
  `$HOME/.cache/bloodtools/telemetry.jsonl`. Use a dedicated file in a trusted
  directory. Parent directory symlinks follow normal OS rules.
- Each event uses one `O_APPEND` write of at most 512 bytes including LF. As a
  safeguard, a longer record first shortens the project, then drops worktree,
  session, handle kind, command, provider, account, parent tool and model in
  order. The trace ID, cache state, outcome and selftest flag stay intact. The writer
  opens with `O_NOFOLLOW`, checks for a single-link regular file and enforces
  mode `0600`. It silently skips errors and never retries a short write.
- Before a record would exceed 10 MiB, the writer renames the current file
  over `.1`. There is one backup. The 20 MiB combined limit holds for serial
  writers. With no locks, simultaneous writers can exceed the threshold or
  race during rotation. These logs are best effort.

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
listed breakdown (`by_model`, `by_account`, `by_provider`, `by_session`, `by_day`, and
`by_outcome`) sums to `total_calls`; when `top_n` is set, each breakdown keeps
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
| `by_cmd` | Tool and command, with errors and latency |
| `by_error` | Tool and command that failed, with the error rate and the count of each exit code. `errors_only` does not distort the rate. |
| `top_failures` | Tool, command and exit code |
| `by_model`, `by_account`, `by_provider`, `by_session` | Model, account, provider, or session, with success and error rates, latency, tokens and shim hit rate. The empty name holds calls without attribution. |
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

Latency uses monotonic microseconds. Peak RSS uses KiB. Percentiles use the
exact nearest rank. Sums saturate at the unsigned limit.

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

## Reset

- `reset_log(path)` removes both generations. It checks both names first.
- `reset_tool(path, tool)` removes the records of one tool.
- `reset_before(path, cutoff_ts)` removes records older than the cutoff.

The last two return the number of removed records. They keep the bytes and order
of all other lines, malformed ones too, and replace each file with one rename and
mode `0600`. Writers take no lock, so an event written in the instant of that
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
