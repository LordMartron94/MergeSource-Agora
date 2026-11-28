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
make configure
cmake --build build/Debug --target \
    agora_repl_tests agora_repl_configuration_tests \
    agora_color_tests agora_repl_completion_tests
ctest --test-dir build/Debug -R '^agora_(color|repl(_configuration|_completion)?)_tests$' --output-on-failure
```

Linux also provides `agora_repl_terminal_tests`, which drives a pseudo-terminal
and checks completion before Enter and restoration of terminal settings.

```sh
cmake --build build/Debug --target agora_repl_terminal_tests
ctest --test-dir build/Debug -R '^agora_repl_terminal_tests$' --output-on-failure
```

## API lifecycle

1. Initialize an `AReplConfiguration`, set the client's preferences, and create
   an `ARepl` with `agora_repl_create(&configuration)`.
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

## REPL configuration

Configuration is required at creation. Initialize every field with the defaults
before applying client-specific settings:

```c
AReplConfiguration configuration;
ARepl *repl;

agora_repl_configuration_initialize(&configuration);

configuration.prompt = "shield> ";
configuration.prompt_color = agora_color_hsv_create(180.0f, 1.0f, 1.0f);
configuration.help_color = agora_color_hsl_create(120.0f, 1.0f, 0.5f);
configuration.error_color = agora_color_hex_rgb_create(0xff4040u);

repl = agora_repl_create(&configuration);
```

The default prompt is `> `, both presentation modes are `AROM_AUTO`, and color
slots are disabled. The REPL copies the settings and prompt during
creation; the client may then change or release its configuration storage.
Settings remain fixed for that REPL's lifetime.

`prompt_mode` and `color_mode` independently accept:

- `AROM_AUTO`: show prompts when both stdin and stdout are terminals; emit
  colors only when the stream receiving them is a terminal. Redirected stdout
  and stderr are checked independently through Nexus.
- `AROM_ALWAYS`: emit prompts or configured colors even in redirected output.
- `AROM_NEVER`: suppress prompts or coloring regardless of the terminal.

An empty prompt suppresses its text and coloring. Prompt text is literal,
including `%` characters. Prompt, help, and error colors are typed `AColor`
values; Agora handles terminal encoding and resets the style after each colored
output block. Executor output remains under the client's control.

### Color representations

All constructors produce an `AColor` with normalized RGBA channels:

| Representation | API | Input |
| --- | --- | --- |
| RGB / RGBA | `agora_color_rgb_create`, `agora_color_rgba_create` | Channels and alpha in 0..1 |
| HSV / HSVA | `agora_color_hsv_create`, `agora_color_hsva_create` | Hue in 0..360 degrees; other channels in 0..1 |
| HSL / HSLA | `agora_color_hsl_create`, `agora_color_hsla_create` | Hue in 0..360 degrees; other channels in 0..1 |
| Numeric hex | `agora_color_hex_rgb_create`, `agora_color_hex_rgba_create` | `0xRRGGBB` / `0xRRGGBBAA` |
| Hex text | `agora_color_hex_parse` | `#RGB`, `#RGBA`, `#RRGGBB`, `#RRGGBBAA`; optional `#` |

HSV/HSL hue 360 is equivalent to zero. Hex parsing is case-insensitive and
returns a `NexusError *`; invalid input leaves the output color unchanged.

Alpha zero disables an individual presentation color. Partial alpha blends
against `configuration.color_background`, an opaque reference background that
defaults to black. Set it to the terminal background used by the client. For
example, a half-transparent red prompt over blue becomes purple:

```c
configuration.color_background = agora_color_rgb_create(0.0f, 0.0f, 1.0f);
configuration.prompt_color = agora_color_rgba_create(1.0f, 0.0f, 0.0f, 0.5f);
```

Set `builtin_help_enabled` or `builtin_exit_enabled` to `FALSE` to disable
fallback `help` or `exit`/`quit` handling. Those tokens then use ordinary command
lookup, so clients can register their own handlers. Built-in help lists only
the enabled fallback commands that have no registered alias overriding them.

## Tab completion

Enable interactive completion through the configuration passed to create:

```c
AReplConfiguration configuration;
ARepl *repl;

agora_repl_configuration_initialize(&configuration);

configuration.tab_completion_enabled = TRUE;

repl = agora_repl_create(&configuration);
```

Tab completes aliases in the active command set and resolves inline subcommands,
such as `tools bu`. Enabled fallback commands (`help`, `exit`, `quit`) are also
candidates. A unique match is inserted with a trailing space; directory-like
candidates ending in `/` or `\` stay open for further completion. Multiple
matches extend their common prefix. Press Tab again to list remaining choices.
Spaces, quotes, and backslashes in inserted tokens are escaped for Agora's parser.

Clients can supply argument or option completions with a synchronous provider:

```c
static NexusError *client_complete(const AReplCompletionRequest *request,
                                   AReplCompletions *completions, void *user_data) {
  (void)user_data;

  if (request->command != NULL && nexus_strings_string_equals(request->command, "open")) {
    return agora_repl_completion_add(completions, "demo file");
  }

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}
```

Set `configuration.completion_fn = client_complete` before creation. Optional
`completion_user_data` is borrowed for the REPL's lifetime. The request contains
the full input, cursor byte offset, decoded prefix, matched command alias, and
command-set context. Providers add **full decoded tokens**, rather than suffixes;
Agora copies candidates, filters by prefix, and removes duplicates. Providers
return the Nexus success sentinel or propagate a failure from `completion_add`.
They must not mutate or recursively run the REPL during a query.

`completion_limit` defaults to 64 unique matches across automatic and client
candidates. Exceeding it returns an error and discards the partial result.
Candidates containing control characters or exceeding the line limit are
rejected. Provider errors keep the edited line intact and allow another attempt.

For a client-owned input UI, call `agora_repl_complete` directly, regardless of
`tab_completion_enabled`. Iterate results with `agora_repl_completion_count_get`
and `agora_repl_completion_at`, then release them with
`agora_repl_completion_destroy`. Each candidate includes the raw token's byte
range, with an exclusive end. Mid-token cursors and unfinished quotes/escapes
are supported; querying never executes a command.

Interactive editing currently uses POSIX terminals through Nexus and requires
terminal stdin and stdout. Piped input retains its existing line semantics.
Backspace deletes the last character, Ctrl-U clears the line, Ctrl-C cancels it,
and Ctrl-D exits when the line is empty. This initial editor operates at the end
of the line; cursor navigation and history can be implemented by client input
UIs using the completion query API. Original terminal settings are restored
before command executors run and when the REPL exits; Nexus also registers
best-effort cleanup at normal process exit.

See [ADR 0001](adr/0001-synchronous-completion-and-terminal-editing.md) for the
completion ownership and terminal boundary.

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

All input and output use Nexus stdio functions. Prompts and help use stdout;
presentation follows the configuration. Parse/lookup/executor failures are
rendered through Nexus to stderr, then the loop accepts the next line. Invalid commands never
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
