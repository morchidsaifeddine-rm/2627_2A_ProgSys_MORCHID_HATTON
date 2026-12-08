#include <unistd.h>

static const char WELCOME_MESSAGE[] =
    "Bienvenue dans le Shell ENSEA.\n"
    "Pour quitter, tapez 'exit'.\n";

static const char PROMPT[] = "enseash % ";

int main(void)
{
    write(STDOUT_FILENO, WELCOME_MESSAGE,
          sizeof(WELCOME_MESSAGE) - 1);

    write(STDOUT_FILENO, PROMPT,
          sizeof(PROMPT) - 1);

    return 0;
}
