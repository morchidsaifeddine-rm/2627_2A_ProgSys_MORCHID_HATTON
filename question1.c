#include <unistd.h>
#include <errno.h>
#include <stdlib.h>

static const char WELCOME_MESSAGE[] =
    "Bienvenue dans le Shell ENSEA.\n"
    "Pour quitter, tapez 'exit'.\n";

static const char PROMPT[] = "enseash % ";

/*
 * Write an entire message to standard output.
 * Handle partial writes and interrupted system calls.
 */
static int write_message(const char *message, size_t length)
{
    while (length > 0)
    {
        ssize_t bytes_written =
            write(STDOUT_FILENO, message, length);

        if (bytes_written < 0)
        {
            if (errno == EINTR)
                continue;

            return -1;
        }

        if (bytes_written == 0)
            return -1;

        message += bytes_written;
        length -= bytes_written;
    }

    return 0;
}

static int display_welcome(void)
{
    return write_message(WELCOME_MESSAGE,
                         sizeof(WELCOME_MESSAGE) - 1);
}

static int display_prompt(void)
{
    return write_message(PROMPT,
                         sizeof(PROMPT) - 1);
}

int main(void)
{
    if (display_welcome() == -1)
        return EXIT_FAILURE;

    if (display_prompt() == -1)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
























