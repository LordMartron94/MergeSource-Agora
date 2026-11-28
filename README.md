# Agora

C library for a synchronous command REPL. Register commands and aliases in
command sets, then read and dispatch input with `agora_repl_run`.
`agora.h` is the public API; `src/a_repl.c` implements the REPL.

## Build

MergeSource discovers this library automatically. From the workspace root:

```sh
make TARGET=agora
```

Consumers include `<agora.h>` and link `Agora::Agora`. Agora builds as a shared
library and propagates the Nexus and Echo targets and their public settings.
Build inside MergeSource, or provide `Nexus::Nexus` and `Echo::Echo` from a parent
CMake project.

Run the REPL tests from the workspace root:

```sh
make TARGET=agora_repl_tests
ctest --test-dir build/Debug -R '^agora_repl_tests$' --output-on-failure
```

## API lifecycle

1. Create an `ARepl` with `agora_repl_create`.
2. Create its command sets with `agora_repl_commandset_create`.
3. Register fully initialized `ACommand` values using
   `agora_repl_commandset_command_add`. Each command needs one or more unique,
   case-sensitive aliases, plus an executor, subcommands, or both.
4. Run with `agora_repl_run(repl, initial_commandset)`.
5. Destroy the idle REPL with `agora_repl_destroy`. This releases every command
   set and registration, including cyclic subcommand graphs.

Registration copies alias and help strings. Executor `user_data` remains owned
by the application. Parsed command strings are borrowed only for the executor
call; copy anything that must survive it. An executor returns a non-NULL
`NexusError *`, including `NEXUS_PROGRAM_ERROR_SUCCESS()` on success.

An executor may register more commands or call
`agora_repl_commandset_swap(repl, next_set)`. Swap returns the previous set;
swapping to `NULL` stops the loop once the executor returns. It must not destroy
or recursively run the active REPL. REPL operations are single-threaded, and
applications must also synchronize access to Nexus allocation/error facilities
and standard streams.

## Commands and input

- `tools build file` resolves nested commands inline. Executors receive the
  leaf alias (`build`) in `AParsedCommand.command` and only the remaining
  positional/keyword arguments.
- Invoking `tools` alone enters its subcommand set if it has no executor.
  Returning to a parent is explicit: register a command that swaps back.
- For a command with both an executor and subcommands, a matching child wins;
  otherwise its executor receives the remaining tokens as arguments.
- Whitespace separates tokens. Single/double quotes preserve whitespace and
  empty strings; quoted/unquoted fragments concatenate. Backslash escapes the
  next character outside single quotes. There is no shell expansion.
- `--name=value`, `--name value`, `-name=value`, and `-name value` supply keyword
  arguments. A bare option takes the next non-option token as its value, or
  stores `NULL` when followed by another option or the end of the line.
  Use `--flag -- positional` to separate a valueless flag from positionals.
- `--empty=` stores an empty string, distinct from a flag. Duplicate keyword
  names and empty names are errors. Short options are not bundled.
- Tokens beginning with a minus followed by a digit, or a dot and digit, are
  treated as negative numeric arguments. `--` makes all following tokens
  positional, including tokens beginning with `-`.
- With no registered alias taking precedence, `help` lists the active set's
  commands and help text, and `exit`/`quit` stop the loop. These built-ins take
  no arguments.

All input and output use Nexus stdio functions. Prompts are shown for terminal
input; prompts and help use stdout. Parse/lookup/executor failures are rendered through
Nexus to stderr, then the loop accepts the next line. Invalid commands never
reach an executor. EOF accepts one final line without a newline. Input/output
failures end the loop; overlong lines and embedded NULs are rejected in full,
including consumption through the next newline. The REPL can be run again
after it stops.

The default limits are 16 positional arguments, 16 keyword arguments, 8 aliases
per command, and 4096 input bytes per line, excluding the newline. The
`AGORA_COMMAND_MAX_*` and `AGORA_REPL_MAX_LINE_LENGTH` macros can override these;
use consistent definitions when compiling Agora and all consumers because the
command limits affect public struct layouts. Count limits must be 1 through 255.

## Development

Work on `development`. Follow the workspace's
[conventions](../../infra/standards/CONVENTIONS.md).
