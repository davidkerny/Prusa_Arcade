/*
 * BRender's token table with prusa_carma's const predefined tokens (engine/brender/core/fw/
 * token.c, #ifdef PRUSA_CARMA) against upstream's linked list: make unit-test builds this
 * twice, once with each token.c, and the two dumps must be identical (same tokens, same
 * order, same lookups, new tokens created the same way).
 */
#include "brender.h"

#include <stdio.h>
#include <string.h>

char* gMem_names[256]; /* port/mem_track.c names memory classes from Dethrace's table */

void BR_CALLBACK _BrBeginHook(void) {
}

void BR_CALLBACK _BrEndHook(void) {
}

static br_token all[4096];

int main(void) {
    br_int_32 n, i;
    br_token t, type;
    static br_token types[] = { BRT_INT_32, BRT_FLOAT, BRT_FIXED };

    BrBegin();
    printf("count %d\n", BrTokenCount(NULL));
    printf("count *_I32 %d\n", BrTokenCount("*_I32"));
    n = BrTokenFindMany("*", all, BR_ASIZE(all));
    printf("findmany %d\n", n);
    for (i = 0; i < n; i++) {
        printf("%d %s %d\n", all[i], BrTokenIdentifier(all[i]), BrTokenType(all[i]));
    }
    for (t = 0; t < 600; t++) { /* by value (predefined: below 541), out of range too */
        const char* id = BrTokenIdentifier(t);
        printf("value %d %s %d\n", t, id ? id : "(null)", BrTokenType(t));
    }
    printf("find WIDTH_I32 %d\n", BrTokenFind("WIDTH_I32"));
    printf("find WID*_I32 %d\n", BrTokenFind("WID*_I32"));
    printf("identifier %s\n", BrTokenIdentifier(BRT_HEIGHT_I32));
    printf("type %d\n", BrTokenType(BRT_HEIGHT_I32));
    t = BrTokenFindType(&type, "WIDTH", types, BR_ASIZE(types));
    printf("findtype WIDTH %d %d\n", t, type);

    /* new tokens go first in the walk */
    t = BrTokenCreate("PRUSA_TEST_I32", BR_NULL_TOKEN);
    printf("create %d type %d again %d\n", t, BrTokenType(t), BrTokenCreate("PRUSA_TEST_I32", BR_NULL_TOKEN));
    printf("create existing %d\n", BrTokenCreate("WIDTH_I32", BR_NULL_TOKEN));
    printf("create badtype %d\n", BrTokenCreate("PRUSA_BAD_I32", BRT_FLOAT));
    t = BrTokenCreate("PRUSA_SECOND_F", BR_NULL_TOKEN);
    printf("create2 %d %s type %d\n", t, BrTokenIdentifier(t), BrTokenType(t));
    printf("after create %s %d\n", BrTokenIdentifier(BRT_WIDTH_I32), BrTokenType(BRT_WIDTH_I32));
    printf("count %d\n", BrTokenCount(NULL));
    n = BrTokenFindMany("PRUSA_*", all, BR_ASIZE(all));
    for (i = 0; i < n; i++) {
        printf("new %d %s\n", all[i], BrTokenIdentifier(all[i]));
    }
    n = BrTokenFindMany("*", all, 5);
    for (i = 0; i < n; i++) {
        printf("first %d %s\n", all[i], BrTokenIdentifier(all[i]));
    }
    printf("find *_F %d\n", BrTokenFind("*_F"));
    BrEnd();
    return 0;
}
