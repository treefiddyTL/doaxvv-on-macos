#define wmain launcher_wmain
#include "../src/doaxvv-fix.c"
#undef wmain

int wmain(void)
{
    FILE *stream = tmpfile();
    if (!stream) {
        fprintf(stderr, "Cannot create temporary log stream.\n");
        return 1;
    }

    log_message(stream, "Test message %d\n", 42);
    rewind(stream);
    char line[128];
    unsigned year, month, day, hour, minute, second;
    int number, end = 0;
    int valid = fgets(line, sizeof(line), stream) &&
        sscanf(line, "[%4u-%2u-%2uT%2u:%2u:%2uZ] Test message %d%n",
               &year, &month, &day, &hour, &minute, &second, &number, &end) == 7 &&
        end == 38 && line[end] == '\n' && line[end + 1] == '\0' &&
        year >= 2020 && month >= 1 && month <= 12 && day >= 1 && day <= 31 &&
        hour <= 23 && minute <= 59 && second <= 59 && number == 42;
    fclose(stream);
    if (!valid) {
        fprintf(stderr, "Log message did not contain a valid UTC timestamp.\n");
        return 1;
    }
    puts("Log timestamp check passed.");
    return 0;
}
