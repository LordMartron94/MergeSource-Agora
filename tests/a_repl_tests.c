#include <stdlib.h>

#include <nexus.h>

#include "../agora.h"

#define AGORA_CHECK(condition) repl_test_check((boolean)(condition), #condition, __LINE__)

typedef struct AReplTestState {
  ARepl       *repl;
  ACommandset *root;
  ACommandset *children;

  unsigned int calls;
  unsigned int parent_calls;
  unsigned int failures;
  unsigned int swaps;
  unsigned int additions;
} AReplTestState;

static void repl_test_check(boolean condition, const char *expression, int line) {
  if (!condition) {
    (void)nexus_stdio_stderr_write_formatted("Agora REPL test failed at line %d: %s\n", line, expression);
    exit(1);
  }
}

static boolean repl_test_write(const char *text) {
  NexusError *error;

  error = nexus_stdio_stdout_write_cstring(text);

  return (boolean)(error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);
}

static boolean repl_test_byte_write(byte value) {
  uint_large  bytes_written;
  NexusError *error;

  error = nexus_stdio_stdout_write(&value, 1, &bytes_written);

  return (boolean)(error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code && bytes_written == 1);
}

static NexusError *repl_test_record(const AParsedCommand *command, void *user_data) {
  AReplTestState *state;
  const char     *test_case;
  char            key[32];
  uint16          index;

  state = (AReplTestState *)user_data;
  state->calls++;

  AGORA_CHECK(command->args_count > 0);
  test_case = command->args[0];

  if (nexus_strings_string_equals(test_case, "basic")) {
    AGORA_CHECK(nexus_strings_string_equals(command->command, "check"));
    AGORA_CHECK(command->args_count == 3 && command->kwargs_count == 0);
    AGORA_CHECK(nexus_strings_string_equals(command->args[1], "one"));
    AGORA_CHECK(nexus_strings_string_equals(command->args[2], "two"));
  } else if (nexus_strings_string_equals(test_case, "alias")) {
    AGORA_CHECK(nexus_strings_string_equals(command->command, "c"));
    AGORA_CHECK(command->args_count == 1 && command->kwargs_count == 0);
  } else if (nexus_strings_string_equals(test_case, "quotes")) {
    AGORA_CHECK(command->args_count == 8 && command->kwargs_count == 0);
    AGORA_CHECK(nexus_strings_string_equals(command->args[1], "one two"));
    AGORA_CHECK(nexus_strings_string_equals(command->args[2], "three four"));
    AGORA_CHECK(nexus_strings_string_equals(command->args[3], "unquoted suffix"));
    AGORA_CHECK(nexus_strings_string_equals(command->args[4], ""));
    AGORA_CHECK(nexus_strings_string_equals(command->args[5], "double\"quote"));
    AGORA_CHECK(nexus_strings_string_equals(command->args[6], "single\\literal"));
    AGORA_CHECK(nexus_strings_string_equals(command->args[7], "escaped space"));
  } else if (nexus_strings_string_equals(test_case, "kwargs")) {
    AGORA_CHECK(command->args_count == 2 && command->kwargs_count == 7);
    AGORA_CHECK(nexus_strings_string_equals(command->args[1], "positional"));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[0].key, "name"));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[0].value, "Ada Lovelace"));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[1].key, "n"));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[1].value, "-42"));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[2].key, "empty"));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[2].value, ""));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[3].key, "verbose"));
    AGORA_CHECK(command->kwargs[3].value == NULL);
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[4].key, "path"));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[4].value, "a b"));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[5].key, "equals"));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[5].value, "a=b"));
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[6].key, "tail"));
    AGORA_CHECK(command->kwargs[6].value == NULL);
  } else if (nexus_strings_string_equals(test_case, "negatives")) {
    AGORA_CHECK(command->args_count == 6 && command->kwargs_count == 0);
    AGORA_CHECK(nexus_strings_string_equals(command->args[1], "-42"));
    AGORA_CHECK(nexus_strings_string_equals(command->args[2], "-.5"));
    AGORA_CHECK(nexus_strings_string_equals(command->args[3], "-"));
    AGORA_CHECK(nexus_strings_string_equals(command->args[4], "--literal"));
    AGORA_CHECK(nexus_strings_string_equals(command->args[5], "--=value"));
  } else if (nexus_strings_string_equals(test_case, "flag-end")) {
    AGORA_CHECK(command->args_count == 2 && command->kwargs_count == 1);
    AGORA_CHECK(nexus_strings_string_equals(command->kwargs[0].key, "flag"));
    AGORA_CHECK(command->kwargs[0].value == NULL);
    AGORA_CHECK(nexus_strings_string_equals(command->args[1], "-value"));
  } else if (nexus_strings_string_equals(test_case, "args-limit")) {
    AGORA_CHECK(command->args_count == AGORA_COMMAND_MAX_ARG_COUNT);

    for (index = 1; index < command->args_count; index++) {
      AGORA_CHECK(nexus_strings_string_equals(command->args[index], "value"));
    }
  } else if (nexus_strings_string_equals(test_case, "kwargs-limit")) {
    AGORA_CHECK(command->args_count == 1 && command->kwargs_count == AGORA_COMMAND_MAX_KWARG_COUNT);

    for (index = 0; index < command->kwargs_count; index++) {
      (void)nexus_strings_string_format_with_truncation(key, NEXUS_SIZEOF(key), "key%u", (unsigned int)index);

      AGORA_CHECK(nexus_strings_string_equals(command->kwargs[index].key, key));
      AGORA_CHECK(nexus_strings_string_equals(command->kwargs[index].value, "value"));
    }
  } else if (nexus_strings_string_equals(test_case, "line-limit")) {
    AGORA_CHECK(command->args_count == 2 && command->kwargs_count == 0);
    AGORA_CHECK(nexus_strings_string_length_get(command->args[1]) == AGORA_REPL_MAX_LINE_LENGTH - NEXUS_SIZEOF("check line-limit ") + 1);
  } else if (nexus_strings_string_equals(test_case, "bytes")) {
    AGORA_CHECK(command->args_count == 2 && command->kwargs_count == 0);
    AGORA_CHECK((byte)command->args[1][0] == 255 && command->args[1][1] == '\0');
  } else if (nexus_strings_string_equals(test_case, "nested")) {
    AGORA_CHECK(nexus_strings_string_equals(command->command, "c"));
    AGORA_CHECK(command->args_count == 1 && command->kwargs_count == 0);
  } else if (nexus_strings_string_equals(test_case, "after-inline") || nexus_strings_string_equals(test_case, "scoped") ||
             nexus_strings_string_equals(test_case, "cycle") || nexus_strings_string_equals(test_case, "dynamic-added") ||
             nexus_strings_string_equals(test_case, "recovered") || nexus_strings_string_equals(test_case, "crlf") ||
             nexus_strings_string_equals(test_case, "resumed") || nexus_strings_string_equals(test_case, "eof") ||
             nexus_strings_string_equals(test_case, "overridden")) {
    AGORA_CHECK(command->args_count == 1 && command->kwargs_count == 0);
  } else {
    AGORA_CHECK(FALSE);
  }

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}

