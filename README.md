# btelemetry 0.1.0

Local CLI telemetry for Blood 0.0.26 on macOS arm64 and Linux x86_64.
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

## Local data

```json
{"ts":1798537000,"tool":"bgit","cmd":"commit","project":"my-repo","us":4120,"rss_kb":4208,"out_bytes":184,"est_tokens":46,"exit":0}
```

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
- Each event uses one `O_APPEND` write under 256 bytes including LF. Long
  records shorten the project and may omit the command. The writer opens
  with `O_NOFOLLOW`, checks for a single-link regular file and enforces mode
  `0600`. It silently skips errors and never retries a short write.
- Before a record would exceed 10 MiB, the writer renames the current file
  over `.1`. There is one backup. The 20 MiB combined limit holds for serial
  writers. With no locks, simultaneous writers can exceed the threshold or
  race during rotation. These logs are best effort.

## Read and reset

`load_stats(path, days, tool, project, now_ts)` reads both generations.
Pass Unix seconds, zero days for all history and empty strings for all names.
The time bounds are inclusive. Filters intersect. The summary includes bytes
read and malformed lines before filtering, totals and two sets of groups
in first-seen order. Latency uses monotonic microseconds. Peak RSS uses KiB.
Percentiles use the exact nearest rank. Sums saturate at the unsigned limit.

`reset_log(path)` checks both names before removing either. Missing logs are
fine. Symlinks, multiply linked files and non-files fail with `std.sys.IoError`.

## Verify

Run `blood check`, `blood lint`, `blood test` and `bsynth scan --repo .`.
Use `blood test --release --show-output` for the native RSS sample and the
500-write benchmark. It verifies all records before reporting nanoseconds.
The release target is a median below 50,000 ns.

MIT. See [LICENSE](LICENSE).
