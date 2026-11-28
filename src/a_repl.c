#include <nexus.h>

#include "../agora.h"

#define AGORA_REPL_COLOR_RESET "\033[0m"

#define AGORA_ERROR_LIBRARY_IDENTIFIER NEXUS_PROGRAM_ERROR_LIBRARY_IDENTIFIER_CREATE((uint32)'A', (uint32)'G', (uint32)'O', (uint32)'R')
#define AGORA_ERROR_REPL_FACILITY      NEXUS_PROGRAM_ERROR_FACILITY_IDENTIFIER_CREATE((uint32)'R', (uint32)'E', (uint32)'P', (uint32)'L')

#define AGORA_REPL_ERROR_LIST(X, library, facility)                                                                                                  \
  X(AGORA_ERROR_REPL_SYNTAX, 0u, 1u, library, facility)                                                                                              \
  X(AGORA_ERROR_REPL_UNKNOWN_COMMAND, 0u, 2u, library, facility)                                                                                     \
  X(AGORA_ERROR_REPL_ARGUMENT_LIMIT, 0u, 3u, library, facility)                                                                                      \
  X(AGORA_ERROR_REPL_DUPLICATE_KEY, 0u, 4u, library, facility)                                                                                       \
  X(AGORA_ERROR_REPL_INPUT, 0u, 5u, library, facility)                                                                                               \
  X(AGORA_ERROR_REPL_OUTPUT, 0u, 6u, library, facility)

NEXUS_ERROR_FACILITY_DEFINE(AgoraReplError, AGORA_ERROR_LIBRARY_IDENTIFIER, AGORA_ERROR_REPL_FACILITY, AGORA_REPL_ERROR_LIST)

typedef struct ACommandEntry {
  ACommand command;

  char *alias_storage[AGORA_COMMAND_MAX_ALIASES];
  char *help_storage;

  struct ACommandEntry *next;
} ACommandEntry;

struct ACommandset {
  ARepl *owner;

  ACommandEntry *first;
  ACommandEntry *last;

  ACommandset *next;
};

struct ARepl {
  ACommandset *commandsets;
  ACommandset *active;

  boolean running;

  AReplConfiguration configuration;

  char *prompt_storage;

  char prompt_color_sequence[32];
  char help_color_sequence[32];
  char error_color_sequence[32];
};

static char *repl_string_copy(const char *text) {
  uint_large length;
  char      *copy;

  length = (uint_large)nexus_strings_string_length_get(text);
  NEXUS_PROGRAM_PRECONDITION(length < UINT_LARGE_MAX_VAL, "Agora string is too large");

  copy = (char *)nexus_memory_allocate(length + 1);
  nexus_memory_bytes_copy(text, copy, length + 1);

  return copy;
}

static boolean repl_character_is_space(char character) {
  return (boolean)(character == ' ' || character == '\t' || character == '\r' || character == '\n' || character == '\v' || character == '\f');
}

static boolean repl_output_mode_enabled(AReplOutputMode mode, boolean terminal) {
  return (boolean)(mode == AROM_ALWAYS || (mode == AROM_AUTO && terminal));
}

static boolean repl_color_enabled(AReplOutputMode mode, AColor color, boolean terminal) {
  return (boolean)(color.alpha > 0.0f && repl_output_mode_enabled(mode, terminal));
}

static void repl_color_validate(AColor color) {
  (void)agora_color_rgba_create(color.red, color.green, color.blue, color.alpha);
}

