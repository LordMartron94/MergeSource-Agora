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

typedef struct ARepl       ARepl;
typedef struct ACommandset ACommandset;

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
Summary: creates an idle REPL with no command sets.
Returns: a new REPL; Nexus allocation failure aborts.
Ownership: caller releases the REPL and all its command sets with destroy.
Thread-safety: synchronize REPL operations and Nexus allocator/error-pool use.
*/
extern ARepl *agora_repl_create(void);

/*
Summary: destroys an idle REPL and all registered commands and command sets.
Ownership: invalidates repl and every command set it owns; never frees user_data.
Errors: a NULL or currently running REPL is a programmer error (asserts).
*/
extern void agora_repl_destroy(ARepl *repl);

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
  Terminal prompts/help go to stdout; parse and executor errors go to
  stderr and the loop continues. Input/output failures end the loop. Single/double quotes,
  backslash escapes outside single quotes, -key/--key[=value], and -- are
  supported. A keyword without = consumes the next non-option token as its
  value. Negative numeric tokens are positional. No shell expansion occurs.
  Unregistered help, exit, and quit are built-ins; registered aliases win.
  Overlong lines and embedded NULs are rejected as whole lines.
Ownership: callback strings are borrowed from this invocation's input buffer.
Errors:
  NULL repl/initial_commandset, a foreign initial set, or recursive run
  asserts. Syntax, argument-limit, lookup, and executor errors are reported
  without invoking an invalid command. Nexus allocation failure aborts.
Thread-safety: synchronous; do not concurrently access repl or standard streams.
*/
extern void agora_repl_run(ARepl *repl, ACommandset *initial_commandset);
