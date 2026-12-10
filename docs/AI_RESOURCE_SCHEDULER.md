# AI resource-aware task scheduler

The scheduler provides a bounded FIFO admission gate shared by foreground
inference, interactive analysis and heavy background AI work.

## Enforced behavior

- Active work never exceeds the current `max_parallel_tasks` policy.
- Policy reductions do not cancel already-running tasks; they block new starts
  until active work drains below the new limit.
- Heavy background work waits while the governor disallows it.
- Tasks that declare a memory requirement are rejected when the memory budget
  is unknown, zero, or insufficient. Concurrent reservations are accounted
  against the same budget.
- The wait queue is bounded and requests have a caller-supplied timeout.
- RAII leases release task slots and memory reservations on every exit path.

## Integration boundary

The desktop chat generation path acquires a foreground lease before calling
the conversation engine. The lease is released after generation returns.
The scheduler API is reusable by analysis and background-learning modules, but
those modules are not yet wired to this controller-owned instance.

The scheduler does not move an already-loaded model between CPU and GPU. Device
selection remains the responsibility of the inference advisor and the selected
runtime provider. A DirectML device is only eligible when the platform reports
a separately validated GPU compute backend and sufficient available VRAM.

## Safety

No running task is forcibly terminated when pressure rises. New work is
back-pressured instead. Unknown memory telemetry fails closed only for requests
that explicitly require a verified memory budget; ordinary foreground tasks
can still run when no such estimate is available.
