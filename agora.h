#pragma once

#include <nexus.h>

/*
Summary: Agora command registration and synchronous, single-threaded REPL.
Layer: command dispatch above Nexus and Echo.
*/

#ifndef AGORA_COMMAND_MAX_KWARG_COUNT
#  define AGORA_COMMAND_MAX_KWARG_COUNT 16
#endif

#ifndef AGORA_COMMAND_MAX_ARG_COUNT
#  define AGORA_COMMAND_MAX_ARG_COUNT 16
#endif

#ifndef AGORA_COMMAND_MAX_ALIASES
#  define AGORA_COMMAND_MAX_ALIASES 8
#endif

#ifndef AGORA_REPL_MAX_LINE_LENGTH
#  define AGORA_REPL_MAX_LINE_LENGTH 4096
#endif

#if AGORA_COMMAND_MAX_KWARG_COUNT < 1 || AGORA_COMMAND_MAX_KWARG_COUNT > 255
#  error AGORA_COMMAND_MAX_KWARG_COUNT must be between 1 and 255
#endif

#if AGORA_COMMAND_MAX_ARG_COUNT < 1 || AGORA_COMMAND_MAX_ARG_COUNT > 255
#  error AGORA_COMMAND_MAX_ARG_COUNT must be between 1 and 255
#endif

#if AGORA_COMMAND_MAX_ALIASES < 1 || AGORA_COMMAND_MAX_ALIASES > 255
#  error AGORA_COMMAND_MAX_ALIASES must be between 1 and 255
#endif

#if AGORA_REPL_MAX_LINE_LENGTH < 1
#  error AGORA_REPL_MAX_LINE_LENGTH must be positive
#endif

typedef struct ARepl            ARepl;
typedef struct ACommandset      ACommandset;
typedef struct AReplCompletions AReplCompletions;

/*
Summary: borrowed context for a client completion provider.
Description:
  cursor is a byte offset in line. prefix is the decoded current token up
  to cursor, accepting unfinished quotes/escapes. command is the matched leaf
  alias (or first command token), NULL while completing the first word.
  commandset is the set whose aliases can complete the current word, or NULL
  when completing arguments. Providers add full decoded tokens with completion_add.
Ownership: all strings and commandset are borrowed only during the callback.
*/
typedef struct AReplCompletionRequest {
  const char  *line;
  uint_large   cursor;
  const char  *prefix;
  const char  *command;
  ACommandset *commandset;
} AReplCompletionRequest;

/*
Summary: adds client-specific argument or command candidates to completions.
Ownership: request/completions are borrowed for this call; user_data is client-owned.
Errors: return a non-NULL NexusError; propagate completion_add failures.
Thread-safety: synchronous; do not mutate, rerun, or destroy the REPL here.
*/
typedef NexusError *AReplCompletionFn(const AReplCompletionRequest *request, AReplCompletions *completions, void *user_data);

/*
Summary: one decoded completion and the raw token span it replaces in the line.
Description: replacement_end is exclusive; the range is measured in bytes.
Ownership: text is borrowed until the owning completions object is destroyed.
*/
typedef struct AReplCompletion {
  const char *text;
  uint_large  replacement_start;
  uint_large  replacement_end;
} AReplCompletion;

/*
Summary: a color represented by normalized red, green, blue, and alpha channels.
Description:
  Every channel is finite and between zero and one. In REPL presentation,
  zero alpha disables the slot; fractional alpha blends its RGB channels
  against the configuration's opaque color_background.
*/
typedef struct AColor {
  real32 red;
  real32 green;
  real32 blue;
  real32 alpha;
} AColor;

/*
Summary: constructs normalized RGBA; channels outside zero through one assert.
*/
static NEXUS_MAYBE_UNUSED AColor agora_color_rgba_create(real32 red, real32 green, real32 blue, real32 alpha) {
  AColor color;

  NEXUS_PROGRAM_PRECONDITION(red >= 0.0f && red <= 1.0f && green >= 0.0f && green <= 1.0f && blue >= 0.0f && blue <= 1.0f && alpha >= 0.0f &&
                                 alpha <= 1.0f,
                             "Agora color channels must be finite and between zero and one");

  color.red   = red;
  color.green = green;
  color.blue  = blue;
  color.alpha = alpha;

  return color;
}

