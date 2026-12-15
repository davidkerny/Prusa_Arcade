/*
 * port/script.c on a PC: a good script parses as written, bad ones are refused with a line
 * number. Usage: script_test DIR (writes its scripts there).
 */
#include "script.h"

#include "dethrace_scancodes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(c)                                                       \
    do {                                                               \
        if (!(c)) {                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);       \
            failures++;                                                \
        }                                                              \
    } while (0)

static int held(const uint32_t* keys, unsigned code) {
    return (keys[code >> 5] >> (code & 31)) & 1;
}

static int load_text(const char* dir, const char* name, const char* text) {
    char path[512];
    FILE* f;
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    f = fopen(path, "w");
    if (f == NULL) {
        printf("cannot write %s\n", path);
        exit(2);
    }
    fputs(text, f);
    fclose(f);
    return script_load(path);
}

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : ".";
    const script_step_t* s;
    const uint32_t* k;

    CHECK(load_text(dir, "good.tmp",
              "# comment\n"
              "1 - mem start\n"
              "10 RETURN shot menu\n"
              "12 -\n"
              "20 up+x reset   # trailing comment\n"
              "30 UP+X+LSHIFT shot race mem race quit\n")
        == 5);
    CHECK(script_last_frame() == 30);
    s = script_at(1);
    CHECK(s != NULL && strcmp(s->mem, "start") == 0 && s->shot[0] == '\0' && !s->quit);
    s = script_at(10);
    CHECK(s != NULL && strcmp(s->shot, "menu") == 0 && held(s->keys, SCANCODE_RETURN));
    CHECK(script_at(11) == NULL);
    k = script_keys(11);
    CHECK(held(k, SCANCODE_RETURN));
    k = script_keys(12);
    CHECK(!held(k, SCANCODE_RETURN));
    k = script_keys(25);
    CHECK(held(k, SCANCODE_UP) && held(k, SCANCODE_X) && !held(k, SCANCODE_LSHIFT));
    s = script_at(20);
    CHECK(s != NULL && s->reset);
    s = script_at(30);
    CHECK(s != NULL && s->quit && strcmp(s->shot, "race") == 0 && strcmp(s->mem, "race") == 0);
    CHECK(held(s->keys, SCANCODE_LSHIFT));
    k = script_keys(0);
    CHECK(!held(k, SCANCODE_RETURN) && !held(k, SCANCODE_UP));

    CHECK(load_text(dir, "bad_key.tmp", "1 RETRUN\n") == -1);
    CHECK(load_text(dir, "bad_order.tmp", "5 -\n5 RETURN\n") == -1);
    CHECK(load_text(dir, "bad_cmd.tmp", "5 - jump\n") == -1);
    CHECK(load_text(dir, "no_keys.tmp", "5\n") == -1);
    CHECK(load_text(dir, "no_name.tmp", "5 - shot\n") == -1);

    if (failures == 0) {
        printf("script_test: OK\n");
    }
    return failures != 0;
}