static void repl_color_encode(AColor color, AColor background, char *buffer, uint_large capacity) {
  real64                  inverse_alpha;
  real64                  red_component;
  real64                  green_component;
  real64                  blue_component;
  uint32                  red;
  uint32                  green;
  uint32                  blue;
  NexusStringFormatResult formatted;

  inverse_alpha = 1.0 - (real64)color.alpha;

  red_component   = ((real64)color.red * color.alpha) + ((real64)background.red * inverse_alpha);
  green_component = ((real64)color.green * color.alpha) + ((real64)background.green * inverse_alpha);
  blue_component  = ((real64)color.blue * color.alpha) + ((real64)background.blue * inverse_alpha);

  red   = (uint32)((red_component * 255.0) + 0.5);
  green = (uint32)((green_component * 255.0) + 0.5);
  blue  = (uint32)((blue_component * 255.0) + 0.5);

  formatted = nexus_strings_string_format_with_truncation(buffer, capacity, "\033[38;2;%u;%u;%um", (unsigned int)red, (unsigned int)green,
                                                          (unsigned int)blue);
  NEXUS_PROGRAM_POSTCONDITION(!formatted.truncated, "Agora internal color sequence buffer must fit");
  (void)formatted;
}

static ACommand *repl_command_find(const ACommandset *commandset, const char *alias) {
  ACommandEntry *entry;
  uint8          alias_index;

  for (entry = commandset->first; entry != NULL; entry = entry->next) {
    for (alias_index = 0; alias_index < entry->command.aliases_count; alias_index++) {
      if (nexus_strings_string_equals(entry->command.aliases[alias_index], alias)) {
        return &entry->command;
      }
    }
  }

  return NULL;
}

/*
Summary: decodes one token in place without overwriting unread input.
*/
static NexusError *repl_token_read(char **cursor, char **out_token) {
  char *source;
  char *destination;
  char  quote;
  char  character;

  source = *cursor;

  while (*source != '\0' && repl_character_is_space(*source)) {
    source++;
  }

  *out_token = NULL;

  if (*source == '\0') {
    *cursor = source;

    return NEXUS_PROGRAM_ERROR_SUCCESS();
  }

  *out_token  = source;
  destination = source;
  quote       = '\0';

  while (*source != '\0' && (quote != '\0' || !repl_character_is_space(*source))) {
    character = *source++;

    if (character == '\\' && quote != '\'') {
      if (*source == '\0') {
        return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_REPL_SYNTAX, "%s", "Trailing backslash");
      }

      *destination++ = *source++;
    } else if ((character == '\'' || character == '"') && quote == '\0') {
      quote = character;
    } else if (character == quote) {
      quote = '\0';
    } else {
      *destination++ = character;
    }
  }

  if (quote != '\0') {
    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_REPL_SYNTAX, "%s", "Unterminated quote");
  }

  while (*source != '\0' && repl_character_is_space(*source)) {
    source++;
  }

  *destination = '\0';
  *cursor      = source;

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}

static boolean repl_token_is_option(const char *token) {
  if (token[0] != '-' || token[1] == '\0') {
    return FALSE;
  }

  if ((token[1] >= '0' && token[1] <= '9') || (token[1] == '.' && token[2] >= '0' && token[2] <= '9')) {
    return FALSE;
  }

  return TRUE;
}

static NexusError *repl_output_write(const char *text) {
  NexusError *error;

  error = nexus_stdio_stdout_write_cstring(text);

  if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    return NEXUS_PROGRAM_ERRORS_WRAP(error, GLOBAL_AGORA_ERROR_REPL_OUTPUT, "%s", "Unable to write REPL output");
  }

  return error;
}

static NexusError *repl_help_body_print(const ARepl *repl, const ACommandset *commandset) {
  const ACommandEntry *entry;
  NexusError          *error;
  uint8                alias_index;

  for (entry = commandset->first; entry != NULL; entry = entry->next) {
    for (alias_index = 0; alias_index < entry->command.aliases_count; alias_index++) {
      if (alias_index != 0) {
        error = repl_output_write(", ");

        if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
          return error;
        }
      }

      error = repl_output_write(entry->command.aliases[alias_index]);

      if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        return error;
      }
    }

    if (entry->command.help_text != NULL) {
      error = repl_output_write(" - ");

      if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        return error;
      }

      error = repl_output_write(entry->command.help_text);

      if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        return error;
      }
    }

    error = repl_output_write("\n");

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }
  }

  if (repl->configuration.builtin_help_enabled && repl_command_find(commandset, "help") == NULL) {
    error = repl_output_write("help - list commands\n");

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }
  }

  if (repl->configuration.builtin_exit_enabled && repl_command_find(commandset, "exit") == NULL) {
    error = repl_output_write("exit - stop the REPL\n");

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }
  }

  if (repl->configuration.builtin_exit_enabled && repl_command_find(commandset, "quit") == NULL) {
    return repl_output_write("quit - stop the REPL\n");
  }

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}