/*
Summary: constructs opaque normalized RGB; channels outside zero through one assert.
*/
static NEXUS_MAYBE_UNUSED AColor agora_color_rgb_create(real32 red, real32 green, real32 blue) {
  return agora_color_rgba_create(red, green, blue, 1.0f);
}

/*
Summary: constructs HSVA with hue in degrees, saturation/value/alpha normalized.
Returns: the equivalent normalized RGBA color; hue 360 is equivalent to zero.
Errors: non-finite channels, hue outside 0..360, or other channels outside 0..1 assert.
*/
extern AColor agora_color_hsva_create(real32 hue, real32 saturation, real32 value, real32 alpha);

/*
Summary: constructs opaque HSV with hue in degrees and saturation/value normalized.
*/
static NEXUS_MAYBE_UNUSED AColor agora_color_hsv_create(real32 hue, real32 saturation, real32 value) {
  return agora_color_hsva_create(hue, saturation, value, 1.0f);
}

/*
Summary: constructs HSLA with hue in degrees, saturation/lightness/alpha normalized.
Returns: the equivalent normalized RGBA color; hue 360 is equivalent to zero.
Errors: non-finite channels, hue outside 0..360, or other channels outside 0..1 assert.
*/
extern AColor agora_color_hsla_create(real32 hue, real32 saturation, real32 lightness, real32 alpha);

/*
Summary: constructs opaque HSL with hue in degrees and saturation/lightness normalized.
*/
static NEXUS_MAYBE_UNUSED AColor agora_color_hsl_create(real32 hue, real32 saturation, real32 lightness) {
  return agora_color_hsla_create(hue, saturation, lightness, 1.0f);
}

/*
Summary: constructs opaque RGB from a numeric 0xRRGGBB value; higher bits assert.
*/
static NEXUS_MAYBE_UNUSED AColor agora_color_hex_rgb_create(uint32 rgb) {
  NEXUS_PROGRAM_PRECONDITION(rgb <= 0xffffffu, "Agora RGB hex value must fit in 24 bits");

  return agora_color_rgb_create((real32)((rgb >> 16u) & 0xffu) / 255.0f, (real32)((rgb >> 8u) & 0xffu) / 255.0f, (real32)(rgb & 0xffu) / 255.0f);
}

/*
Summary: constructs RGBA from a numeric 0xRRGGBBAA value.
*/
static NEXUS_MAYBE_UNUSED AColor agora_color_hex_rgba_create(uint32 rgba) {
  return agora_color_rgba_create((real32)((rgba >> 24u) & 0xffu) / 255.0f, (real32)((rgba >> 16u) & 0xffu) / 255.0f,
                                 (real32)((rgba >> 8u) & 0xffu) / 255.0f, (real32)(rgba & 0xffu) / 255.0f);
}

/*
Summary: parses RGB, RGBA, RRGGBB, or RRGGBBAA hex, optionally prefixed with #.
Params: text  borrowed, NUL-terminated, case-insensitive hex without whitespace
Ownership: text and output storage are borrowed only for this call.
Errors:
  NULL text/out_color asserts. Invalid lengths or digits return a Nexus
  error and leave out_color unchanged. Missing alpha means fully opaque.
*/
extern NEXUS_NODISCARD NexusError *agora_color_hex_parse(const char *text, AColor *out_color);

/*
Summary: controls whether terminal presentation is automatic, forced, or disabled.
Values:
  AROM_AUTO    prompts require terminal stdin/stdout; colors require a terminal
    on the stream receiving them
  AROM_ALWAYS enables presentation even on redirected streams
  AROM_NEVER  disables presentation
*/
typedef enum AReplOutputMode {
  AROM_AUTO,
  AROM_ALWAYS,
  AROM_NEVER,

  AROM_COUNT
} AReplOutputMode;

/*
Summary: client-owned settings passed to agora_repl_create.
Description:
  Initialize with agora_repl_configuration_initialize, then override fields.
  Colors are AColor values constructed from RGB(A), HSV(A), HSL(A), or hex.
  Alpha zero disables a color slot. Fractional alpha blends against the
  opaque color_background, which represents the client's terminal background.
  Empty prompt text suppresses the prompt entirely.
Ownership:
  Create copies the prompt and settings. completion_user_data remains borrowed
  until the REPL is destroyed; never free it while completion callbacks can run.
*/
typedef struct AReplConfiguration {
  const char     *prompt;
  AReplOutputMode prompt_mode;

  AReplOutputMode color_mode;
  AColor          prompt_color;
  AColor          help_color;
  AColor          error_color;
  AColor          color_background;

  boolean builtin_help_enabled;
  boolean builtin_exit_enabled;

  boolean            tab_completion_enabled;
  uint_large         completion_limit;
  AReplCompletionFn *completion_fn;
  void              *completion_user_data;
} AReplConfiguration;

