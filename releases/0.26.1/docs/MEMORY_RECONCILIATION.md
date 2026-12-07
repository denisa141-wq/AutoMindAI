# Memory reconciliation in 0.15.0

The reconciler separates analysis from mutation.

1. `propose()` compares a candidate against confirmed memory records.
2. It returns `Create`, `Duplicate`, or `Update`, with a similarity score and the previous record where applicable.
3. The application displays the proposal to the user.
4. Only an explicit user action may call `commit(..., true, ...)`.
5. Updates are recorded in the append-only revision journal before the current record is replaced.

A duplicate proposal is a successful no-op. An update proposal is rejected if its target
record has changed since the proposal was produced. This prevents a stale dialog from
silently overwriting newer information.

The `Merge` enum value is reserved for a future UI-driven merge. The current module does
not synthesize merged content.