static NexusError *repl_help_print(const ARepl *repl) {
  boolean     colored;
  NexusError *error;
  NexusError *reset_error;

  colored = repl_color_enabled(repl->configuration.color_mode, repl->configuration.help_color, nexus_stdio_stdout_is_terminal());
  error   = NEXUS_PROGRAM_ERROR_SUCCESS();

  if (colored) {
    error = repl_output_write(repl->help_color_sequence);
  }

  if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    error = repl_help_body_print(repl, repl->active);
  }

  if (colored) {
    reset_error = repl_output_write(AGORA_REPL_COLOR_RESET);

    if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      error = reset_error;
    }
  }

  return error;
}

static NexusError *repl_line_execute(ARepl *repl, char *line) {
  AParsedCommand parsed;
  ACommand      *command;
  ACommand      *subcommand;
  NexusError    *error;
  char          *cursor;
  char          *token;
  char          *next_token;
  char          *key;
  char          *value;
  char          *equals;
  uint8          key_index;
  boolean        options_enabled;

  cursor = line;
  error  = repl_token_read(&cursor, &token);

  if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code || token == NULL) {
    return error;
  }

  nexus_memory_bytes_clear(&parsed, NEXUS_SIZEOF(parsed));
  parsed.command = token;
  command        = repl_command_find(repl->active, token);

  error = repl_token_read(&cursor, &next_token);

  if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    return error;
  }

  if (command == NULL) {
    if (repl->configuration.builtin_help_enabled && next_token == NULL && nexus_strings_string_equals(token, "help")) {
      return repl_help_print(repl);
    }

    if (repl->configuration.builtin_exit_enabled && next_token == NULL &&
        (nexus_strings_string_equals(token, "exit") || nexus_strings_string_equals(token, "quit"))) {
      repl->active = NULL;

      return NEXUS_PROGRAM_ERROR_SUCCESS();
    }

    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_REPL_UNKNOWN_COMMAND, "%s", "Unknown command");
  }

  token = next_token;

  while (command->subcommands != NULL && token != NULL) {
    subcommand = repl_command_find(command->subcommands, token);

    if (subcommand == NULL) {
      break;
    }

    command        = subcommand;
    parsed.command = token;
    error          = repl_token_read(&cursor, &token);

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }
  }

  if (command->executor_fn == NULL) {
    if (token != NULL) {
      return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_REPL_UNKNOWN_COMMAND, "%s", "Unknown subcommand");
    }

    repl->active = command->subcommands;

    return NEXUS_PROGRAM_ERROR_SUCCESS();
  }

  options_enabled = TRUE;

  while (token != NULL) {
    error = repl_token_read(&cursor, &next_token);

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }

    if (options_enabled && nexus_strings_string_equals(token, "--")) {
      options_enabled = FALSE;
    } else if (options_enabled && repl_token_is_option(token)) {
      if (parsed.kwargs_count >= AGORA_COMMAND_MAX_KWARG_COUNT) {
        return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_REPL_ARGUMENT_LIMIT, "%s", "Too many keyword arguments");
      }

      key    = token + (token[1] == '-' ? 2 : 1);
      equals = key;

      while (*equals != '\0' && *equals != '=') {
        equals++;
      }

      value = NULL;

      if (*equals == '=') {
        *equals = '\0';
        value   = equals + 1;
      } else if (next_token != NULL && !repl_token_is_option(next_token)) {
        value = next_token;
        error = repl_token_read(&cursor, &next_token);

        if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
          return error;
        }
      }

      if (*key == '\0') {
        return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_REPL_SYNTAX, "%s", "Empty keyword name");
      }

      for (key_index = 0; key_index < parsed.kwargs_count; key_index++) {
        if (nexus_strings_string_equals(parsed.kwargs[key_index].key, key)) {
          return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_REPL_DUPLICATE_KEY, "%s", "Duplicate keyword argument");
        }
      }

      parsed.kwargs[parsed.kwargs_count].key   = key;
      parsed.kwargs[parsed.kwargs_count].value = value;
      parsed.kwargs_count++;
    } else {
      if (parsed.args_count >= AGORA_COMMAND_MAX_ARG_COUNT) {
        return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_REPL_ARGUMENT_LIMIT, "%s", "Too many positional arguments");
      }

      parsed.args[parsed.args_count++] = token;
    }

    token = next_token;
  }

  error = command->executor_fn(&parsed, command->user_data);
  NEXUS_PROGRAM_POSTCONDITION(error != NULL, "Agora executors must return a NexusError");

  return error;
}

