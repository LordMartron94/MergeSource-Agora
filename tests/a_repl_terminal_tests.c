#include <errno.h>
#include <sys/poll.h>
#include <pty.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <nexus.h>

#include "../agora.h"

#define AGORA_CHECK(condition) terminal_test_check((boolean)(condition), #condition, __LINE__)

static int          terminal_master = -1;
static int          terminal_slave  = -1;
static pid_t        terminal_child  = -1;
static char         terminal_output[65536];
static uint_large   terminal_output_length = 0;
static unsigned int terminal_executions    = 0;
static tcflag_t     terminal_original_flags;

static void terminal_test_check(boolean condition, const char *expression, int line) {
  if (!condition) {
    (void)nexus_stdio_stderr_write_formatted("Agora terminal test failed at line %d: %s\n", line, expression);
    (void)nexus_stdio_stderr_write_cstring(terminal_output);

    if (terminal_child > 0) {
      (void)kill(terminal_child, SIGKILL);
      (void)waitpid(terminal_child, NULL, 0);
    }

    if (terminal_master >= 0) {
      (void)close(terminal_master);
    }

    if (terminal_slave >= 0) {
      (void)close(terminal_slave);
    }

    exit(1);
  }
}

static void terminal_test_send(const char *text) {
  uint_large length;
  uint_large offset;
  ssize_t    written;

  terminal_output_length = 0;
  terminal_output[0]     = '\0';
  length                 = (uint_large)nexus_strings_string_length_get(text);
  offset                 = 0;

  while (offset < length) {
    written = write(terminal_master, text + offset, (size_t)(length - offset));

    if (written < 0 && errno == EINTR) {
      continue;
    }

    AGORA_CHECK(written > 0);

    offset += (uint_large)written;
  }
}

static void terminal_test_expect(const char *text) {
  struct pollfd descriptor;
  char          buffer[2048];
  ssize_t       received;
  ssize_t       index;
  unsigned int  attempt;
  int           ready;

  descriptor.fd      = terminal_master;
  descriptor.events  = POLLIN;
  descriptor.revents = 0;

  for (attempt = 0; attempt < 50; attempt++) {
    if (nexus_strings_string_contains(terminal_output, text)) {
      return;
    }

    ready = poll(&descriptor, 1, 100);

    if (ready < 0 && errno == EINTR) {
      continue;
    }

    AGORA_CHECK(ready >= 0);

    if (ready == 0) {
      continue;
    }

    received = read(terminal_master, buffer, NEXUS_SIZEOF(buffer));

    if (received < 0 && errno == EINTR) {
      continue;
    }

    AGORA_CHECK(received > 0);

    for (index = 0; index < received; index++) {
      if (buffer[index] != '\r') {
        AGORA_CHECK(terminal_output_length + 1 < NEXUS_SIZEOF(terminal_output));

        terminal_output[terminal_output_length++] = buffer[index];
      }
    }

    terminal_output[terminal_output_length] = '\0';
  }

  AGORA_CHECK(nexus_strings_string_contains(terminal_output, text));
}

static NexusError *terminal_test_execute(const AParsedCommand *command, void *user_data) {
  struct termios current;

  (void)user_data;

  AGORA_CHECK(tcgetattr(STDIN_FILENO, &current) == 0);
  AGORA_CHECK(current.c_lflag == terminal_original_flags);

  terminal_executions++;

  if (nexus_strings_string_equals(command->command, "open")) {
    AGORA_CHECK(command->args_count == 1 && nexus_strings_string_equals(command->args[0], "demo file"));
  } else if (nexus_strings_string_equals(command->command, "empty")) {
    AGORA_CHECK(command->args_count == 1 && command->args[0][0] == '\0');
  } else {
    AGORA_CHECK(command->args_count == 0);
  }

  return nexus_stdio_stdout_write_formatted("%s-ran\n", command->command);
}

static NexusError *terminal_test_provider(const AReplCompletionRequest *request, AReplCompletions *completions, void *user_data) {
  (void)user_data;

  if (request->command != NULL && nexus_strings_string_equals(request->command, "open")) {
    return agora_repl_completion_add(completions, "demo file");
  }

  if (request->command != NULL && nexus_strings_string_equals(request->command, "empty")) {
    return agora_repl_completion_add(completions, "");
  }

  if (request->command != NULL && nexus_strings_string_equals(request->command, "broken")) {
    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_NEXUS_PRECONDITION_VIOLATION, "%s", "Expected provider failure");
  }

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}

static void terminal_test_add(ACommandset *commands, const char *alias, ACommandset *children) {
  ACommand command;

  nexus_memory_bytes_clear(&command, NEXUS_SIZEOF(command));
  command.aliases[0]    = alias;
  command.aliases_count = 1;
  command.subcommands   = children;
  command.executor_fn   = children == NULL ? terminal_test_execute : NULL;

  agora_repl_commandset_command_add(commands, command);
}

