# Changelog Maintenance Rule

For **every** code, schema, or build iteration in this workspace, update [CHANGELOG.md](../../CHANGELOG.md) before finishing the task:

1. Prepend a new dated section (`## YYYY-MM-DD — <Short Title>`) at the top of `CHANGELOG.md` (below the intro paragraph and `---`), keeping entries in reverse chronological order.
2. Include `### Motivation` (when applicable), `### Changes Made` (listing modified files, symbols, and behavior), and `### Verification` (exact commands run and observed results).
3. Only document verified file paths, symbol names, build commands, and test outputs directly observed in the session.
