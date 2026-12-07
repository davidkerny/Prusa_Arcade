// prusa_wolf3d: the input manager (engine/id_in.h) on the knob and the touch screen.
//
// platform/xbuddy/input.c samples the knob every millisecond and the touch screen when
// asked; here its virtual keys become Wolfenstein's keys:
//
//   in a level       touch left half top / bottom = the up / down arrows (walk),
//                    knob held 1 s = Escape (the menu); turning, clicks and the right
//                    half of the touch screen go through I_XBuddyTiccmd (wl_play.c)
//   anywhere else    knob turn = up / down arrow, click = Return (and "yes"),
//                    hold 1 s = Escape (back, "no")
//   held 10 s        "quit to the bootloader?"
//
// Wolf's menus look at a key now and then: a key from the knob stays down XB_KEY_MS and
// up XB_GAP_MS before the next one, so none gets lost.
#include "input.h"     // before wl_def.h: it packs every struct after it
#include "wl_def.h"

bool     Keyboard[sc_Last];
char     textinput[TEXTINPUTSIZE];
boolean  MousePresent;
boolean  Paused;
ScanCode LastScan;
int      JoyNumButtons;
boolean  forcegrabmouse;
bool     GrabInput;

boolean  xb_playing;       // wl_play.c: inside PlayLoop
int      xb_menu_depth;    // > 0: a menu or a "press a key" wait is up
boolean  xb_quit_prompt;   // wl_menu.c: ask "quit to the bootloader?"

#define XB_KEY_MS 70
#define XB_GAP_MS 40
#define QUEUE 8

static ScanCode queue[QUEUE];
static int q_head, q_count;
static ScanCode q_key;           // key from the queue that is down now
static uint32_t q_t;             // when it went down / up
static bool q_up_phase;
static uint32_t prev_vk;
static bool held_up, held_down;  // walking keys from the touch screen
static bool btn0, btn1;          // "buttons" of the control info: click / hold

boolean XB_InGame (void)
{
    return xb_playing && !xb_menu_depth && !demoplayback;
}

static void push_key (ScanCode k)
{
    if (q_count < QUEUE)
        queue[(q_head + q_count++) % QUEUE] = k;
}

static void key_down (ScanCode k)
{
    Keyboard[k] = true;
    LastScan = k;
}

static void run_queue (void)
{
    const uint32_t now = SDL_GetTicks();
    if (q_key)
    {
        if (now - q_t >= XB_KEY_MS)
        {
            Keyboard[q_key] = false;
            if (q_key == sc_Return) btn0 = false;
            if (q_key == sc_Escape) btn1 = false;
            q_key = 0;
            q_t = now;
            q_up_phase = true;
        }
        return;
    }
    if (q_up_phase && now - q_t < XB_GAP_MS)
        return;
    q_up_phase = false;
    if (!q_count)
        return;
    q_key = queue[q_head];
    q_head = (q_head + 1) % QUEUE;
    q_count--;
    q_t = now;
    key_down(q_key);
    if (q_key == sc_Return) btn0 = true;
    if (q_key == sc_Escape) btn1 = true;
}

void IN_ProcessEvents (void)
{
    const bool game = XB_InGame();
    const uint32_t vk = input_update(!game, demoplayback);
    const uint32_t pressed = vk & ~prev_vk;
    prev_vk = vk;

    if (input_take_quit_prompt())
    {
        if (game)
            push_key(sc_F10);      // CheckKeys: the quit question (wl_menu.c CP_CheckQuick)
        else
            xb_quit_prompt = true; // the main menu asks (wl_menu.c HandleMenu)
    }

    if (game)
    {
        // touch: walk while held
        const bool up = vk & VK_UP, down = vk & VK_DOWN;
        if (up != held_up) Keyboard[sc_UpArrow] = held_up = up;
        if (down != held_down) Keyboard[sc_DownArrow] = held_down = down;
        if (pressed & VK_START) push_key(sc_Escape);
    }
    else
    {
        if (held_up) Keyboard[sc_UpArrow] = held_up = false;
        if (held_down) Keyboard[sc_DownArrow] = held_down = false;
        if (pressed & VK_UP) push_key(sc_UpArrow);
        if (pressed & VK_DOWN) push_key(sc_DownArrow);
        if (pressed & VK_A) push_key(sc_Return);
        if (pressed & (VK_B | VK_START)) push_key(sc_Escape);
    }
    run_queue();
}