static boolean repl_error_print(const ARepl *repl, NexusError *error) {
  char        buffer[1024];
  char       *trace;
  uint_large  length;
  boolean     written;
  NexusError *write_error;
  NexusError *reset_error;
  boolean     colored;

  length = nexus_program_errors_error_print(error, buffer, NEXUS_SIZEOF(buffer));
  trace  = buffer;

  if (length >= NEXUS_SIZEOF(buffer)) {
    NEXUS_PROGRAM_PRECONDITION(length < UINT_LARGE_MAX_VAL, "Agora error trace is too large");

    trace = (char *)nexus_memory_allocate(length + 1);
    (void)nexus_program_errors_error_print(error, trace, length + 1);
  }

  colored     = repl_color_enabled(repl->configuration.color_mode, repl->configuration.error_color, nexus_stdio_stderr_is_terminal());
  write_error = NEXUS_PROGRAM_ERROR_SUCCESS();

  if (colored) {
    write_error = nexus_stdio_stderr_write_cstring(repl->error_color_sequence);
  }

  if (write_error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    write_error = nexus_stdio_stderr_write_cstring(trace);
  }

  if (colored) {
    reset_error = nexus_stdio_stderr_write_cstring(AGORA_REPL_COLOR_RESET);

    if (write_error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      write_error = reset_error;
    }
  }

  if (write_error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    write_error = nexus_stdio_stderr_write_cstring("\n");
  }

  written = (boolean)(write_error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);

  if (trace != buffer) {
    nexus_memory_deallocate(trace);
  }

  return written;
}

/* ---------------------------------------------------------------------------- */
/* PUBLIC REPL API                                                              */
/* ---------------------------------------------------------------------------- */

ARepl *agora_repl_create(const AReplConfiguration *configuration) {
  ARepl *repl;

  NEXUS_PROGRAM_PRECONDITION(configuration != NULL && configuration->prompt != NULL, "Agora configuration and prompt must not be NULL");
  NEXUS_PROGRAM_PRECONDITION(configuration->prompt_mode >= AROM_AUTO && configuration->prompt_mode < AROM_COUNT, "Invalid Agora prompt mode");
  NEXUS_PROGRAM_PRECONDITION(configuration->color_mode >= AROM_AUTO && configuration->color_mode < AROM_COUNT, "Invalid Agora color mode");

  repl_color_validate(configuration->prompt_color);
  repl_color_validate(configuration->help_color);
  repl_color_validate(configuration->error_color);
  repl_color_validate(configuration->color_background);

  NEXUS_PROGRAM_PRECONDITION(configuration->color_background.alpha == 1.0f, "Agora color background must be opaque");

  repl              = (ARepl *)nexus_memory_allocate(NEXUS_SIZEOF(*repl));
  repl->commandsets = NULL;
  repl->active      = NULL;
  repl->running     = FALSE;

  repl->configuration        = *configuration;
  repl->prompt_storage       = repl_string_copy(configuration->prompt);
  repl->configuration.prompt = repl->prompt_storage;

  repl_color_encode(configuration->prompt_color, configuration->color_background, repl->prompt_color_sequence,
                    NEXUS_SIZEOF(repl->prompt_color_sequence));
  repl_color_encode(configuration->help_color, configuration->color_background, repl->help_color_sequence, NEXUS_SIZEOF(repl->help_color_sequence));
  repl_color_encode(configuration->error_color, configuration->color_background, repl->error_color_sequence,
                    NEXUS_SIZEOF(repl->error_color_sequence));

  return repl;
}