/*
Summary: initializes configuration with the default prompt and plain output.
Description:
  The prompt is "> ", presentation modes are automatic, color slots are
  disabled, the alpha-compositing background is black, and built-in help/exit
  commands are enabled. Tab editing is disabled; completion_limit defaults to 64.
Errors: NULL configuration is a programmer error (asserts).
*/
static NEXUS_MAYBE_UNUSED void agora_repl_configuration_initialize(AReplConfiguration *configuration) {
  NEXUS_PROGRAM_PRECONDITION(configuration != NULL, "Agora configuration must not be NULL");

  configuration->prompt      = "> ";
  configuration->prompt_mode = AROM_AUTO;

  configuration->color_mode       = AROM_AUTO;
  configuration->prompt_color     = agora_color_rgba_create(0.0f, 0.0f, 0.0f, 0.0f);
  configuration->help_color       = agora_color_rgba_create(0.0f, 0.0f, 0.0f, 0.0f);
  configuration->error_color      = agora_color_rgba_create(0.0f, 0.0f, 0.0f, 0.0f);
  configuration->color_background = agora_color_rgb_create(0.0f, 0.0f, 0.0f);

  configuration->builtin_help_enabled = TRUE;
  configuration->builtin_exit_enabled = TRUE;

  configuration->tab_completion_enabled = FALSE;
  configuration->completion_limit       = 64;
  configuration->completion_fn          = NULL;
  configuration->completion_user_data   = NULL;
}

/*
Summary: a leaf command's alias, positional arguments, and keyword arguments.
Description:
  command is the alias actually used, without parent subcommand names.
  Keyword prefixes are removed. A flag has a NULL value; --key= has an
  empty value. Duplicate keys are rejected; short options are not bundled.
Ownership: all strings are borrowed and valid only during the executor call.
*/
typedef struct AParsedCommand {
  const char *command;

  const char *args[AGORA_COMMAND_MAX_ARG_COUNT];
  uint8       args_count;

  struct {
    const char *key; /* Excludes the prefix like '-' or '--' */
    const char *value;
  } kwargs[AGORA_COMMAND_MAX_KWARG_COUNT];
  uint8 kwargs_count;
} AParsedCommand;

/*
Summary: executes one fully parsed command synchronously.
Ownership: command is borrowed for this call; user_data remains caller-owned.
Errors: return a non-NULL NexusError, including the Nexus success sentinel.
Thread-safety: called on the thread running the REPL; do not destroy or rerun it.
*/
typedef NexusError *ACommandExecutorFn(const AParsedCommand *command, void *user_data);

/*
Summary: registration data for one command and its aliases.
Description:
  A command needs an executor, subcommands, or both. A matching subcommand
  takes precedence over the parent's executor. Invoking a container without
  an executor enters its subcommand set until explicitly swapped away.
Ownership:
  Registration copies aliases and optional help_text. subcommands must be
  owned by the same REPL. user_data is borrowed until REPL destruction.
*/
typedef struct ACommand {
  const char *aliases[AGORA_COMMAND_MAX_ALIASES];
  uint8       aliases_count;

  const char *help_text;

  ACommandset *subcommands;

  void               *user_data;
  ACommandExecutorFn *executor_fn;
} ACommand;

/*
Summary: creates an idle REPL with no command sets using configuration.
Params: configuration  required, fully initialized settings, borrowed for this call
Returns: a new REPL; Nexus allocation failure aborts.
Ownership:
  Copies configuration and its prompt. Caller releases the REPL and all
  its command sets with destroy.
Errors:
  NULL configuration/prompt, invalid presentation modes or color channels,
  a color_background whose alpha is not one, or an invalid completion_limit asserts.
Thread-safety: synchronize REPL operations and Nexus allocator/error-pool use.
*/
extern ARepl *agora_repl_create(const AReplConfiguration *configuration);

/*
Summary: destroys an idle REPL and all registered commands and command sets.
Ownership: invalidates repl and every command set it owns; never frees user_data.
Errors: a NULL or currently running REPL is a programmer error (asserts).
*/
extern void agora_repl_destroy(ARepl *repl);

