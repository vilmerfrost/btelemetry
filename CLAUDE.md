# btelemetry 0.4.0

Follow [AGENTS.md](AGENTS.md) for Blood 0.0.30 development and verification.
[README.md](README.md) defines the CLI integration, local data and privacy
contract. Keep these documents current together. Never test against live logs.

Preserve optional trace, cache and selftest labels across the writer and both
readers. Exclude selftest and torture runs from production summaries by default
(`selftest_excluded`, `include_selftest`, `only_selftest`). Use only explicit
cold calls for the strict 1000 ms default SLA. Keep `expected_miss` visible in
outcomes and traces and exclude it from errors. Verify both targets and the
500-write benchmark before publishing.