void agora_repl_destroy(ARepl *repl) {
  ACommandset   *commandset;
  ACommandset   *next_commandset;
  ACommandEntry *entry;
  ACommandEntry *next_entry;
  uint8          alias_index;

  NEXUS_PROGRAM_PRECONDITION(repl != NULL, "Agora REPL must not be NULL");
  NEXUS_PROGRAM_PRECONDITION(!repl->running, "Cannot destroy a running Agora REPL");

  for (commandset = repl->commandsets; commandset != NULL; commandset = next_commandset) {
    next_commandset = commandset->next;

    for (entry = commandset->first; entry != NULL; entry = next_entry) {
      next_entry = entry->next;

      for (alias_index = 0; alias_index < entry->command.aliases_count; alias_index++) {
        nexus_memory_deallocate(entry->alias_storage[alias_index]);
      }

      if (entry->help_storage != NULL) {
        nexus_memory_deallocate(entry->help_storage);
      }

      nexus_memory_deallocate(entry);
    }

    nexus_memory_deallocate(commandset);
  }

  nexus_memory_deallocate(repl->prompt_storage);

  nexus_memory_deallocate(repl);
}

void agora_repl_commandset_command_add(ACommandset *commandset, ACommand command) {
  ACommandEntry *entry;
  const char    *character;
  uint8          alias_index;
  uint8          previous_index;

  NEXUS_PROGRAM_PRECONDITION(commandset != NULL, "Agora command set must not be NULL");
  NEXUS_PROGRAM_PRECONDITION(command.aliases_count > 0 && command.aliases_count <= AGORA_COMMAND_MAX_ALIASES, "Invalid Agora alias count");
  NEXUS_PROGRAM_PRECONDITION(command.executor_fn != NULL || command.subcommands != NULL, "Agora command needs an executor or subcommands");
  NEXUS_PROGRAM_PRECONDITION(command.subcommands == NULL || command.subcommands->owner == commandset->owner, "Foreign Agora subcommand set");

  for (alias_index = 0; alias_index < command.aliases_count; alias_index++) {
    NEXUS_PROGRAM_PRECONDITION(command.aliases[alias_index] != NULL && command.aliases[alias_index][0] != '\0', "Agora aliases must not be empty");

    for (character = command.aliases[alias_index]; *character != '\0'; character++) {
      NEXUS_PROGRAM_PRECONDITION(!repl_character_is_space(*character), "Agora aliases must not contain whitespace");
    }

    NEXUS_PROGRAM_PRECONDITION(repl_command_find(commandset, command.aliases[alias_index]) == NULL, "Duplicate Agora command alias");

    for (previous_index = 0; previous_index < alias_index; previous_index++) {
      NEXUS_PROGRAM_PRECONDITION(!nexus_strings_string_equals(command.aliases[previous_index], command.aliases[alias_index]),
                                 "Duplicate Agora command alias");
    }
  }

  entry               = (ACommandEntry *)nexus_memory_allocate(NEXUS_SIZEOF(*entry));
  entry->command      = command;
  entry->next         = NULL;
  entry->help_storage = NULL;

  for (alias_index = 0; alias_index < command.aliases_count; alias_index++) {
    entry->alias_storage[alias_index]   = repl_string_copy(command.aliases[alias_index]);
    entry->command.aliases[alias_index] = entry->alias_storage[alias_index];
  }

  if (command.help_text != NULL) {
    entry->help_storage      = repl_string_copy(command.help_text);
    entry->command.help_text = entry->help_storage;
  }

  if (commandset->last != NULL) {
    commandset->last->next = entry;
  } else {
    commandset->first = entry;
  }

  commandset->last = entry;
}

