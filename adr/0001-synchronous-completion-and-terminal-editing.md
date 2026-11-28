# 0001. Synchronous completion and terminal editing

## Status

Accepted on development.

## Context and Problem Statement

Clients need Tab completion for commands and application-specific arguments.
Canonical terminal input buffers Tab until Enter, so adding a prefix matcher
alone cannot provide interactive completion. Agora already routes I/O through
Nexus, and its command sets define the available command hierarchy.

## Decision Drivers

- Client providers must handle partial syntax without executing commands.
- Candidate storage and failed-query cleanup need explicit ownership.
- Terminal state must be restored when the REPL returns.
- The completion API must also serve clients with their own input UI.

## Considered Options

- Integrate a complete external line-editing library behind Nexus.
- Own synchronous completion in Agora with a small Nexus terminal-editing scope.

## Decision Outcome

Use the owned completion API and Nexus editing scope. This keeps command
resolution and provider behavior shared between interactive and client-owned
input UIs, while retaining Nexus as the platform boundary.

`AReplConfiguration` enables Tab editing and supplies the optional provider,
borrowed client data, and candidate limit. Queries return an owned opaque
candidate list; every candidate is copied, prefix-filtered, and deduplicated.
Provider failure destroys the entire partial result. Returned views include
the raw token replacement range, and accept incomplete quoted input.

Nexus owns the process-wide POSIX terminal session and a retained descriptor.
Begin disables canonical input, echo, control-key signals, and software flow
control. End restores the saved settings and releases the descriptor. Restore
failures retain state for retry; normal process exit has best-effort cleanup.
Agora scopes editing to each input line and restores original terminal settings
before dispatching an executor. Successful begin/end pairs cover normal input,
cancellation, callback stop, EOF, and error paths.

## Consequences

There is no additional production dependency. Completion providers are
synchronous and cannot mutate the REPL during a query. The initial native
editor supports end-of-line editing and completion, rather than a complete
history/navigation system; an external editor would provide those behaviors
more broadly but introduce another dependency and integration contract.

Interactive editing is initially POSIX-only. Programmatic completion remains
independent of the terminal backend. Piped input is unchanged. Normal return
and normal process exit restore terminal state; clients remain responsible for
pairing cleanup when leaving an editing scope through nonlocal control flow.