void IN_WaitAndProcessEvents (void)
{
    SDL_Delay(5);
    IN_ProcessEvents();
}

void IN_Startup (void)
{
    IN_ClearKeysDown();
}

void IN_Shutdown (void) {}

void IN_ClearKeysDown (void)
{
    LastScan = sc_None;
    // A key from the knob that is down now counts as used: up at once (its time still
    // runs, so the next one comes after the usual gap). Otherwise the click that left
    // the title screen would also pick the menu item under the cursor.
    for (int i = 0; i < sc_Last; i++)
        if (!((i == sc_UpArrow && held_up) || (i == sc_DownArrow && held_down)))
            Keyboard[i] = false;
    btn0 = btn1 = false;
}

void IN_ClearTextInput (void)
{
    memset(textinput, 0, sizeof(textinput));
}

void IN_ReadControl (ControlInfo *info)
{
    int mx = 0, my = 0;

    IN_ProcessEvents();

    if (Keyboard[sc_UpArrow])
        my = -1;
    else if (Keyboard[sc_DownArrow])
        my = 1;
    if (Keyboard[sc_LeftArrow])
        mx = -1;
    else if (Keyboard[sc_RightArrow])
        mx = 1;

    static const byte DirTable[] = {
        dir_NorthWest, dir_North, dir_NorthEast,
        dir_West,      dir_None,  dir_East,
        dir_SouthWest, dir_South, dir_SouthEast
    };
    info->x = mx * 127;
    info->xaxis = mx;
    info->y = my * 127;
    info->yaxis = my;
    info->button0 = btn0;
    info->button1 = btn1;
    info->button2 = false;
    info->button3 = false;
    info->dir = DirTable[((my + 1) * 3) + (mx + 1)];
}

ScanCode IN_WaitForKey (void)
{
    ScanCode result;
    xb_menu_depth++;
    for (result = LastScan; !result; result = LastScan)
        IN_WaitAndProcessEvents();
    LastScan = 0;
    xb_menu_depth--;
    return result;
}

void IN_StartAck (void)
{
    xb_menu_depth++;
    IN_ProcessEvents();
    IN_ClearKeysDown();
    xb_menu_depth--;
}

boolean IN_CheckAck (void)
{
    xb_menu_depth++;
    IN_ProcessEvents();
    xb_menu_depth--;
    return LastScan != sc_None;
}

void IN_Ack (void)
{
    xb_menu_depth++;
    IN_StartAck();
    do
        IN_WaitAndProcessEvents();
    while (!IN_CheckAck());
    xb_menu_depth--;
}

boolean IN_UserInput (longword delay)
{
    longword lasttime = GetTimeCount();
    boolean got = false;

    xb_menu_depth++;
    IN_StartAck();
    do
    {
        IN_ProcessEvents();
        if (IN_CheckAck())
        {
            got = true;
            break;
        }
        SDL_Delay(5);
    }
    while (GetTimeCount() - lasttime < delay);
    xb_menu_depth--;
    return got;
}

int  IN_MouseButtons (void) { return 0; }
boolean IN_JoyPresent (void) { return false; }
void IN_SetJoyCurrent (int joyIndex) { (void)joyIndex; }
int  IN_JoyButtons (void) { return 0; }
void IN_GetJoyDelta (int *dx, int *dy) { *dx = *dy = 0; }
void IN_GetJoyFineDelta (int *dx, int *dy) { *dx = *dy = 0; }
bool IN_IsInputGrabbed (void) { return false; }
void IN_CenterMouse (void) {}
