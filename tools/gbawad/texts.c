// The engine's DeHackEd texts (deh_text.h) as data for tools/gba_wad.py.
// Compiled with the firmware's ARM compiler and never run: gba_wad.py reads
// these symbols straight out of the object file.
#include "deh_text.h"

// Every string followed by a NUL, in textnum_t order.
#define XB_TEXT(id, s) s "\0"
const char gbawad_texts[] = DEH_TEXTS(XB_TEXT);
#undef XB_TEXT

// The text numbers gba_wad.py needs (GbaWadUtil uses the same ranges).
const unsigned short gbawad_text_ids[] = {
    NUMTEXTS, TXT_E1TEXT, TXT_T6TEXT, TXT_SKY1, TXT_SKY4, TXT_FLOOR4_8, TXT_RROCK19,
};