/*
Summary: collects command aliases, enabled built-ins, and client completions.
Description:
  Resolves nested command sets using complete tokens before cursor. Works
  independently of the terminal and tab_completion_enabled. Prefix matching
  and deduplication apply to automatic and client candidates together.
Params: out_completions  required out; NULL on failure
Ownership: caller destroys a successful result with completion_destroy.
Errors:
  NULL arguments or a foreign command set assert. Invalid cursor/line size,
  completion limits, invalid candidates, or provider errors return Nexus errors.
Thread-safety: serialize access to repl and Nexus allocation/error facilities.
*/
extern NEXUS_NODISCARD NexusError *agora_repl_complete(ARepl *repl, ACommandset *commandset, const char *line, uint_large cursor,
                                                       AReplCompletions **out_completions);

/*
Summary: copies a full decoded candidate if it matches the current prefix.
Description: duplicates and nonmatches are ignored; insertion order is preserved.
Ownership: copies candidate; caller retains its storage.
Errors:
  NULL arguments assert. Control characters, overlong candidates, and exceeding
  the configured completion_limit return errors without adding a candidate.
*/
extern NEXUS_NODISCARD NexusError *agora_repl_completion_add(AReplCompletions *completions, const char *candidate);

/*
Summary: returns the number of candidates; NULL completions asserts.
*/
extern uint_large agora_repl_completion_count_get(const AReplCompletions *completions);

/*
Summary: returns a candidate view; NULL completions or an out-of-range index asserts.
Ownership: text remains owned by completions; never free it separately.
*/
extern AReplCompletion agora_repl_completion_at(const AReplCompletions *completions, uint_large index);

/*
Summary: destroys a completion result and its copied candidates; NULL is accepted.
*/
extern void agora_repl_completion_destroy(AReplCompletions *completions);

/*
Summary: appends a command with unique, case-sensitive aliases to commandset.
Ownership: copies aliases/help; commandset and user_data ownership is unchanged.
Errors:
  NULL commandset, invalid alias counts, NULL/empty/whitespace-containing or
  duplicate aliases, no executor/subcommands, or a subcommand set belonging
  to another REPL is a programmer error (asserts before registration).
Thread-safety: may be called by an executor on its own REPL's thread.
*/
extern void agora_repl_commandset_command_add(ACommandset *commandset, ACommand command);

/*
Summary: creates an empty command set owned by repl without activating it.
Returns: a command set valid until repl is destroyed.
Ownership: repl owns the returned set; caller never frees it separately.
Errors: a NULL repl is a programmer error (asserts).
*/
extern ACommandset *agora_repl_commandset_create(ARepl *repl);

/*
Summary: activates commandset and returns the previously active set, possibly NULL.
Params: commandset  NULL stops the loop after the current executor returns
Returns: the previously active, borrowed command set.
Ownership: all non-NULL sets remain owned by repl.
Errors: NULL repl or a set belonging to another REPL asserts.
Thread-safety: may be called by an executor on its own REPL's thread.
*/
extern ACommandset *agora_repl_commandset_swap(ARepl *repl, ACommandset *commandset);

/*
Summary: reads stdin and dispatches commands until EOF or a NULL command-set swap.
Description:
  Configured prompts/help go to stdout; parse and executor errors go to
  stderr and the loop continues. Input/output failures end the loop. Single/double quotes,
  backslash escapes outside single quotes, -key/--key[=value], and -- are
  supported. A keyword without = consumes the next non-option token as its
  value. Negative numeric tokens are positional. No shell expansion occurs.
  Enabled, unregistered help, exit, and quit are built-ins; registered aliases win.
  Overlong lines and embedded NULs are rejected as whole lines.
  Enabled tab completion uses Nexus's POSIX terminal editing scope only when
  stdin/stdout are terminals. Backspace, Ctrl-U, Ctrl-C, and Ctrl-D edit,
  clear, cancel, and finish input. Piped input keeps its normal line semantics.
Ownership: callback strings are borrowed from this invocation's input buffer.
Errors:
  NULL repl/initial_commandset, a foreign initial set, or recursive run
  asserts. Syntax, argument-limit, lookup, and executor errors are reported
  without invoking an invalid command. Nexus allocation failure aborts.
Thread-safety: synchronous; do not concurrently access repl or standard streams.
*/
extern void agora_repl_run(ARepl *repl, ACommandset *initial_commandset);
