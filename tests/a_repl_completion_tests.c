#include <stdlib.h>

#include <nexus.h>

#include "../agora.h"

#define AGORA_CHECK(condition) completion_test_check((boolean)(condition), #condition, __LINE__)

typedef struct ACompletionTestState {
  boolean      fail;
  unsigned int calls;
} ACompletionTestState;

static void completion_test_check(boolean condition, const char *expression, int line) {
  if (!condition) {
    (void)nexus_stdio_stderr_write_formatted("Agora completion test failed at line %d: %s\n", line, expression);
    exit(1);
  }
}

static NexusError *completion_test_execute(const AParsedCommand *command, void *user_data) {
  (void)command;
  (void)user_data;

  AGORA_CHECK(FALSE);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}

static void completion_test_add(ACommandset *commands, const char *alias, ACommandset *children) {
  ACommand command;

  nexus_memory_bytes_clear(&command, NEXUS_SIZEOF(command));
  command.aliases[0]    = alias;
  command.aliases_count = 1;
  command.subcommands   = children;
  command.executor_fn   = completion_test_execute;

  agora_repl_commandset_command_add(commands, command);
}

static NexusError *completion_test_provider(const AReplCompletionRequest *request, AReplCompletions *completions, void *user_data) {
  ACompletionTestState *state;
  NexusError           *error;
  char                  candidate[] = "demo file";

  state = (ACompletionTestState *)user_data;
  state->calls++;

  AGORA_CHECK(request->cursor <= nexus_strings_string_length_get(request->line));

  if (request->command == NULL) {
    return agora_repl_completion_add(completions, "hello");
  }

  if (nexus_strings_string_equals(request->command, "bad")) {
    return agora_repl_completion_add(completions, "unsafe\nvalue");
  }

  if (nexus_strings_string_equals(request->command, "empty")) {
    return agora_repl_completion_add(completions, "");
  }

  if (!nexus_strings_string_equals(request->command, "open")) {
    return NEXUS_PROGRAM_ERROR_SUCCESS();
  }

  AGORA_CHECK(request->commandset == NULL);

  error        = agora_repl_completion_add(completions, candidate);
  candidate[0] = 'x';

  if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    return error;
  }

  if (state->fail) {
    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_NEXUS_PRECONDITION_VIOLATION, "%s", "Expected completion failure");
  }

  error = agora_repl_completion_add(completions, "demo file");

  if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    error = agora_repl_completion_add(completions, "delta\\path");
  }

  if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    error = agora_repl_completion_add(completions, "demo \"quote\"");
  }

  return error;
}

static AReplCompletions *completion_test_query(ARepl *repl, ACommandset *commands, const char *line, uint_large cursor, uint_large count) {
  AReplCompletions *completions;
  NexusError       *error;

  error = agora_repl_complete(repl, commands, line, cursor, &completions);

  AGORA_CHECK(error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);
  AGORA_CHECK(completions != NULL);
  AGORA_CHECK(agora_repl_completion_count_get(completions) == count);

  return completions;
}

