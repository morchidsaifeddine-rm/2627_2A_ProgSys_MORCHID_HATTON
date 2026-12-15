#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>

#define BUFFER_SIZE 1024
#define EXEC_NOT_FOUND 127
#define EXEC_CANNOT_RUN 126
#define NUMBER_BUFFER_SIZE 32
#define DECIMAL_BASE 10
#define NS_PER_SECOND 1000000000LL
#define NS_PER_MS 1000000LL

static const char WELCOME_MESSAGE[] =
    "Bienvenue dans le Shell ENSEA.\n"
    "Pour quitter, tapez 'exit'.\n";

static const char PROMPT[] = "enseash % ";
static const char BYE_MESSAGE[] = "Bye bye...\n";

enum ReadResult {
    READ_FAILED = -1,
    READ_EOF,
    READ_OK,
    READ_TOO_LONG
};

typedef struct {
    int available;
    int status;
    unsigned long long elapsed_ms;
} CommandResult;

/* A single write may not send the whole message. */
static int write_message(int fd, const char *message, size_t length)
{
    while (length > 0) {
        ssize_t written = write(fd, message, length);

        if (written == -1 && errno == EINTR)
            continue;

        if (written <= 0)
            return -1;

        message += written;
        length -= (size_t)written;
    }

    return 0;
}

static int write_text(int fd, const char *text)
{
    return write_message(fd, text, strnlen(text, BUFFER_SIZE));
}

static int display_error(const char *message)
{
    return write_text(STDERR_FILENO, message);
}

static int display_welcome(void)
{
    return write_text(STDOUT_FILENO, WELCOME_MESSAGE);
}

/* Convert the number to decimal without using printf. */
static int write_number(unsigned long long value)
{
    char digits[NUMBER_BUFFER_SIZE];
    size_t pos = sizeof(digits);

    do {
        digits[--pos] = '0' + (char)(value % DECIMAL_BASE);
        value /= DECIMAL_BASE;
    } while (value != 0);

    return write_message(STDOUT_FILENO, digits + pos,
                         sizeof(digits) - pos);
}

static int display_prompt(const CommandResult *last)
{
    if (!last->available)
        return write_text(STDOUT_FILENO, PROMPT);

    const char *prefix;
    int code;

    if (WIFEXITED(last->status)) {
        prefix = "enseash [exit:";
        code = WEXITSTATUS(last->status);
    } else if (WIFSIGNALED(last->status)) {
        prefix = "enseash [sign:";
        code = WTERMSIG(last->status);
    } else {
        return write_text(STDOUT_FILENO, PROMPT);
    }

    if (write_text(STDOUT_FILENO, prefix) == -1 ||
        write_number((unsigned long long)code) == -1 ||
        write_text(STDOUT_FILENO, "|") == -1 ||
        write_number(last->elapsed_ms) == -1)
        return -1;

    return write_text(STDOUT_FILENO, "ms] % ");
}

/* Read one line and discard extra bytes if the buffer is full. */
static enum ReadResult read_command(char *command, size_t capacity)
{
    size_t length = 0;
    int overflow = 0;
    char character;

    while (1) {
        ssize_t count = read(STDIN_FILENO, &character, 1);

        if (count == -1 && errno == EINTR)
            continue;

        if (count == -1)
            return READ_FAILED;

        if (count == 0) {
            if (length == 0 && !overflow)
                return READ_EOF;
            break;
        }

        if (character == '\n')
            break;

        if (length < capacity - 1)
            command[length++] = character;
        else
            overflow = 1;
    }

    command[length] = '\0';

    return overflow ? READ_TOO_LONG : READ_OK;
}

static int wait_for_child(pid_t pid, int *status)
{
    while (waitpid(pid, status, 0) == -1) {
        if (errno != EINTR)
            return -1;
    }

    return 0;
}

static void run_child(const char *command)
{
    execlp(command, command, (char *)NULL);

    /* We only reach this point if exec fails. */
    int code = errno == ENOENT ? EXEC_NOT_FOUND : EXEC_CANNOT_RUN;

    if (display_error("Error: command execution failed.\n") == -1)
        _exit(EXIT_FAILURE);

    _exit(code);
}

/* Convert the full interval, including a possible second boundary. */
static unsigned long long elapsed_ms(struct timespec start,
                                     struct timespec end)
{
    long long seconds =
        (long long)end.tv_sec - (long long)start.tv_sec;

    long long nanoseconds =
        (long long)end.tv_nsec - (long long)start.tv_nsec;

    return (unsigned long long)
        ((seconds * NS_PER_SECOND + nanoseconds) / NS_PER_MS);
}

static int execute_command(const char *command, CommandResult *last)
{
    struct timespec start, end;

    if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
        (void)display_error("Error: clock_gettime failed.\n");
        return -1;
    }

    pid_t pid = fork();

    if (pid == -1)
        return display_error("Error: fork failed.\n");

    if (pid == 0)
        run_child(command);

    if (wait_for_child(pid, &last->status) == -1) {
        (void)display_error("Error: waitpid failed.\n");
        return -1;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &end) == -1) {
        (void)display_error("Error: clock_gettime failed.\n");
        return -1;
    }

    last->elapsed_ms = elapsed_ms(start, end);
    last->available = 1;

    return 0;
}

static int shell_loop(void)
{
    char command[BUFFER_SIZE];
    CommandResult last = {0};

    while (1) {
        if (display_prompt(&last) == -1)
            return -1;

        enum ReadResult result =
            read_command(command, sizeof(command));

        if (result == READ_FAILED) {
            (void)display_error("Error: read failed.\n");
            return -1;
        }

        if (result == READ_TOO_LONG) {
            if (display_error("Error: command too long.\n") == -1)
                return -1;
            continue;
        }

        if (result == READ_EOF) {
            if (write_text(STDOUT_FILENO, "\n") == -1)
                return -1;
            break;
        }

        if (strncmp(command, "exit", sizeof("exit")) == 0)
            break;

        if (command[0] == '\0')
            continue;

        if (execute_command(command, &last) == -1)
            return -1;
    }

    return write_text(STDOUT_FILENO, BYE_MESSAGE);
}

int main(void)
{
    if (display_welcome() == -1 || shell_loop() == -1)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}