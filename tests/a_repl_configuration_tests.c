#include <stdlib.h>

#include <nexus.h>

#include "../agora.h"

#define AGORA_CHECK(condition) configuration_test_check((boolean)(condition), #condition, __LINE__)

typedef struct AConfigurationTestState {
  ARepl  *repl;
  boolean finished;
} AConfigurationTestState;

static void configuration_test_check(boolean condition, const char *expression, int line) {
  if (!condition) {
    (void)nexus_stdio_stderr_write_formatted("Agora configuration test failed at line %d: %s\n", line, expression);
    exit(1);
  }
}

static NexusError *configuration_test_finish(const AParsedCommand *command, void *user_data) {
  AConfigurationTestState *state;

  state = (AConfigurationTestState *)user_data;

  AGORA_CHECK(command->args_count == 0 && command->kwargs_count == 0);

  state->finished = TRUE;
  (void)agora_repl_commandset_swap(state->repl, NULL);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}

int main(int argc, char **argv) {
  AReplConfiguration      configuration;
  AConfigurationTestState state;
  ACommandset            *commands;
  ACommand                command;
  char                    prompt[] = "client%> ";
  char                    leaks[1024];
  boolean                 disabled;

  AGORA_CHECK(argc == 2);
  AGORA_CHECK(!nexus_stdio_stdin_is_terminal());
  AGORA_CHECK(!nexus_stdio_stdout_is_terminal());
  AGORA_CHECK(!nexus_stdio_stderr_is_terminal());

  agora_repl_configuration_initialize(&configuration);
  disabled = FALSE;

  if (!nexus_strings_string_equals(argv[1], "default")) {
    configuration.prompt       = prompt;
    configuration.prompt_color = agora_color_hsv_create(180.0f, 1.0f, 1.0f);
    configuration.help_color   = agora_color_hsl_create(120.0f, 1.0f, 0.5f);
    configuration.error_color  = agora_color_hex_rgb_create(0xff0000u);

    if (nexus_strings_string_equals(argv[1], "always")) {
      configuration.prompt_mode = AROM_ALWAYS;
      configuration.color_mode  = AROM_ALWAYS;
    } else if (nexus_strings_string_equals(argv[1], "auto")) {
      configuration.prompt_mode = AROM_AUTO;
      configuration.color_mode  = AROM_AUTO;
    } else if (nexus_strings_string_equals(argv[1], "auto-color")) {
      configuration.prompt_mode = AROM_ALWAYS;
      configuration.color_mode  = AROM_AUTO;
    } else if (nexus_strings_string_equals(argv[1], "never")) {
      configuration.prompt_mode = AROM_NEVER;
      configuration.color_mode  = AROM_NEVER;
    } else if (nexus_strings_string_equals(argv[1], "plain")) {
      configuration.prompt_mode = AROM_ALWAYS;
      configuration.color_mode  = AROM_NEVER;
    } else if (nexus_strings_string_equals(argv[1], "empty")) {
      configuration.prompt      = "";
      configuration.prompt_mode = AROM_ALWAYS;
      configuration.color_mode  = AROM_ALWAYS;
    } else if (nexus_strings_string_equals(argv[1], "slots")) {
      configuration.prompt_mode  = AROM_ALWAYS;
      configuration.color_mode   = AROM_ALWAYS;
      configuration.prompt_color = agora_color_rgba_create(1.0f, 0.0f, 0.0f, 0.0f);
      configuration.help_color   = agora_color_rgba_create(0.0f, 1.0f, 0.0f, 0.0f);
    } else if (nexus_strings_string_equals(argv[1], "alpha")) {
      configuration.prompt_mode      = AROM_ALWAYS;
      configuration.color_mode       = AROM_ALWAYS;
      configuration.color_background = agora_color_rgb_create(0.0f, 0.0f, 1.0f);
      configuration.prompt_color     = agora_color_rgba_create(1.0f, 0.0f, 0.0f, 0.5f);
      configuration.help_color       = agora_color_hsla_create(120.0f, 1.0f, 0.5f, 0.5f);
      configuration.error_color      = agora_color_hex_rgba_create(0xff000080u);
    } else if (nexus_strings_string_equals(argv[1], "disabled")) {
      configuration.prompt_mode          = AROM_NEVER;
      configuration.color_mode           = AROM_NEVER;
      configuration.builtin_help_enabled = FALSE;
      configuration.builtin_exit_enabled = FALSE;
      disabled                           = TRUE;
    } else {
      AGORA_CHECK(FALSE);
    }
  }

  state.repl     = agora_repl_create(&configuration);
  state.finished = FALSE;

  /* The REPL must own the strings and a snapshot of the settings. */
  prompt[0] = 'x';
  agora_repl_configuration_initialize(&configuration);

  commands = agora_repl_commandset_create(state.repl);

  nexus_memory_bytes_clear(&command, NEXUS_SIZEOF(command));
  command.aliases[0]    = "finish";
  command.aliases_count = 1;
  command.help_text     = "Finish the session";
  command.executor_fn   = configuration_test_finish;
  command.user_data     = &state;

  agora_repl_commandset_command_add(commands, command);
  agora_repl_run(state.repl, commands);

  AGORA_CHECK(state.finished == disabled);

  agora_repl_destroy(state.repl);

  AGORA_CHECK(nexus_memory_leak_report(leaks, NEXUS_SIZEOF(leaks)) < NEXUS_SIZEOF(leaks));
  AGORA_CHECK(nexus_strings_string_contains(leaks, "0 leak(s)"));

  return 0;
}