int main(void) {
  AReplConfiguration   configuration;
  ACompletionTestState state;
  ARepl               *repl;
  ARepl               *limited;
  ARepl               *disabled;
  ACommandset         *root;
  ACommandset         *children;
  ACommandset         *other;
  AReplCompletions    *completions;
  AReplCompletion      completion;
  NexusError          *error;
  char                 leaks[1024];
  const char          *quoted_line  = "open \"demo f";
  const char          *escaped_line = "open demo\\ f";

  state.fail  = FALSE;
  state.calls = 0;
  agora_repl_configuration_initialize(&configuration);
  configuration.completion_fn        = completion_test_provider;
  configuration.completion_user_data = &state;

  repl     = agora_repl_create(&configuration);
  root     = agora_repl_commandset_create(repl);
  children = agora_repl_commandset_create(repl);

  completion_test_add(root, "hello", NULL);
  completion_test_add(root, "halt", NULL);
  completion_test_add(root, "help", NULL);
  completion_test_add(root, "tools", children);
  completion_test_add(root, "open", NULL);
  completion_test_add(root, "bad", NULL);
  completion_test_add(root, "empty", NULL);
  completion_test_add(children, "build", NULL);
  completion_test_add(children, "bundle", NULL);

  completions = completion_test_query(repl, root, "he", 2, 2);
  completion  = agora_repl_completion_at(completions, 0);

  AGORA_CHECK(nexus_strings_string_equals(completion.text, "hello"));
  AGORA_CHECK(completion.replacement_start == 0 && completion.replacement_end == 2);

  agora_repl_completion_destroy(completions);
  completions = completion_test_query(repl, root, "tools bu", 8, 2);
  completion  = agora_repl_completion_at(completions, 0);

  AGORA_CHECK(nexus_strings_string_equals(completion.text, "build"));
  AGORA_CHECK(completion.replacement_start == 6 && completion.replacement_end == 8);

  agora_repl_completion_destroy(completions);
  completions = completion_test_query(repl, children, "bu", 2, 2);
  agora_repl_completion_destroy(completions);
  completions = completion_test_query(repl, root, "\"he", 3, 2);
  agora_repl_completion_destroy(completions);
  completions = completion_test_query(repl, root, "tools \"bu", 9, 2);
  agora_repl_completion_destroy(completions);
  completions = completion_test_query(repl, root, "tools build ", 12, 0);
  agora_repl_completion_destroy(completions);

  completions = completion_test_query(repl, root, "open de", 7, 3);
  completion  = agora_repl_completion_at(completions, 0);

  AGORA_CHECK(nexus_strings_string_equals(completion.text, "demo file"));

  agora_repl_completion_destroy(completions);
  completions = completion_test_query(repl, root, "open dexxx tail", 7, 3);
  completion  = agora_repl_completion_at(completions, 0);

  AGORA_CHECK(completion.replacement_start == 5 && completion.replacement_end == 10);

  agora_repl_completion_destroy(completions);
  completions = completion_test_query(repl, root, quoted_line, (uint_large)nexus_strings_string_length_get(quoted_line), 1);
  agora_repl_completion_destroy(completions);
  completions = completion_test_query(repl, root, escaped_line, (uint_large)nexus_strings_string_length_get(escaped_line), 1);
  agora_repl_completion_destroy(completions);
  completions = completion_test_query(repl, root, "open de\\", 8, 3);
  agora_repl_completion_destroy(completions);
  completions = completion_test_query(repl, root, "empty ", 6, 1);
  completion  = agora_repl_completion_at(completions, 0);

  AGORA_CHECK(completion.text[0] == '\0');

  agora_repl_completion_destroy(completions);
  error = agora_repl_complete(repl, root, "bad ", 4, &completions);

  AGORA_CHECK(error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code && completions == NULL);

  state.fail = TRUE;
  error      = agora_repl_complete(repl, root, "open de", 7, &completions);

  AGORA_CHECK(error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code && completions == NULL);

  error = agora_repl_complete(repl, root, "he", 3, &completions);

  AGORA_CHECK(error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code && completions == NULL);
  AGORA_CHECK(state.calls > 0);

  agora_repl_configuration_initialize(&configuration);
  configuration.completion_limit = 1;
  limited                        = agora_repl_create(&configuration);
  other                          = agora_repl_commandset_create(limited);
  completion_test_add(other, "hello", NULL);
  error = agora_repl_complete(limited, other, "he", 2, &completions);

  AGORA_CHECK(error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code && completions == NULL);

  agora_repl_configuration_initialize(&configuration);
  configuration.builtin_help_enabled = FALSE;
  configuration.builtin_exit_enabled = FALSE;
  disabled                           = agora_repl_create(&configuration);
  other                              = agora_repl_commandset_create(disabled);
  completions                        = completion_test_query(disabled, other, "", 0, 0);
  agora_repl_completion_destroy(completions);
  completion_test_add(other, "help", NULL);
  completions = completion_test_query(disabled, other, "he", 2, 1);
  agora_repl_completion_destroy(completions);
  agora_repl_completion_destroy(NULL);

  agora_repl_destroy(disabled);
  agora_repl_destroy(limited);
  agora_repl_destroy(repl);

  error = nexus_stdio_stdin_edit_begin();

  AGORA_CHECK(error->code == GLOBAL_NEXUS_STDIO_ERROR_EDIT_UNAVAILABLE);
  AGORA_CHECK(nexus_stdio_stdin_edit_end()->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);
  AGORA_CHECK(nexus_memory_leak_report(leaks, NEXUS_SIZEOF(leaks)) < NEXUS_SIZEOF(leaks));
  AGORA_CHECK(nexus_strings_string_contains(leaks, "0 leak(s)"));

  return 0;
}
