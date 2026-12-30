# btelemetry 0.4.0

Follow [AGENTS.md](AGENTS.md) for Blood 0.0.28 development and verification.
[README.md](README.md) defines the CLI integration, local data and privacy
contract. Keep these documents current together. Never test against live logs.

Preserve optional trace and cache labels across the writer and both readers.
Use only explicit cold calls for the strict 1000 ms default SLA. Keep
`expected_miss` visible in outcomes and traces and exclude it from errors.
Verify both targets and the 500-write benchmark before publishing.
