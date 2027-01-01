# Working on btelemetry 0.5.0

Read the README first. Run `blood guide`, `blood guide std`, `blood guide packages`,
`blood guide ffi` and `blood guide list` using Blood 0.0.30. Inspect affected
symbols with `blood show` and check `blood map --hotspots`.

- Keep functions at most 450 lines. Keep host providers in tests. Consumers
  supply their own host, libc and `btelemetry.TelemetrySys`.
- Keep the package grants at Clock, Env and Fs. Limit C11 to the small
  getrusage adapter. No external dependencies or background workers.
- Preserve the nine JSON keys, the optional keys (`model`, `account`,
  `provider`, `session`, `worktree`, `outcome`, `trace_id`, `parent_tool`,
  `handle_kind`, `cache_state`, `selftest`, `span_id`, `parent_span_id`), byte
  limits (`<= 512`), opt-outs, link checks, private permissions, one write per
  record and one backup. Never capture argv. Lines from 0.1.0, 0.2.x, 0.3.0 and
  0.4.0 must stay readable, and a record without optional fields must keep the
  0.1.0 bytes. Write span IDs only inside a trace.
- Rotate only while holding the `flock` of the open file, and check device,
  inode and size again under it. Never wait for the lock. Keep `LOG_SLACK`
  below the 64 KiB that readers allow past the cap, and `LOG_MARGIN` wide
  enough for many writes at once: one record is too little. After a change, run
  many processes against a nearly full log on both targets. The backup must
  stay a full generation, with no malformed line.
- `safe_project` is the one rule for project names in the writer and both
  readers. Redact an old record and never count it as malformed. Build test
  tokens from parts, so that no source file holds one.
- Skip file calls on `HOME` when the working directory is below it. A home
  directory on a network made each write take milliseconds. Never fold `..` in
  `HOME` as text: after a link it names another directory. Use `Fs.resolve`.
- Exclude selftest, torture, mutation and synthetic temp-fixture runs from
  production summaries by default (`selftest_excluded` in `StatsSummary`,
  `include_selftest` / `only_selftest` in `StatsQuery`,
  `selftest_excluded_notice` for text reports). Preserve `"selftest":true`
  during 512-byte shortening, check `BLOODTOOLS_SELFTEST` / `BTEST_SELFTEST`
  and `cwd` at write time, and never hide real user repositories or generic
  `--exclude-tmp` scratch directories.
- Keep `Outcome.ExpectedMiss` (`expected_miss`) explicit. Never infer a miss
  from exit 1. Preserve its exit code and outcome. Exclude explicit misses
  from all error counts, failure lists and `errors_only`.
- Validate trace and parent labels at write time and on each reader path.
  Keep trace IDs case-sensitive and separate concurrent retry chains.
  Leave unknown cache states empty. Only explicit cold samples enter the SLA.
  Equality misses the threshold (default 1000 ms).
- Keep `--exclude-tmp` and `is_tmp_project` in sync. Match `tmp*`, `.tmp*`,
  `bmerge-testcopy-*`, `amem-summary-*` and `*.blood-tmp-*`. Keep other dot
  directories such as `.github` visible.
- `begin` needs only Clock. Read the environment when recording.
- `own_row` is a fast path. It may refuse a valid line, but must never accept
  one that `cursor_row` refuses. Keep the comparison with a full decode.
- Walk call trees with loops and never with recursion. Any parent links, also
  damaged ones, must give each call exactly once.
- Keep the baseline free of project names and account labels. Each record
  counts once, and a file error must never reach the caller. Never choose
  records by comparing times with the last update: late ones and equal seconds
  get lost. A fold cannot be undone, so `baseline_until` starts from the state
  before the oldest log generation on disk, and the detection window stays out
  of it. Never fold that generation for good while its file is still there. When
  only the newer one is gone, its share goes to `lost`. Write no baseline when
  `is_opted_out`. Raise `BASELINE_VERSION` with the file layout.
- `retry_label` mirrors the retry rules of the bloodtools shims. Change both
  together.
- Use isolated temporary logs for tests. Update the README and regression
  tests with each behavior or API change. Leave LICENSE intact.
- Check and lint, run uncached debug and release tests including the
  500-write median check (<100 µs), scan with bsynth
  and check for private data on both supported targets. Verify a separate
  release consumer with the documented grants before publishing.