static void terminal_test_client(struct termios original) {
  AReplConfiguration configuration;
  ARepl             *repl;
  ACommandset       *root;
  ACommandset       *children;
  struct termios     restored;
  char               leaks[1024];

  agora_repl_configuration_initialize(&configuration);
  configuration.prompt                 = "ready> ";
  configuration.tab_completion_enabled = TRUE;
  configuration.completion_fn          = terminal_test_provider;

  repl     = agora_repl_create(&configuration);
  root     = agora_repl_commandset_create(repl);
  children = agora_repl_commandset_create(repl);

  terminal_test_add(root, "hello", NULL);
  terminal_test_add(root, "tools", children);
  terminal_test_add(root, "start", NULL);
  terminal_test_add(root, "status", NULL);
  terminal_test_add(root, "open", NULL);
  terminal_test_add(root, "empty", NULL);
  terminal_test_add(root, "broken", NULL);
  terminal_test_add(children, "build", NULL);

  agora_repl_run(repl, root);

  AGORA_CHECK(terminal_executions == 5);
  AGORA_CHECK(tcgetattr(STDIN_FILENO, &restored) == 0);
  AGORA_CHECK(restored.c_lflag == original.c_lflag);
  AGORA_CHECK(restored.c_iflag == original.c_iflag && restored.c_oflag == original.c_oflag && restored.c_cflag == original.c_cflag);
  AGORA_CHECK(restored.c_cc[VMIN] == original.c_cc[VMIN] && restored.c_cc[VTIME] == original.c_cc[VTIME]);

  agora_repl_destroy(repl);

  AGORA_CHECK(nexus_memory_leak_report(leaks, NEXUS_SIZEOF(leaks)) < NEXUS_SIZEOF(leaks));
  AGORA_CHECK(nexus_strings_string_contains(leaks, "0 leak(s)"));
  AGORA_CHECK(nexus_stdio_stdout_write_cstring("terminal-restored\n")->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);
  AGORA_CHECK(nexus_stdio_stdout_flush()->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code);
}

int main(void) {
  struct termios original;
  struct termios restored;
  int            status;

  AGORA_CHECK(openpty(&terminal_master, &terminal_slave, NULL, NULL, NULL) == 0);
  AGORA_CHECK(tcgetattr(terminal_slave, &original) == 0);
  terminal_original_flags = original.c_lflag;

  terminal_child = fork();

  AGORA_CHECK(terminal_child >= 0);

  if (terminal_child == 0) {
    AGORA_CHECK(dup2(terminal_slave, STDIN_FILENO) >= 0);
    AGORA_CHECK(dup2(terminal_slave, STDOUT_FILENO) >= 0);
    AGORA_CHECK(dup2(terminal_slave, STDERR_FILENO) >= 0);

    (void)close(terminal_master);
    (void)close(terminal_slave);
    terminal_master = -1;
    terminal_slave  = -1;

    terminal_test_client(original);

    return 0;
  }

  terminal_test_expect("ready> ");
  AGORA_CHECK(tcgetattr(terminal_slave, &restored) == 0);
  AGORA_CHECK((restored.c_lflag & (tcflag_t)ICANON) == 0 && (restored.c_lflag & (tcflag_t)ECHO) == 0);
  terminal_test_send("hellx\177\t");
  terminal_test_expect("hello ");
  terminal_test_send("\n");
  terminal_test_expect("hello-ran\nready> ");
  terminal_test_send("to\tbu\t");
  terminal_test_expect("tools build ");
  terminal_test_send("\n");
  terminal_test_expect("build-ran\nready> ");
  terminal_test_send("st\t");
  terminal_test_expect("sta");
  terminal_test_send("\t");
  terminal_test_expect("start\nstatus\n");
  terminal_test_send("\025open \"de\t");
  terminal_test_expect("open demo\\ file ");
  terminal_test_send("\n");
  terminal_test_expect("open-ran\nready> ");
  terminal_test_send("empty \t");
  terminal_test_expect("empty '' ");
  terminal_test_send("\n");
  terminal_test_expect("empty-ran\nready> ");
  terminal_test_send("broken \t");
  terminal_test_expect("Expected provider failure");
  terminal_test_expect("ready> broken ");
  terminal_test_send("\025hello\n");
  terminal_test_expect("hello-ran\nready> ");
  terminal_test_send("hello\033[\003");
  terminal_test_expect("\nready> ");
  terminal_test_send("\004");
  terminal_test_expect("terminal-restored\n");

  AGORA_CHECK(waitpid(terminal_child, &status, 0) == terminal_child);
  terminal_child = -1;

  AGORA_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  AGORA_CHECK(tcgetattr(terminal_slave, &restored) == 0);
  AGORA_CHECK(restored.c_lflag == original.c_lflag);
  AGORA_CHECK(restored.c_iflag == original.c_iflag && restored.c_oflag == original.c_oflag && restored.c_cflag == original.c_cflag);
  AGORA_CHECK(close(terminal_master) == 0);
  AGORA_CHECK(close(terminal_slave) == 0);

  return 0;
}
