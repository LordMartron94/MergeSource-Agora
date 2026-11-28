#include <nexus.h>

#include "../agora.h"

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

static NexusError *repl_help_print(const ACommandset *commandset) {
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

  if (repl_command_find(commandset, "help") == NULL) {
    error = repl_output_write("help - list commands\n");

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }
  }

  if (repl_command_find(commandset, "exit") == NULL) {
    error = repl_output_write("exit - stop the REPL\n");

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }
  }

  if (repl_command_find(commandset, "quit") == NULL) {
    return repl_output_write("quit - stop the REPL\n");
  }

  return NEXUS_PROGRAM_ERROR_SUCCESS();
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
    if (next_token == NULL && nexus_strings_string_equals(token, "help")) {
      return repl_help_print(repl->active);
    }

    if (next_token == NULL && (nexus_strings_string_equals(token, "exit") || nexus_strings_string_equals(token, "quit"))) {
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

static boolean repl_error_print(NexusError *error) {
  char        buffer[1024];
  char       *trace;
  uint_large  length;
  boolean     written;
  NexusError *write_error;

  length = nexus_program_errors_error_print(error, buffer, NEXUS_SIZEOF(buffer));
  trace  = buffer;

  if (length >= NEXUS_SIZEOF(buffer)) {
    NEXUS_PROGRAM_PRECONDITION(length < UINT_LARGE_MAX_VAL, "Agora error trace is too large");

    trace = (char *)nexus_memory_allocate(length + 1);
    (void)nexus_program_errors_error_print(error, trace, length + 1);
  }

  write_error = nexus_stdio_stderr_write_cstring(trace);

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

ARepl *agora_repl_create(void) {
  ARepl *repl;

  repl              = (ARepl *)nexus_memory_allocate(NEXUS_SIZEOF(*repl));
  repl->commandsets = NULL;
  repl->active      = NULL;
  repl->running     = FALSE;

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
  boolean     interactive;
  NexusError *error;

  NEXUS_PROGRAM_PRECONDITION(repl != NULL && initial_commandset != NULL, "Agora REPL and initial command set must not be NULL");
  NEXUS_PROGRAM_PRECONDITION(initial_commandset->owner == repl, "Foreign Agora initial command set");
  NEXUS_PROGRAM_PRECONDITION(!repl->running, "Cannot recursively run an Agora REPL");

  repl->active  = initial_commandset;
  repl->running = TRUE;
  interactive   = nexus_stdio_stdin_is_terminal();

  while (repl->active != NULL) {
    if (interactive) {
      error = repl_output_write("> ");

      if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        (void)repl_error_print(error);

        break;
      }
    }

    error = nexus_stdio_stdout_flush();

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      (void)repl_error_print(error);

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
      (void)repl_error_print(error);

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

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code && (!repl_error_print(error) || error->code == GLOBAL_AGORA_ERROR_REPL_OUTPUT)) {
      break;
    }

    if (reached_eof) {
      break;
    }
  }

  repl->active  = NULL;
  repl->running = FALSE;
}