ACommandset *agora_repl_commandset_create(ARepl *repl) {
  ACommandset *commandset;

  NEXUS_PROGRAM_PRECONDITION(repl != NULL, "Agora REPL must not be NULL");

  commandset        = (ACommandset *)nexus_memory_allocate(NEXUS_SIZEOF(*commandset));
  commandset->owner = repl;
  commandset->first = NULL;
  commandset->last  = NULL;
  commandset->next  = repl->commandsets;
  repl->commandsets = commandset;

  return commandset;
}

ACommandset *agora_repl_commandset_swap(ARepl *repl, ACommandset *commandset) {
  ACommandset *previous;

  NEXUS_PROGRAM_PRECONDITION(repl != NULL, "Agora REPL must not be NULL");
  NEXUS_PROGRAM_PRECONDITION(commandset == NULL || commandset->owner == repl, "Foreign Agora command set");

  previous     = repl->active;
  repl->active = commandset;

  return previous;
}

void agora_repl_run(ARepl *repl, ACommandset *initial_commandset) {
  char        line[AGORA_REPL_MAX_LINE_LENGTH + 1];
  uint_large  length;
  byte        character;
  boolean     invalid_line;
  boolean     reached_eof;
  boolean     colored;
  boolean     show_prompt;
  NexusError *error;
  NexusError *reset_error;

  NEXUS_PROGRAM_PRECONDITION(repl != NULL && initial_commandset != NULL, "Agora REPL and initial command set must not be NULL");
  NEXUS_PROGRAM_PRECONDITION(initial_commandset->owner == repl, "Foreign Agora initial command set");
  NEXUS_PROGRAM_PRECONDITION(!repl->running, "Cannot recursively run an Agora REPL");

  repl->active  = initial_commandset;
  repl->running = TRUE;
  show_prompt =
      repl_output_mode_enabled(repl->configuration.prompt_mode, (boolean)(nexus_stdio_stdin_is_terminal() && nexus_stdio_stdout_is_terminal()));

  while (repl->active != NULL) {
    if (show_prompt && repl->configuration.prompt[0] != '\0') {
      colored = repl_color_enabled(repl->configuration.color_mode, repl->configuration.prompt_color, nexus_stdio_stdout_is_terminal());
      error   = NEXUS_PROGRAM_ERROR_SUCCESS();

      if (colored) {
        error = repl_output_write(repl->prompt_color_sequence);
      }

      if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        error = repl_output_write(repl->configuration.prompt);
      }

      if (colored) {
        reset_error = repl_output_write(AGORA_REPL_COLOR_RESET);

        if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
          error = reset_error;
        }
      }

      if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        (void)repl_error_print(repl, error);

        break;
      }
    }

    error = nexus_stdio_stdout_flush();

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      (void)repl_error_print(repl, error);

      break;
    }

    length       = 0;
    invalid_line = FALSE;

    for (;;) {
      error = nexus_stdio_stdin_read_byte(&character, &reached_eof);

      if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code || reached_eof || character == '\n') {
        break;
      }

      if (character == '\0' || length == AGORA_REPL_MAX_LINE_LENGTH) {
        invalid_line = TRUE;
      } else {
        line[length++] = (char)character;
      }
    }

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      (void)repl_error_print(repl, error);

      break;
    }

    if (reached_eof && length == 0 && !invalid_line) {
      break;
    }

    line[length] = '\0';

    if (invalid_line) {
      error = NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AGORA_ERROR_REPL_INPUT, "%s", "Line too long or contains NUL");
    } else {
      error = repl_line_execute(repl, line);
    }

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code && (!repl_error_print(repl, error) || error->code == GLOBAL_AGORA_ERROR_REPL_OUTPUT)) {
      break;
    }

    if (reached_eof) {
      break;
    }
  }

  repl->active  = NULL;
  repl->running = FALSE;
}
