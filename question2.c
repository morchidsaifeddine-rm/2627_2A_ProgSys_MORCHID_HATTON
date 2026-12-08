#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

#define BUFFER_SIZE 1024

static const char WELCOME_MESSAGE[] =
    "Bienvenue dans le Shell ENSEA.\n"
    "Pour quitter, tapez 'exit'.\n";

static const char PROMPT[] = "enseash % ";

static const char READ_ERROR[] =
    "Error: unable to read command.\n";

static const char FORK_ERROR[] =
    "Error: unable to create child process.\n";

static const char EXEC_ERROR[] =
    "Error: command execution failed.\n";

static const char WAIT_ERROR[] =
    "Error: unable to wait for child process.\n";

static const char COMMAND_TOO_LONG[] =
    "Error: command too long.\n";

/*
 * Write an entire message to the specified file descriptor.
 * Handle partial writes and interrupted system calls.
 */
static int write_message(int fd, const char *message, size_t length)
{
    while (length > 0)
    {
        ssize_t bytes_written = write(fd, message, length);

        if (bytes_written < 0)
        {
            if (errno == EINTR)
                continue;

            return -1;
        }

        if (bytes_written == 0)
            return -1;

        message += bytes_written;
        length -= (size_t)bytes_written;
    }

    return 0;
}

static int display_welcome(void)
{
    return write_message(STDOUT_FILENO, WELCOME_MESSAGE,
                         sizeof(WELCOME_MESSAGE) - 1);
}

static int display_prompt(void)
{
    return write_message(STDOUT_FILENO, PROMPT,
                         sizeof(PROMPT) - 1);
}

static int display_error(const char *message, size_t length)
{
    return write_message(STDERR_FILENO, message, length);
}

/*
 * Read one command, remove the newline and terminate the string.
 * Discard commands that exceed the buffer capacity.
 * Return the command length + 1, 0 on end of input,
 * -1 on read error and -2 if the command was too long.
 */
static ssize_t read_command(char *command, size_t capacity)
{
    size_t length = 0;
    char character = '\0';
    int overflow = 0;

    while (1)
    {
        ssize_t bytes_read = read(STDIN_FILENO, &character, 1);

        if (bytes_read < 0)
        {
            if (errno == EINTR)
                continue;

            return -1;
        }

        if (bytes_read == 0)
            break;

        if (character == '\n')
            break;

        if (length < capacity - 1)
            command[length++] = character;
        else
            overflow = 1;
    }

    command[length] = '\0';

    if (overflow)
    {
        if (display_error(COMMAND_TOO_LONG,
                          sizeof(COMMAND_TOO_LONG) - 1) == -1)
            return -1;

        return -2;
    }

    /* Nothing read and no newline: the input was closed (<ctrl>+d). */
    if (length == 0 && character != '\n')
        return 0;

    /* + 1 so that an empty line is not mistaken for end of input. */
    return (ssize_t)length + 1;
}

/*
 * Replace the child process with the requested command.
 * This function never returns: either exec succeeds
 * or the child process exits.
 */
static void run_child(const char *command)
{
    execlp(command, command, (char *)NULL);

    display_error(EXEC_ERROR, sizeof(EXEC_ERROR) - 1);
    _exit(EXIT_FAILURE);
}

/*
 * Wait for the child process, retrying if interrupted.
 */
static int wait_for_child(pid_t pid)
{
    while (waitpid(pid, NULL, 0) == -1)
    {
        if (errno == EINTR)
            continue;

        return -1;
    }

    return 0;
}

/*
 * Create a child process to execute a simple command.
 * A fork or wait failure is reported but does not stop the shell.
 */
static int execute_command(const char *command)
{
    pid_t pid = fork();

    if (pid == -1)
    {
        return display_error(FORK_ERROR,
                             sizeof(FORK_ERROR) - 1);
    }

    if (pid == 0)
        run_child(command);

    if (wait_for_child(pid) == -1)
    {
        return display_error(WAIT_ERROR,
                             sizeof(WAIT_ERROR) - 1);
    }

    return 0;
}

/*
 * Read, execute and repeat until the input is closed
 * or an unrecoverable error occurs.
 */
static int shell_loop(void)
{
    char command[BUFFER_SIZE];

    while (1)
    {
        if (display_prompt() == -1)
            return -1;

        ssize_t result = read_command(command, sizeof(command));

        if (result == -2)
            continue;

        if (result == -1)
        {
            display_error(READ_ERROR, sizeof(READ_ERROR) - 1);
            return -1;
        }

        if (result == 0)
            return 0;

        if (command[0] == '\0')
            continue;

        if (execute_command(command) == -1)
            return -1;
    }
}

int main(void)
{
    if (display_welcome() == -1)
        return EXIT_FAILURE;

    if (shell_loop() == -1)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}