static void repl_test_add(ACommandset *commandset, const char *alias, ACommandExecutorFn *executor, ACommandset *subcommands, AReplTestState *state) {
  ACommand command;

  nexus_memory_bytes_clear(&command, NEXUS_SIZEOF(command));
  command.aliases[0]    = alias;
  command.aliases_count = 1;
  command.subcommands   = subcommands;
  command.executor_fn   = executor;
  command.user_data     = state;

  agora_repl_commandset_command_add(commandset, command);
}

static NexusError *repl_test_parent(const AParsedCommand *command, void *user_data) {
  AReplTestState *state;

  state = (AReplTestState *)user_data;
  state->parent_calls++;

  AGORA_CHECK(nexus_strings_string_equals(command->command, "hybrid"));
  AGORA_CHECK(command->args_count == 0 || (command->args_count == 1 && nexus_strings_string_equals(command->args[0], "parent")));

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}

static NexusError *repl_test_back(const AParsedCommand *command, void *user_data) {
  AReplTestState *state;
  ACommandset    *previous;

  state = (AReplTestState *)user_data;
  state->swaps++;

  AGORA_CHECK(command->args_count == 0);

  previous = agora_repl_commandset_swap(state->repl, state->root);

  AGORA_CHECK(previous == state->children);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}

static NexusError *repl_test_fail(const AParsedCommand *command, void *user_data) {
  AReplTestState *state;

  state = (AReplTestState *)user_data;
  state->failures++;

  AGORA_CHECK(command->args_count == 0);

  return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_NEXUS_PRECONDITION_VIOLATION, "%s", "Expected executor failure");
}

