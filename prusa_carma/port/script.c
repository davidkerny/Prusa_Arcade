/* Test scripts, see script.h. */
#include "script.h"

#include "dethrace_scancodes.h"
#include "key_names.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static script_step_t steps[SCRIPT_MAX_STEPS];
static int n_steps;
static const uint32_t no_keys[8];

typedef struct {
    const char* name;
    unsigned code;
} key_name_t;

#define X(n) { #n, SCANCODE_##n },
static const key_name_t key_names[] = { KEY_NAME_LIST(X) };
#undef X

static int key_code(const char* name) {
    unsigned i;
    for (i = 0; i < sizeof(key_names) / sizeof(key_names[0]); i++) {
        if (strcasecmp(key_names[i].name, name) == 0) {
            return (int)key_names[i].code;
        }
    }
    return -1;
}

static char args[SCRIPT_MAX_ARGS][32];
static int n_args;

int script_args(char** out, int max) {
    int i;
    for (i = 0; i < n_args && i < max; i++) {
        out[i] = args[i];
    }
    return i;
}

int script_load(const char* path) {
    FILE* f;
    char line[256];
    int line_no = 0;

    n_steps = 0;
    n_args = 0;
    f = fopen(path, "r");
    if (f == NULL) {
        printf("script: cannot open %s\n", path);
        return -1;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char* hash;
        char* tok;
        char* save;
        script_step_t* s;

        line_no++;
        hash = strchr(line, '#');
        if (hash != NULL) {
            *hash = '\0';
        }
        tok = strtok_r(line, " \t\r\n", &save);
        if (tok == NULL) {
            continue;
        }
        if (strcmp(tok, "args") == 0) {
            /* game options for this script: "args -lomem" */
            while ((tok = strtok_r(NULL, " \t\r\n", &save)) != NULL) {
                if (n_args == SCRIPT_MAX_ARGS) {
                    printf("script %s:%d: too many args\n", path, line_no);
                    fclose(f);
                    return -1;
                }
                snprintf(args[n_args++], sizeof(args[0]), "%s", tok);
            }
            continue;
        }
        if (n_steps == SCRIPT_MAX_STEPS) {
            printf("script %s:%d: too many steps\n", path, line_no);
            fclose(f);
            return -1;
        }
        s = &steps[n_steps];
        memset(s, 0, sizeof(*s));
        s->frame = (unsigned)strtoul(tok, NULL, 10);
        if (n_steps > 0 && s->frame <= steps[n_steps - 1].frame) {
            printf("script %s:%d: frames must ascend\n", path, line_no);
            fclose(f);
            return -1;
        }
        tok = strtok_r(NULL, " \t\r\n", &save);
        if (tok == NULL) {
            printf("script %s:%d: keys missing (use - for none)\n", path, line_no);
            fclose(f);
            return -1;
        }
        if (strcmp(tok, "-") != 0) {
            char* key_save;
            char* k = strtok_r(tok, "+", &key_save);
            while (k != NULL) {
                int code = key_code(k);
                if (code < 0) {
                    printf("script %s:%d: unknown key %s\n", path, line_no, k);
                    fclose(f);
                    return -1;
                }
                s->keys[code >> 5] |= 1u << (code & 31);
                k = strtok_r(NULL, "+", &key_save);
            }
        }
        while ((tok = strtok_r(NULL, " \t\r\n", &save)) != NULL) {
            if (strcmp(tok, "shot") == 0 || strcmp(tok, "mem") == 0) {
                char* arg = strtok_r(NULL, " \t\r\n", &save);
                if (arg == NULL) {
                    printf("script %s:%d: %s needs a name\n", path, line_no, tok);
                    fclose(f);
                    return -1;
                }
                snprintf(tok[0] == 's' ? s->shot : s->mem, sizeof(s->shot), "%s", arg);
            } else if (strcmp(tok, "reset") == 0) {
                s->reset = 1;
            } else if (strcmp(tok, "quit") == 0) {
                s->quit = 1;
            } else if (strcmp(tok, "attract") == 0) {
                s->attract = 1;
            } else if (strcmp(tok, "freeze") == 0) {
                s->freeze = 1;
            } else if (strcmp(tok, "screen") == 0) {
                char* arg = strtok_r(NULL, " \t\r\n", &save);
                if (arg == NULL || atoi(arg) < 0 || atoi(arg) > 8) {
                    printf("script %s:%d: screen needs a step 0-8\n", path, line_no);
                    fclose(f);
                    return -1;
                }
                s->screen = (uint8_t)(atoi(arg) + 1);
            } else {
                printf("script %s:%d: unknown command %s\n", path, line_no, tok);
                fclose(f);
                return -1;
            }
        }
        n_steps++;
    }
    fclose(f);
    return n_steps;
}

const script_step_t* script_at(unsigned frame) {
    int i;
    for (i = 0; i < n_steps; i++) {
        if (steps[i].frame == frame) {
            return &steps[i];
        }
        if (steps[i].frame > frame) {
            break;
        }
    }
    return NULL;
}

const uint32_t* script_keys(unsigned frame) {
    int i;
    const uint32_t* keys = no_keys;
    for (i = 0; i < n_steps && steps[i].frame <= frame; i++) {
        keys = steps[i].keys;
    }
    return keys;
}

unsigned script_last_frame(void) {
    return n_steps > 0 ? steps[n_steps - 1].frame : 0;
}
