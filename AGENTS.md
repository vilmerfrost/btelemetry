# Working on btelemetry

Read the README first. Run `blood guide`, `blood guide std`, `blood guide packages`,
`blood guide ffi` and `blood guide list` using Blood 0.0.26. Inspect affected
symbols with `blood show` and check `blood map --hotspots`.

- Keep functions at most 450 lines. Keep host providers in tests. Consumers
  supply their own host, libc and `btelemetry.TelemetrySys`.
- Keep the package grants at Clock, Env and Fs. Limit C11 to the small
  getrusage adapter. No external dependencies or background workers.
- Preserve the nine JSON keys, byte limits, opt-outs, link checks, private
  permissions, one write per record and one backup. Never capture argv.
- Use isolated temporary logs for tests. Update the README and regression
  tests with each behavior or API change. Leave LICENSE intact.
- Check and lint, run all tests plus the release benchmark, scan with bsynth
  and check for private data on both supported targets. Verify a separate
  release consumer with the documented grants before publishing.