static NexusError *repl_test_dynamic(const AParsedCommand *command, void *user_data) {
  AReplTestState *state;

  state = (AReplTestState *)user_data;
  state->additions++;

  AGORA_CHECK(command->args_count == 0);

  repl_test_add(state->root, "added", repl_test_record, NULL, state);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}

static NexusError *repl_test_stop(const AParsedCommand *command, void *user_data) {
  AReplTestState *state;
  ACommandset    *previous;

  state = (AReplTestState *)user_data;

  AGORA_CHECK(command->args_count == 0);

  previous = agora_repl_commandset_swap(state->repl, NULL);

  AGORA_CHECK(previous == state->root);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}

static void repl_test_input_write(void) {
  unsigned int index;

  AGORA_CHECK(repl_test_write("\n\t \r\nhelp\ncheck basic one two\nc alias\n"
                              "check quotes \"one two\" 'three four' unquoted\" suffix\" \"\" \"double\\\"quote\" 'single\\literal' escaped\\ space\n"
                              "check kwargs positional --name=\"Ada Lovelace\" -n -42 --empty= --verbose --path a\\ b --equals=a=b --tail\n"
                              "check negatives -42 -.5 - -- --literal --=value\n"
                              "check flag-end --flag -- -value\n"
                              "check args-limit"));

  for (index = 1; index < AGORA_COMMAND_MAX_ARG_COUNT; index++) {
    AGORA_CHECK(repl_test_write(" value"));
  }

  AGORA_CHECK(repl_test_write("\ncheck kwargs-limit"));

  for (index = 0; index < AGORA_COMMAND_MAX_KWARG_COUNT; index++) {
    AGORA_CHECK(nexus_stdio_stdout_write_formatted(" --key%u=value", index)->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);
  }

  AGORA_CHECK(repl_test_write("\ncheck line-limit "));

  for (index = (unsigned int)NEXUS_SIZEOF("check line-limit ") - 1; index < AGORA_REPL_MAX_LINE_LENGTH; index++) {
    AGORA_CHECK(repl_test_byte_write('x'));
  }

  AGORA_CHECK(repl_test_write("\ncheck bytes "));
  AGORA_CHECK(repl_test_byte_write(255));

  AGORA_CHECK(repl_test_write("\ntools c nested\ncheck after-inline\n"
                              "tools\ncheck scoped\nback\n"
                              "tools root check cycle\nself check cycle\n"
                              "hybrid\nhybrid parent\nhybrid c nested\n"
                              "dynamic\nadded dynamic-added\nexit overridden\n"
                              "not-registered\ntools not-registered\n"
                              "check reject 'unterminated\ncheck reject \\\n"
                              "check reject --=bad\ncheck reject --a=x -a=y\n"
                              "check reject"));

  for (index = 0; index < AGORA_COMMAND_MAX_ARG_COUNT; index++) {
    AGORA_CHECK(repl_test_write(" value"));
  }

  AGORA_CHECK(repl_test_write("\ncheck reject"));

  for (index = 0; index <= AGORA_COMMAND_MAX_KWARG_COUNT; index++) {
    AGORA_CHECK(nexus_stdio_stdout_write_formatted(" --key%u=value", index)->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);
  }

  AGORA_CHECK(repl_test_write("\ncheck reject "));
  AGORA_CHECK(repl_test_byte_write('\0'));
  AGORA_CHECK(repl_test_write("ignored\ncheck reject "));

  for (index = 0; index <= AGORA_REPL_MAX_LINE_LENGTH; index++) {
    AGORA_CHECK(repl_test_byte_write('x'));
  }

  AGORA_CHECK(repl_test_write("\nfail\ncheck recovered\ncheck crlf\r\nstop\n"
                              "check resumed\nquit\ncheck eof"));
  AGORA_CHECK(nexus_stdio_stdout_flush()->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);
}

