#include "parser.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void expect(const char *input, int expected_argc,
                   const char *const expected[])
{
    char buf[256];
    strncpy(buf, input, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    char *argv[16];
    int argc = parse_line(buf, argv, 16);
    assert(argc == expected_argc);
    for (int i = 0; i < argc; ++i) {
        if (strcmp(argv[i], expected[i]) != 0) {
            fprintf(stderr, "FAIL: argv[%d]='%s' expected '%s'\n",
                    i, argv[i], expected[i]);
            assert(0);
        }
    }
}

int main(void)
{
    { const char *e[] = {"ls"};            expect("ls", 1, e); }
    { const char *e[] = {"ls", "-la"};     expect("ls -la", 2, e); }
    { const char *e[] = {"ls", "-la", "/tmp"};
      expect("  ls   -la   /tmp  ", 3, e); }
    { const char *e[] = {"echo", "hello world"};
      expect("echo \"hello world\"", 2, e); }
    { const char *e[] = {"echo", "a b c"};
      expect("echo 'a b c'", 2, e); }

    /* Aspas não fechadas */
    {
        char buf[64] = "echo \"unterminated";
        char *argv[8];
        assert(parse_line(buf, argv, 8) == -1);
    }

    puts("test_parser: OK");
    return 0;
}
