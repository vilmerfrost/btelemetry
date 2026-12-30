# Working on btelemetry

Read the README first. Run `blood guide`, `blood guide std`, `blood guide packages`,
`blood guide ffi` and `blood guide list` using Blood 0.0.28. Inspect affected
symbols with `blood show` and check `blood map --hotspots`.

- Keep functions at most 450 lines. Keep host providers in tests. Consumers
  supply their own host, libc and `btelemetry.TelemetrySys`.
- Keep the package grants at Clock, Env and Fs. Limit C11 to the small
  getrusage adapter. No external dependencies or background workers.
- Preserve the nine JSON keys, the optional attribution/scope/outcome keys
  (`model`, `account`, `provider`, `session`, `worktree`, `outcome`), byte
  limits (`<= 512`), opt-outs, link checks, private permissions, one write per
  record and one backup. Never capture argv. Lines from 0.1.0 and 0.2.0 must
  stay readable, and a record without optional fields must keep the 0.1.0 bytes.
- Keep `Outcome.ExpectedMiss` (`expected_miss`) explicit. Never infer a miss
  from exit 1. Preserve the exit code and the 0.3.0 outcome labels.
- Keep `--exclude-tmp` and `is_tmp_project` in sync. Match `tmp*`, `.tmp*`,
  `bmerge-testcopy-*`, `amem-summary-*` and `*.blood-tmp-*`. Keep other dot
  directories such as `.github` visible.
- `begin` needs only Clock. Read the environment when recording.
- `own_row` is a fast path. It may refuse a valid line, but must never accept
  one that `cursor_row` refuses. Keep the comparison with a full decode.
- `retry_label` mirrors the retry rules of the bloodtools shims. Change both
  together.
- Use isolated temporary logs for tests. Update the README and regression
  tests with each behavior or API change. Leave LICENSE intact.
- Check and lint, run all tests plus the release benchmark, scan with bsynth
  and check for private data on both supported targets. Verify a separate
  release consumer with the documented grants before publishing.