int main(int argc, char **argv) {
  AReplConfiguration configuration;
  AReplTestState     state;
  ACommand           command;
  char               alias[] = "check";
  char               help[]  = "Record arguments";
  char               leaks[1024];
  byte               eof_byte;
  boolean            reached_eof;
  NexusError        *error;

  AGORA_CHECK(argc == 1 || argc == 2);

  if (argc == 2) {
    AGORA_CHECK(nexus_strings_string_equals(argv[1], "--write-input"));

    repl_test_input_write();

    return 0;
  }

  nexus_memory_bytes_clear(&state, NEXUS_SIZEOF(state));
  agora_repl_configuration_initialize(&configuration);
  configuration.tab_completion_enabled = TRUE;

  state.repl     = agora_repl_create(&configuration);
  state.root     = agora_repl_commandset_create(state.repl);
  state.children = agora_repl_commandset_create(state.repl);

  AGORA_CHECK(agora_repl_commandset_swap(state.repl, state.root) == NULL);
  AGORA_CHECK(agora_repl_commandset_swap(state.repl, state.children) == state.root);
  AGORA_CHECK(agora_repl_commandset_swap(state.repl, NULL) == state.children);

  nexus_memory_bytes_clear(&command, NEXUS_SIZEOF(command));
  command.aliases[0]    = alias;
  command.aliases[1]    = "c";
  command.aliases_count = 2;
  command.help_text     = help;
  command.executor_fn   = repl_test_record;
  command.user_data     = &state;

  agora_repl_commandset_command_add(state.root, command);
  agora_repl_commandset_command_add(state.children, command);

  alias[0] = 'x';
  help[0]  = 'X';

  repl_test_add(state.root, "tools", NULL, state.children, &state);
  repl_test_add(state.root, "self", NULL, state.root, &state);
  repl_test_add(state.root, "hybrid", repl_test_parent, state.children, &state);
  repl_test_add(state.root, "fail", repl_test_fail, NULL, &state);
  repl_test_add(state.root, "dynamic", repl_test_dynamic, NULL, &state);
  repl_test_add(state.root, "stop", repl_test_stop, NULL, &state);
  repl_test_add(state.root, "exit", repl_test_record, NULL, &state);

  repl_test_add(state.children, "back", repl_test_back, NULL, &state);
  repl_test_add(state.children, "root", NULL, state.root, &state);

  agora_repl_run(state.repl, state.root);

  AGORA_CHECK(state.calls == 20);
  AGORA_CHECK(state.parent_calls == 2);
  AGORA_CHECK(state.failures == 1);
  AGORA_CHECK(state.swaps == 1);
  AGORA_CHECK(state.additions == 1);
  AGORA_CHECK(agora_repl_commandset_swap(state.repl, NULL) == NULL);

  agora_repl_run(state.repl, state.root);

  AGORA_CHECK(state.calls == 21);

  agora_repl_run(state.repl, state.root);

  AGORA_CHECK(state.calls == 22);

  agora_repl_run(state.repl, state.root);

  AGORA_CHECK(state.calls == 22);

  eof_byte    = 165;
  reached_eof = FALSE;
  error       = nexus_stdio_stdin_read_byte(&eof_byte, &reached_eof);

  AGORA_CHECK(error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);
  AGORA_CHECK(reached_eof && eof_byte == 165);

  agora_repl_destroy(state.repl);
  agora_repl_destroy(agora_repl_create(&configuration));

  AGORA_CHECK(nexus_memory_leak_report(leaks, NEXUS_SIZEOF(leaks)) < NEXUS_SIZEOF(leaks));
  AGORA_CHECK(nexus_strings_string_contains(leaks, "0 leak(s)"));

  return 0;
}
