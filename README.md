# btelemetry 0.2.0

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
Use `finish_with_bytes(span, bytes, code)` to replace the count or
`record_call(tool, cmd, us, bytes, code)` for a premeasured call.
Use zero for unknown output. Token estimates round bytes divided by four up.

## Attribute calls

Set any of these variables for the process that runs the CLI. The recording
functions read them, so the CLI needs no change.

| Variable | JSON key | Example |
|---|---|---|
| `BLOODTOOLS_TELEMETRY_MODEL` | `model` | `gpt-6.3-astra` |
| `BLOODTOOLS_TELEMETRY_ACCOUNT` | `account` | `work` |
| `BLOODTOOLS_TELEMETRY_PROVIDER` | `provider` | `codex` |

A value holds 1 to 32 bytes from `[a-z0-9._-]`. Any other value is dropped, never
repaired, and the call is still recorded. That covers uppercase letters, spaces,
emails, paths, common token prefixes and runs of 20 or more mixed letters and
digits. Use a short nickname for an account. An empty value leaves no key.
For an event that a program writes itself, use `env_attribution()` and
`attribution_label(value)`.

## Local data

```json
{"ts":1798537000,"tool":"bgit","cmd":"commit","project":"my-repo","us":4120,"rss_kb":4208,"out_bytes":184,"est_tokens":46,"exit":0}
{"ts":1798537004,"tool":"bgit","cmd":"log","project":"my-repo","us":950,"rss_kb":4112,"out_bytes":96,"est_tokens":24,"exit":0,"model":"gpt-6.3-astra","account":"work","provider":"codex"}
```

The second line has attribution. Lines from 0.1.0 stay valid. Readers built with
0.1.0 ignore the new keys, but count a line of 256 bytes or more as malformed.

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
- Each event uses one `O_APPEND` write of at most 512 bytes including LF. Valid
  labels always fit. As a safeguard, a longer record first shortens the project,
  then drops the command, provider, account and model. The writer opens
  with `O_NOFOLLOW`, checks for a single-link regular file and enforces mode
  `0600`. It silently skips errors and never retries a short write.
- Before a record would exceed 10 MiB, the writer renames the current file
  over `.1`. There is one backup. The 20 MiB combined limit holds for serial
  writers. With no locks, simultaneous writers can exceed the threshold or
  race during rotation. These logs are best effort.

## Read

```blood
let now = std.sys.Clock.wall().ns / 1000000000
let s = btelemetry.query_stats(btelemetry.default_log_path(), btelemetry.StatsQuery {
    since_ts: .Some(now - btelemetry.parse_duration("6h")?)
    model: "gpt-6.3-astra"
    exclude_tmp: true
    top_n: 10
}, now)
```

`query_stats(path, query, now_ts)` reads both generations. Every `StatsQuery`
field is optional and filters intersect. Readers decode escaped JSON keys before
checking for duplicate fields and wrong value types. A failed decode counts as
one malformed line, even when a filter would exclude the record.

| Field | Selects |
|---|---|
| `days`, `since_ts`, `until_ts` | An inclusive window in Unix seconds. The later start wins. The end defaults to `now_ts`. |
| `tool`, `project`, `model`, `account`, `provider` | Exact names |
| `errors_only` | Calls with a nonzero exit code |
| `exclude_tmp` | Skips projects named `tmp*`, `bmerge-testcopy-*` or `amem-summary-*` |
| `top_n` | The busiest rows of each breakdown. Totals still cover all calls. |

`parse_duration` returns seconds for a whole number with a unit: `s`, `m`, `h`,
`d` or `w`. It fails with `std.Malformed` for zero, a missing unit and overflow.

The summary holds totals, the bytes read, the malformed lines before filtering
and these breakdowns:

| Field | One row per |
|---|---|
| `by_tool`, `by_project` | Tool or project, with latency, RSS, output and tokens. First-seen order unless `top_n` is set. |
| `by_cmd` | Tool and command, with errors and latency |
| `by_error` | Tool and command that failed, with the error rate and the count of each exit code. `errors_only` does not distort the rate. |
| `top_failures` | Tool, command and exit code |
| `by_model`, `by_account` | Model or account, with success and error rates, latency, tokens and shim hit rate. The empty name holds calls without attribution. |

The shim hit rate is the share of calls that Blood answered: calls to `bgit`,
`bcode`, `btest` and `bjq`, direct ones included, against the `bshim` rows that
the bloodtools shims log. A Blood attempt that a shim then retried counts only
as a fallback. The retry must match the attempt's fallback label, project,
model, account and provider within the fallback's time span. For `bgit init`,
only exit 2 or 4 with empty stdout qualifies. Exit 3 qualifies for `bgit add` only.
`tool` and `errors_only` hide one side, so they give `.None`.
Fallback rows without a reason come from old shims and never match an attempt.

Latency uses monotonic microseconds. Peak RSS uses KiB. Percentiles use the
exact nearest rank. Sums saturate at the unsigned limit.

`load_stats(path, days, tool, project, now_ts)` is the 0.1.0 call. It runs
`query_stats` with these filters. Pass zero days for all history and empty
strings for all names. It used to count `bshim` rows with a reason, such as
`git-fallback:status`, as malformed. They now count as calls.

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

Run `blood check`, `blood lint`, `blood test` and `bsynth scan --repo .`.
Use `blood test --release --show-output` for the native RSS sample and the
500-write benchmark. It verifies all records before reporting nanoseconds.
The release target is a median below 50,000 ns.

MIT. See [LICENSE](LICENSE).
