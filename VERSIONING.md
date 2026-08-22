# Release versioning

This repository uses Semantic Versioning and annotated `vX.Y.Z` tags.

- Patch: fixes with unchanged host/U184 protocol contract.
- Minor: backward-compatible UI, diagnostics, or developer-tool capability.
- Major: incompatible UART, profile, recovery, or user-interaction change.

Changing configuration ownership between StickS3 and U184 is a major behavior
change. A release carrying it must use a major version increment.

Release requires a clean Git tree, `tools/release-check.sh`, an annotated tag,
and a GitHub Release containing verified StickS3 `.bin` artifact plus SHA-256.
Do not release from an unverified physical flash.

`v0.1.0` is first independent public release: portrait StickS3 host,
binary-transparent RAK flash bridge, and pinned U184 firmware fork.
