#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>

#define BUFFER_SIZE 1024
#define MAX_ARGUMENTS 128
#define EXEC_FAILURE 1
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

/* Split the line in place, keeping a NULL at the end of argv. */
static int parse_command(char *line, char *arguments[])
{
    int count = 0;

    while (*line != '\0') {
        while (isspace((unsigned char)*line))
            line++;

        if (*line == '\0')
            break;

        if (count == MAX_ARGUMENTS)
            return -1;

        arguments[count++] = line;

        while (*line != '\0' && !isspace((unsigned char)*line))
            line++;

        if (*line != '\0')
            *line++ = '\0';
    }

    arguments[count] = NULL;

    return count;
}

static int wait_for_child(pid_t pid, int *status)
{
    while (waitpid(pid, status, 0) == -1) {
        if (errno != EINTR)
            return -1;
    }

    return 0;
}

static void run_child(char *const arguments[])
{
    execvp(arguments[0], arguments);

    /* We only reach this point if exec fails. */
    (void)display_error("Error: command execution failed.\n");

    _exit(EXEC_FAILURE);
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

static int execute_command(char *const arguments[], CommandResult *last)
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
        run_child(arguments);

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
    char *arguments[MAX_ARGUMENTS + 1];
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

        int count = parse_command(command, arguments);

        if (count == -1) {
            if (display_error("Error: too many arguments.\n") == -1)
                return -1;
            continue;
        }

        if (count == 0)
            continue;

        if (count == 1 &&
            strncmp(arguments[0], "exit", sizeof("exit")) == 0)
            break;

        if (execute_command(arguments, &last) == -1)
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