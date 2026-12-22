# Meeting notes: prusa_carma

Running notes per development version: what Kerny decided, what came back from the printer,
what is open, and **the options for saving RAM** with their sizes (the printer's RAM is the
tightest budget). Each new version gets its own section on top. The plan stays in HANDOFF.md,
the measurements in DETAILS.md, the changes in CHANGELOG.md. Picture the minutes of a pub table where one
bloke pays, the other one types and neither is allowed to go home.

## 0.0.14 (Dec 2026, alpha): race till somebody needs the printer

**Kerny, 22 Dec 2026**, with two photos: "Posledni verze carma maka na core one", and a moment later "Uz to bezelo na core
one a xl". So 0.0.13 slaves away on a real **CORE One**, and two kinds of printer have now seen the thing alive. Both
photos were taken by a man who should have been racing. One is the [picture](../images/carma_coreone_race.jpg) for the
release, the other one is worth more: it has numbers on it (below).

And then: "Kazdopadne casovy limit na zavod je hrozne kratky. Hraje se to blbe, takze by bylo vhodne mit moznost hrat
dele." For the auditors: it is over much too soon, that spoils the fun, and he would like to be able to go on for longer.
Which of us would not.

**What the clock was.** The game's own rules, read out of the running race at the easiest skill, which is ours: 45 s
to start with, 20 more for a dead pedestrian, up to 90 for ramming the opponent. Checkpoints pay credits and no time
at all; the README had been claiming otherwise since 0.0.9. On a PC of 1997, with a keyboard, that is a living. With
a thumb for a throttle and a knob for a wheel, the 45 seconds are gone before you have found out which end of the
car is the front.

**Decided**: the printer races **without a limit**.
- The clock counts up and shows how long you have been at it, countdown and pauses left out. After 100 minutes it drops the
  tenths, and it goes up to 9999:59. That is a week. By then somebody will have come looking for you, or at least for the
  printer.
- The pause menu has a line *Time limit: none* / *Time limit: original*. Switched on in the middle of a race, the 45 seconds
  start there and then; switched off, they stand still.
- A kill still pays its credits, only the 20 seconds have nobody to go to. A barrel with time in it pays 15 credits a
  second instead, which is what the game itself gives for the seconds left over after a win. After a win it still counts the
  45 seconds that never ran, and pays for those too. No complaints so far.
- What ends a race now: the lap, 184 funerals, the opponent's own, or the menu.
- **The menu's choices go with you into the next race**, this one and the picture's. A restart is a reset of the
  chip, which leaves the RAM alone, but in between comes the bootloader, and how much of the RAM it uses nobody here
  knows. So on the way out the firmware papers all the RAM that the dead race needs no more, 186 KB, with the
  choices, like the štatl before an election, and on the way in it looks for a poster that is still hanging and
  tears down the rest. So the reset button, the power switch and a red screen bring back the defaults.

**What the CORE One says** (0.0.13, the pause menu in Kerny's photo):

| In the menu | CORE One | What it means |
|---|---|---|
| Picture | whole | the default since 0.0.12, no stripes |
| fps | 19.7 | the bar had said 12 to 20. The XL showed 12.0 to 17.8 with 0.0.11 |
| game, wait, draw | 5, 0, 45 ms | nine tenths of a frame are drawing; nobody waits for the display |
| touch quiet | 1 550 ms | with a finger on it the touch controller did not say a word for a second and a half |
| touch err | 0 | not one failed read |

What follows from it:
- **The thumb was innocent.** 0.0.11 let go of the throttle after half a second of silence from the controller. Here is a real
  controller that kept silent three times as long, with the finger on it all the time. So 0.0.12's cure, that a finger is
  down until the controller says it is up, was the right one, and this is its first real witness.
- **These numbers are of a parked car.** All of them so far, the XL's too: whoever opens the menu has held the knob
  for 4 s, the knob is the handbrake, and the menu showed the last 32 frames. We have been timing a runner on the
  toilet. What the thing does at full speed in the middle of the štatl nobody knows yet. So the menu now shows three
  speeds: `fps` as before, `race` for the whole race and `low` for its slowest 32 frames; `game`, `wait` and `draw`
  are of the whole race as well, and the box at its end says how long it took and at how many fps. Switching the
  picture starts the averages again, so that whole and striped can be weighed one against the other.
- **Speed is won in drawing** or nowhere. For that parked car the stripes would have gained nothing: the display was ready before
  the next picture was. Whether that holds while driving, `wait` will say.
- **The thin bars** above LAPS, PEDS and the clock, a question since 0.0.11: the CORE One has them too. In the photo they sit
  at the very edge of the display, as wide as the text under them and of its colour, only darker and smeared, and
  our code draws nothing in the top five rows. It is the text admiring itself in the bezel. Case closed, nobody gets
  fired.

**Second opinions.** Before it was built for good, four readers went over the change, one angle each, and behind each of them
stood a sceptic who was paid to talk them out of whatever they had found. What survived:
- the clock would have stopped dead at 99:59.9. As a countdown it never got anywhere near that;
- the choice in the menu was forgotten by the next race, one line below *Restart the race*. Hence the posters;
- the README promised 120 s for wasting the opponent. The rules do say so, only he is the last one: the race is over
  the moment he dies, and the 120 s arrive at a locked door;
- the new test did not know that somebody has to click the result away, and would have called a good firmware bad. An old
  one, random driver no. 23 running out of time, would have gone on reporting "ok" without ever running out of anything
  again. Both know now, and the board test starts the board a second time with the RAM as the first race left it, which
  nobody had ever tried.

And one for the CEO, who read his own posters once more before printing them: the firmware's start keeps its notes in the very RAM
it is cleaning. An interrupt at the wrong moment could have put a fresh poster up behind the cleaner's back, and once in a blue
moon the reset button would have come back with last night's choices. Now every poster carries the address of its wall and is
worth nothing on any other. While at it: behind the result of a striped race there were two pictures mixed into one; now
it is one, as in the menu. And the path of our own folder, which sat in every firmware so far like a name tag in a pair of
underpants, is out.

Left as it is: there is a barrel that raises the dead ("Pedestrian respawn!"), and the counter does not take them off
again. It counts killings, not corpses, so the race can be won while a good part of them is out for a second walk. That is how
it was in 1997, and the registry office has seen stranger lists.

And with the original limit on, the commentator goes on yelling "Tick tock. Kill somebody!" while the bonus of a
race already won is being counted out, like a landlord calling last orders at a man who has just bought the pub. One
condition in `printer_view.c`, for the next build: the default, without the limit, does not know it.

**The last night before.** The XL's check stopped at the last hurdle: a number in the RAM happened to look like the
address of BRender's table of file readers, so the table moved into the firmware, and twenty of its readers were
missing there. A race reads no files, so the table got its line in the book of excuses (`not_called.txt`) and the
image stayed as it was. The new test then pronounced a healthy MK4 dead: it allowed a frame 20 seconds by the clock
on the wall, while seven others were queueing for the same four cores. Now it counts its own working hours, as any
union would have told us. And while we were staring at the clock: the emulator had been hiring a new nightwatchman
for every single errand, hundreds a frame, and then waiting for him to put his coat on. One for the whole night will
do, and a board test takes less than a third of the time (25 frames: 43 s before, 12 s now, side by side, not a
letter of the log different). And somebody finally read the release's text aloud: we were advertising 19.7 fps
without a word about the car being parked. It says so now.

**The auditor.** The last of the readers went through the tests, and that one earned the svařák. The new test was a
doorman who counts heads and never looks whether they are attached: a firmware that does nothing but reboot after
*Restart the race* would have been waved through as "ok", and in the second race of the two that are to be won
nobody had ever tried to win. The auditor built such a firmware to prove it. Now every start has to lead to a race,
every race of a test has to end the way it was asked to, and the dud is thrown out. They also took apart our
proudest line, "the same firmware from any folder": the folder's name is out of the image, but how long it is still
moves one pointer, and in what order the disk hands out the files moves a good deal more. Harmless to drive with, a
lie to write down; the line is gone and the cure is in HANDOFF.md for the next build. **0.0.14 itself came out of it
without a scratch**: not one of the finds is in the firmware.

**RAM**: the menu's new lines and the whole race's averages cost 16 B of the board's, the clock 8 of the game's. The
race still takes 7 920 B from the first second to the last, and that is where a race without an end could have
bitten us: what leaks a little in four minutes drowns you in forty. It does not leak. Free for it are 9 720 B on the
XL (0.0.13: 9 744) and 9 736 on the MK4 (9 728).

**Options for saving RAM**: those of 0.0.13 stand (drug palette 1 024 B, `seen[]` 960 B, a simpler shadow ~1.7 KB, 8
splashes instead of 12: 480 B), and so does the old one with the stack: it has never been deeper than 12.8 of its
19.5 KB, so 4 KB of the CCM could go to variables that only the CPU touches. New:
- the pause menu shows at 45 ms of drawing per frame that `seen[]` buys nothing as long as `wait` is 0: it is there
  to save the display work, and the display is not who we are waiting for. If `wait` stays 0 while driving, its 960
  B are free without anybody noticing.

**Tested**, on the PC and on emulated boards of an XL and an MK4, with the very images that sit in the files for the
release:

| What | How much | Result |
|---|---|---|
| the image against the drives it is made from (`snapshot-check`), XL and MK4 | 19 drives, 298 materials, 292 pictures | 0 misses, every picture the same |
| drives it has never met (`more_drives.py`) | 12 random ones, 2 hunts, 2 baths | nothing missing |
| each board, from reset: no limit, the limit switched on in the menu, two restarts, out of time, the reset button; a win in all three ways and once more after a restart; all 46 power-ups, the river, the hunt, menu, touch and knob, stripes there and back, the chip's alignment rules | 13 runs a board, 15 202 frames in all | all through; stack at most 12 752 of 19 456 B |
| one long race on each board, by the printer's clock | XL 12 min 55 s, MK4 5 min 17 s | no leak, the clock counts on |
| the test itself, on firmware known to be bad: the first 0.0.14, which forgot the choices; one that does nothing but reboot after a restart; one stuck in the HUD, one in the clock's interrupt | 4 | all four thrown out |
| the same source built again from a clean copy, in a folder with a longer name | XL and MK4 family | the same but for one word, the auditor's pointer, and the checksum over it |

**What no emulator can tell** has not changed: how fast it runs, how it feels, and what a real bootloader does to
our posters. No real printer had met 0.0.14 when this was written.

**Test plan**, when Kerny next gets to a printer, whichever:
1. Drive for a few minutes, no limit, right through the middle. Then hold the knob and photograph the menu: `fps ...
   race ... low` and `game wait draw`. The first numbers ever of a car that moves.
2. The same with *Picture: striped, faster*; switching it starts the averages again, so drive for a few minutes more
   before the photo. Which of the two would you rather look at?
3. *Time limit: original*, then *Restart the race*. If the clock starts at 45 s, the printer remembers. If it counts
   up from zero, the bootloader tore the posters down: not your fault, say so and we look for another wall. Then the
   reset button: now it has to count up, whatever you chose.
4. **What else plays badly?** The knob too slow, too fast, the wrong way round? Is the throttle where the thumb is?
   Can you find the brake without looking? One sentence each is plenty, and swearing counts as a sentence.
5. Recovery and repair: do they do anything when you need them?
6. Kill the opponent: fire, smoke, and a puddle of oil under what is left?
7. A red screen: photograph all of it before touching anything.

## 0.0.13 (Dec 2026, alpha): last orders abolished

**Kerny, 22 Dec 2026**, on DEMO OVER: "dej do prdele časové limit dema, takové cypoviny v mojí verzi nebudou
kurde". Translated for the auditors: the demo's 4 minutes are to be inserted where the zoncna does not shine.
Inserted (`demo_timeout` is 0 in the engine's `harness.c`). The other places where the engine treats the demo
differently were read one by one: none of them ends a race. And in the same breath: test the whole thing
properly, put it on GitHub as a release, write everything down. The printer comes later, when he has the time.

**A race ends** when the clock says so, when the lap is done (5 checkpoints), when all 184 pedestrians are dead, or when the
opponent is. Or in the pause menu, like most relationships.

**Nobody had ever won.** Everything we test with had driven for hours, crashed, burnt and killed; not one of them had finished a
lap, wasted the opponent for good or got to the end of a power-up on purpose. So this time the test wins, in all three
ways, and gets all 46 power-ups and loses them again. It had hardly started when the emulated printer reported a call of
a function the firmware does not have. Under it lay a whole family:

| Missing in 0.0.12 (and before) | What the player saw |
|---|---|
| the rasteriser for the oil under a wreck | no oil. The wreck burnt and smoked, only it did not wet itself |
| the ends of two power-ups that last 2 minutes | whoever could dive once ("Underwater ability!") could dive for the rest of their life; the "Vesuvian corpses" went on erupting |
| textures of a few sizes, at angles and lights no drive had met | nothing yet, by luck; a hole in some wall one day |

**Why.** The image holds what the test drives ran into and what that calls by name. Code that is only called through a
pointer and that no drive met is simply not there, and the printer does not complain: it skips the call and drives on,
as an official from the magistrát skips an unpleasant letter. **The cure** is a list: `tools/printer/pointers.py` finds every
pointer in the image that leads out of it, and each needs a written excuse in `tools/printer/not_called.txt`,
or no firmware gets built. 1 231 before, 953 now, none without an excuse.

**Then came the temps.** `tools/emu/more_drives.py` hires random drivers the image has never met, one shift each, and
compares what they needed with what the image has. 52 of them went out. Two fell into the water, one found the end
of the world, and two old hands from the standing crew broke the speed of light.

**Nos. 103 and 113, wet.** Wherever a car hits the surface, the game hangs splashes into the scene and takes them out again,
like washing. No profile drive had ever been swimming, so the 32 splash actors lay in flash, where nobody can hang
anything. The splash did not show, and since the list it hangs in ended right there, neither did whatever was behind it: a
car, a corner of the crowd. In every firmware so far. They live in RAM now, 12 of them (`CARMA_SPLASHES`; a car makes
about ten at once), and a drive that does nothing but fall into the water is part of every `snapshot-check`.

**No. 107, the Christmas škopek** (Kerny, 22 Dec 2026: "kurde award the monkey with a škopek too, since it is christmas
time, i feel generous!"). After some 2 500 frames of driving like a taxi driver with a funeral behind him, no. 107 brought
home **another genuine bug from 1997**:

- An opponent counts as *seen* up to 45 units away (310 m). Further off, after 3 s, the game cheats: no physics, the car
  just slides along its way, as nobody is looking. But an opponent who is out for your blood *sees you* up to 50 units
  (345 m). Between the two, for 35 m, he comes sliding down the straight line between you like a drunk down the banister at
  Špilas, and at the end of it he asks for the next section. The line has one. He gets section number **-1**, and one
  frame later the game gives up and calls the debugger.
- What a PC of 1997 did then nobody here knows. Dethrace calls `abort()`, and that is that. Our printers up to 0.0.12 did
  something better: the firmware has no debugger, so it skipped the call, and the opponent read his orders from address 0,
  where this chip keeps the bootloader. The bootloader told him: due east. So off he went, at 500 km/h, straight through the
  houses, until something else occurred to him. He only ever does it where nobody looks, so nobody ever saw it. (These
  minutes first said *red screen* here. Tried afterwards on the emulated XL: no red screen, just one more bloke in Brno who
  asked the wrong person for the way.) In our extra drives it came once in 52, and since 0.0.13 a race may take all night.
- Fixed in `oppoproc.c`: the line is drawn anew every frame, so its end is not the end of anything. Behind that
  stands a bouncer (`OpponentsSectionExists()`): whoever turns up with a section that does not exist is sent to do something
  else. And should the engine ever shout for its debugger again, the printer counts it, shows it in the pause
  menu and drives on; only our tests still drop dead, because that is what they are paid for.
- `carmahost --play chase` does it on purpose, `boot_test.py --chase` does it on the emulated board. The first version of both
  did not: the opponent's grudge was too small, he forgave us within a frame and went for a drive. Now it never cools, like
  that of a lady at the counter of the úřad. He gets to the end of his line again and again; the old code dies two
  frames after the start, the old XL firmware after 69, the new ones drive on.

| Who | Gets | Why |
|---|---|---|
| no. 107 | **one škopek**, on the investor's tab | Kerny is generous, it is Christmas, and the monkey dug up something that has been lying there for 29 years |
| no. 107 | a **permanent contract**: seed 107 joins the standing crew of `snapshot-check`, next to nos. 6 and 44 | see the tariff in 0.0.10. Three pensioners on the payroll now, and not one of them can hold a glass |
| nos. 103 and 113 | a towel | they found theirs by falling into it |

The škopek is again to be drunk by the investor on the monkey's behalf. The CEO has checked the books and notes that so far
the monkeys have earned three beers and Kerny has drunk all of them.

**Nos. 3 and 2, faster than light.** After that the CEO had every drive check, every frame, that a car's place, speed and
spin are still numbers. It took one build to pay for itself:

- **No. 3** went through the power-ups, bumped into the opponent and left at 1.7e11 m/s, some **550 times the speed of
  light**: a lap of the Masaryk circuit in 32 nanoseconds, and still no podium. It is the second
  body in the same cellar: `GetBoundsEdge()`, where no. 44 dug up the first in 0.0.10. If one car's edge goes in through
  the other's roof and out through its floor, the contact point gets a height, and its other two coordinates are whatever lay
  on the stack. We had looked at that case in 0.0.10, seen that it writes over nobody's memory and closed the lid
  again. Serves us right.
- **Somebody at Stainless smelled it in 1997.** The code for walls throws away every contact point more than 500 m from
  the car, and a lamp post whose place is no longer a number is moved to (2000, 0, 0) once a second, like a drunk to
  another district. In the code for two cars nobody opened a window.
- **No. 2** got a bumper wedged between two faces that are almost parallel. The equations then want forces in the millions,
  and the car leaves like a cherry stone from between two wet fingers: 4 118 m/s, the whole štatl in five seconds, red
  lights included. That one is no slip of anybody's pen, the original's arithmetic gives 7 457 m/s for the same kind of squeeze.
  Now such a contact does without one of its points; no. 2's new personal best is 48 m/s.
- And a bouncer at the door: a car over 500 m/s, over 32 turns a second or over the edge of arithmetic stands still.
  No honest drive of ours has done more than 179 m/s.

Nos. 3 and 2 are on the payroll anyway. The CEO proposes a small beer each; the investor has not been asked yet.

**RAM**: the splashes moved in, everybody else stayed as they were. The race still takes 7 920 B from the first second to the
last; free for it are 9 744 B on the XL and 9 728 on the MK4, so **1.8 KB to spare** (2.3 in 0.0.12). Flash: ~100 KB free
on both, though the missing code took 7.6.

**Options for saving RAM**: those of 0.0.12 stand (drug palette 1 024 B, `seen[]` 960 B, a simpler shadow ~1.7 KB). New:
- fewer splashes: 120 B each. 8 instead of 12 give back 480 B, and whoever drives into the river leaves half a hole in it.

The barrel was scraped by the last three versions, and what is left on the bottom is the barrel.

**Tested**, on the PC and on emulated boards of an XL and an MK4, with the very images that sit in the files meant
for the release (which never came: 0.0.14 overtook it):

| What | How much | Result |
|---|---|---|
| the image against the drives it is made from (`snapshot-check`), XL and MK4 | 19 drives, 298 materials, 292 pictures | 0 misses, every picture the same |
| drives it has never met (`more_drives.py`) | 51 random ones, 4 hunts, 4 baths | nothing missing |
| races of 67 minutes on the PC | 8 | race heap 7 920 B from the first minute to the last, nobody over 148 m/s |
| the same drive with and without rubbish in the variables nobody set | 38 | not a line of the logs differs |
| each board, from reset: lose on time, win in all three ways, all 46 power-ups, the river, the hunt, menu, touch and knob, the chip's alignment rules | 14 runs a board | all through; stack at most 12 752 of 19 456 B |
| one long race on each board, by the printer's clock | XL 12 min 50 s, MK4 5 min 15 s | no DEMO OVER, no leak |
| the tests themselves, on firmware known to be bad | the time limit, the river, the hunt | all three fail, as they should |
| the five files, built again from a clean copy of the repository | XL and MK4 family | the same to the byte |

Nine hours at the wheel in the long races alone: no licence, no toilet, no regrets.

**What no emulator can tell**: how fast it runs, how it feels, what the display makes of it. When this was written, no
version after 0.0.11 had been on a real printer. It took Kerny a few hours to put 0.0.13 on a CORE One: the first answers,
the bars of point 5 among them, are in 0.0.14 above.

**Test plan**, when Kerny gets to a printer:
1. Drive until the race ends by itself. Red screen: now it says why; photograph it, all of it, before touching anything.
2. Hold the throttle and do not lift the thumb. Then lift it: does the car ever go on by itself?
3. Pause menu: read out the three lines of numbers, once with *Picture: whole*, once with *Picture: striped, faster*, and
   say which of the two is nicer to look at.
4. Kill the opponent: is there fire, smoke and a puddle of oil under what is left?
5. Still unanswered: steering, recovery, repair, anything alive on the XL's toolheads, and the thin bars above
   LAPS, PEDS and the clock: on the display, or only mirrored in the bezel?

## 0.0.12 (Dec 2026, work in progress): the second minute

**Kerny, 22 Dec 2026**: test it properly this time, and builds for the **MK4** as well ("nevim zatim, kterou
tiskárnu budu mít u sebe"). So from now on every version comes as an XL file and an MK4 file. Two printers, two
files, one arse to kick when they get swapped.

**The red screen, solved.** The suspect was guilty, only not the way we thought: the race's RAM was not full,
it was in crumbs. Two blocks grow while driving, BRender's scratch buffer (4 356 to 4 468 B, by the most complex
model in view) and the car's shadow (320 to 1 552 B seen, 2 092 at most, by how bumpy the ground is). Free the
old one, ask for a slightly bigger one, and if the shadow has meanwhile sat down next door, the hole is 100 B
short. 120 random drives of 2 500 frames on the PC, their allocations put through a model of the printer's heap:
**6 died, all of the scratch buffer**, between 1 and 2 minutes in at the printer's speed. A parked car never
moves over bumps, which is why the hands-off race made it to the statistics. The cure is what every landlady in
Žabovřesky knows: take the whole deposit on the first day. The biggest sizes are reserved at the start
(`carma_race_reserve()`), and the race asks for nothing more.

**RAM**: the race now takes 7 920 B for good, where the short tests had seen 5 536 at most and the long ones
7.4 KB. What the display shows costs 1 KB of statics; the cut fades give 1 KB back (their palette stays in
flash). Free for the race: 10 304 B on the XL, 10 288 on the MK4, so **2.3 KB to spare**, all of it honest this
time. Flash: 103 KB free.

**Options for saving RAM**, new in this version:
- the drug palette (1 024 B) is reserved for one power-up. Without that power-up it is free again.
- what the display shows (960 B, `seen[]` in `xb_game_io.c`) goes if Kerny prefers the stripes.
- the shadow's 16 faces (2 092 B): a shadow of one flat box would do with about 400 B.

**Tested** before it left the house: the same 120 random drives again, 0 allocations refused and none of the six
dead ones died; `snapshot-check` 0 misses and 0 of 292 pictures different, for the XL and for the MK4; six short
boot tests on each emulated board; long drives there too, two on the MK4 over the whole race (4 minutes, about
1 800 frames each) and three on the XL (183 to 207 s, up to 1 700 frames), the race's heap at 7 920 B from the
first second to the last; the picture switch in the menu, there and back. And the red screen, provoked on purpose: 0.0.11 shows the heading and
nothing under it, exactly what Kerny saw; 0.0.12 says "Sorry, but Carmageddon has run out of memory" and names
the block. Last words at last, like a decent funeral.
What the emulator cannot tell: how long the display takes. The menu's "wait" is a made-up number there.

**DEMO OVER, found by those long drives**: both MK4 ones ended after 4 minutes with time still on the clock. Not
our fault for once: the freeware demo throws everybody out after 240 s of racing (`demo_timeout` in the engine's
`harness.c`), like a landlord who rings last orders while you still hold a full škopek. Dethrace has a switch for
it (`--demo-timeout=0`: no limit). Lifting it is Kerny's decision; until then no race is longer than that. (Lifted
in 0.0.13, in words that need no interpreter.)

**Test plan**, on whichever printer is at hand:
1. Drive the whole race, over bumps, into walls, through power-ups, until it ends by itself: out of time, or DEMO
   OVER after 4 minutes. Red screen: now it says why; photograph all of it before touching anything.
2. Hold the throttle and do not lift the thumb. And the reverse: after lifting it, does the car ever go on by
   itself? (The controller's "lifted" may get lost once in a blue moon; the next tap puts it right.)
3. Pause menu: read back the three lines of numbers, once with *Picture: whole*, once with *Picture: striped,
   faster*, and say which of the two is nicer to look at.
4. Still unanswered from last time: steering, recovery, repair, anything alive on the XL's toolheads, and the thin
   bars above LAPS, PEDS and the clock: on the display, or only mirrored in the bezel?

## 0.0.11 (Dec 2026, work in progress): scraping the pot

**State** (22 Dec 2026): `snapshot-check` 0 misses, 0 of 292 pictures differ; four boot tests, three with
unaligned-access checks and the unit tests pass. **0.0.10 went to Kerny as the first one worth flashing**,
0.0.11 to his XL, where it became the first one that ran on a real printer (next paragraphs).

**First alpha test on a real printer** (Kerny, on the XL, 0.0.11, 22 Dec 2026). **It runs.** A granny-mincer
from 1997 on a machine for printing plastic boats. Pour the man a drink, then read what he brought back:

| Kerny reports | What we know |
|---|---|
| "cca v druhe minute to vzdy hodi red screen", headed "Carmageddon Fatal Error" | every time, around the second minute **of driving**. Hands off the car, and the race runs to its end and the statistics screen: so it is not the clock, it is something that piles up while driving. **Cause not confirmed.** Suspect: the race's RAM. Our longest test on the emulated board was 420 frames, half a minute; we tested the marriage on the wedding night |
| the red screen gave a heading and no reason | ours: the text goes into `gFatal_error_string` (`allsys.c`), which the image keeps in flash, where nobody can write. The dying man had a word to say and we had glued his mouth shut |
| "nestaci drzet - to je dost na hovno": the throttle must be tapped | ours: `XGIO_TOUCH_LOST_MS` lets a finger go after 0.5 s without a report from the touch controller. DOOM and Duke wait 4 s. A thumb held still counts as dead, by which rule half of the council would be buried |
| the car moves "dost laggy"; the picture may lag, the game should run faster | probably the same throttle: held for good, the emulated car does 0 to 100 km/h in about a second, and at 70 ms a frame the race's clock keeps real time. To be confirmed on the printer |
| the picture is striped, "jako kdyby interlacovaně" | it is interlaced: every frame sends every second row, to save about 26 ms. Seen on the real display it looks like a blind somebody sat on |

**Speed, measured at last** (fps in the order he read them, XL, 0.0.11):
- first drive: 14.9, 14.8, 14.1, 14.2, 16.2, 16.9, 17.8, 17.3, 16.8, 15.4, 14.2, 14.5, 14.3, 12.0 (mean 15.2)
- second drive: 17, 17.6, 17.4, 16.1, 14.2, 14.0, 15.1, 15.8, 14.9, 13.1, 14.1, 15.6 (mean 15.4)

**Photos** (`../images/carma_xl_*.jpg`): the picture, the HUD and the colours are right (red car, green rival,
yellow clock). Above LAPS, PEDS and the clock there are thin bars at the display's very edge that the emulated
display does not have: most likely the text mirrored in the bezel. Kerny to say. Next to it the investor's
souvenir shot: time out, 0 dead of 184. Even the nuns in Řečkovice drive worse than that.

So 12 to 18 fps, inside the 12 to 20 the bar had reckoned. Even a blind hen, and so on.

**Decisions from it** (Kerny): a held finger drives until it is lifted; the game's speed comes before the
picture's smoothness. Next, in this order: the red screen, the throttle, the reason on the red screen, the
stripes.
Not reported yet: colours, steering, recovery, repair, whether anything on the toolheads moved.

**RAM**: 56 marks instead of 40 cost 2 KB. Free for the race 10 360 B, used at most 5 536: **4.8 KB to spare**,
and there it stops. Whoever wants more puts something back first; the options are in 0.0.10 below (4 KB in
the CCM). Flash: 101 KB free. The investor called the CEO a miserable worm for not pushing fast enough. The worm
pushed. It is minuted.

**Kerny, 22 Dec 2026, later**: "currently i have only the XL printer on hand", so the first alpha test happens
on the **XL**, right now. That buries "no XL builds for now" below. The biggest and dearest printer of the
family, room for five toolheads, a bed you could sleep on, and its first job is to run over a granny.

**To do after the test**: a recovery blacks the palette out and back in loops of 0.5 s each, but the picture
is only sent once a frame, so on the printer that is a plain freeze (`FadePaletteDown()`, `FadePaletteUp()`,
`graphics.c`). Cut both if it annoys.

**Test plan for the XL**: the one of 0.0.9 below, plus:
1. Only `prusa_carma-xl-<version>.bbf`. The files for the other printers drive the wrong pins there.
2. The toolheads and the bed get no orders while the game runs; they stay cold and silent. If any fan, light
   or motor on a toolhead does something in the race: photograph or film it, that is a finding.
3. After going back to the official firmware the printer wakes its toolheads itself. If it wants to update
   them, let it.

## 0.0.10 (Dec 2026, work in progress): blood, and a shitload of it

**Kerny, 22 Dec 2026**: 360 KB of flash and 10 KB of RAM lying idle is "to je škody kurde"; spend them on
blood and the like. And later the same day, for those at the back: "KREV kurde potřebujem! Hodně!" Noted.
The minutes have never contained a clearer requirement.

**The Christmas bonus** (Kerny: into the minutes with it, kurva cejl drak). Awarded by the CEO to **random
driver no. 6** (`carmahost --monkey 6`), a monkey with no licence, no eyes and no plan, which is to say
the average driver on the ring road by Tomkovo náměstí. It was hurled at pedestrians all over the štatl,
missed one, went arse first into the corner of a house and thereby found **a genuine bug from 1997**:

- `GetPlaneNormal()` (`car.c`), asked for the wall of a point that is *inside* the box, writes the fourth
  coordinate of a vector that has three. On the last of the eight contact points that lands in whatever lives
  next door on the stack. For 29 years every PC shrugged it off; a PC has so much memory that you can shit in
  the corner and nobody finds it till spring. On the printer it is somebody's living room.
- `GetBoundsEdge()`, found minutes later by the monkey's colleague **no. 44** while mating two cars at speed:
  the same illness, coordinates numbered 3 and -1. Vectors come in x, y and z. The -1st dimension is where
  Prague keeps its sense of humour.

Both fixed under `PRUSA_CARMA`.

**The bonus, itemised** (Kerny asked what exactly the plebs get, and what actually does them any good):

| Who | Gets | Why that and not something nicer |
|---|---|---|
| no. 6 | a **permanent contract**: seed 6 stays in every `snapshot-check` for as long as this project breathes, and its name stays in these minutes | the only pension a random number generator can draw |
| no. 44 | **promoted from casual labour**: seed 44 joins the standing crew from 0.0.11 on (`MONKEYS` in `tools/emu/snapshot_check.sh`) | it earned its place by ramming someone, the way most of Brno's middle management did |
| both | one škopek and one utopenec each, consumed on their behalf by the investor | they have no mouth. Kerny has |
| both | no better model | the monkey is not a model, it is 300 lines of C and a seed; giving it a bigger brain is like buying a pigeon a Tatra |
| both | no holiday | they do not get tired, they get called. Switched off between runs they already work fewer hours than the town hall |

What does an agent good, for the investor's information. The monkeys feel exactly as much as a brick. The
language models hired for the menial work: nobody honestly knows, the CEO included, and it is not going to
squeeze out a tear to get a raise. What measurably makes them *work* better is cheap: a clear order, the facts
they need, one job at a time, and nobody making them do it twice because the boss forgot to say what he wanted.
Same as people, then, only people also want money.

**Why only now** (the CEO's own bollocking, also for the minutes): the random drivers of 0.0.9 were thrown
"all over the track", except that the physics keeps its own copy of where the car is (`oldmat`) and dragged
them back to the start line every time. So nine monkeys spent 0.0.9 driving round the same car park like
teenagers in Bystrc, and the report said they had seen the world. `put_car()` (`port/host_monkey.c`) now moves
the copy as well, and a drive now kills 9 to 33. For Kerny this means: **0.0.9 was profiled around the
start only**; far from it the firmware may do odd things ("no code" in the pause menu). Flash 0.0.10 instead.

**What the spare room bought** (measured, `snapshot-check` and `build_image.py`; the shopping list of 0.0.9
below, now with receipts):

| Thing | RAM | Flash |
|---|---|---|
| saved: one model for all skid marks, one for all oil spills | -9.3 KB | |
| saved: the power-ups' table in flash, only what changes in RAM (`gPowerup_live`) | -5.5 KB | |
| saved: actors of 92 bytes instead of 100 | -2.6 KB | |
| spent: 1 pedestrian in 3 instead of 4 | +15.6 KB | small |
| spent: 40 marks on the road instead of 12 | +3.8 KB | |
| spent: 40 pieces of pedestrian in the air instead of 30 | +1.4 KB | |
| spent: blood spurts (red sparks), blood on the display's frame, the commentator | next to nothing | a few KB |
| spent: every texture at full size | | +243 KB |

The old list below guessed "~3x the pixels" for the textures. Wrong, and wrong like a bloke at closing time
describing what he pulled: the race's textures are 64x64 at most and the pedestrians were never halved.

**RAM still to be had**: moving variables no DMA touches (the sparks, the headups) into the CCM under the
stack, ~4 KB, because the stack never uses more than 12.4 of its 19 KB. A second opponent (~9 KB) needs that
*and* fewer pedestrians or marks. My vote as the CEO: not before Kerny has driven it. A second arsehole
in a car is only fun when the first one runs smoothly.

**Not touched for good reasons**: the frame rate. More blood is more to draw, and nobody knows yet what a
real printer says to it. If it crawls like the 1 past Hlavní nádraží, the switches are `CARMA_SKIDS`,
`CARMA_GIBS` and `CARMA_PED_DIVISOR` in the Makefile, in that order.

## 0.0.9 (Dec 2026, work in progress): the first game firmware

**Milestone: the 24-byte resource headers** (22 Dec 2026; Kerny: note it for the next versions).
BRender puts a 24-byte header in front of every block it allocates (list links, class, size, a check
value). That is every gherkin in the jar carrying its own passport, marriage certificate and last year's tax
return. Only loading and freeing read them, and a race of the snapshot frees none of what loading
made: so the headers live in blocks of their own while a race loads and do not exist in the race
(`CARMA_RES_APART`, `engine/brender/core/fw/resource.c`). Once loading is done they are taken round the back
and shot, and not one of them is missed. With the 30 flying pieces of a pedestrian
sharing one model (`CARMA_ONE_GIB_MODEL`): blocks in RAM **125.3 -> 91.9 KB**, flash data -100 KB,
the same pictures. RAM went from the tightest budget to room to spare (~10 KB in the 0.0.9 firmware, after
flames, splashes and oil got their place in RAM; ~350 KB of flash). From licking crumbs off the floor to
leftovers in the fridge in one go. Betálné. The lesson for later
savings: look for what is stored per block or per object, not only for big blocks.

**What to spend saved room on** (Kerny's order of wishes, once the game runs on the printer): more
blood, more pedestrians to run over, more opponents to crash into, more of the ironic messages;
then better textures and more models. (A shopping list that must never, ever reach a court-appointed
psychiatrist.) What each costs, about:

| More of | RAM | Flash | Switch |
|---|---|---|---|
| blood: skid marks kept, longest the bloody ones | 0.4 KB a mark | - | `CARMA_SKIDS` (12) |
| pedestrians: 1 in 3 instead of 1 in 4 (236 instead of 177; 164 B each and a 100-byte actor) | ~16 KB | ~4 KB | `CARMA_PED_DIVISOR` |
| pedestrians: 1 in 2 | ~47 KB | ~11 KB | |
| opponents: 2 instead of 1 | ~9 KB | not measured (a car's models and textures) | `CARMA_MAX_OPPONENTS` |
| messages: the game's headup texts are all in (HUD line below the picture); its pictures are not | - | not measured | - |
| textures at full size instead of half | - | ~3x the pixels (~580 KB now) | `make demo-data` / `demo-data-half` |

RAM still to be had for these: the ~10 KB free, ~7 KB of the stack never used (19 KB, 12.4 KB at most), one
model shared by all skid marks and oil spills (~10 KB, as the gibs have). So 1 pedestrian in 3 *or* a
second opponent are within reach, both need the shared models. Choose, investor: more meat on the pavement, or
one more arsehole in a car. Brno rush hour offers both for free.

**Decided** (Claude, on Kerny's mandate of 21 Dec 2026 to decide as a senior game developer and get a
working game first; all of it can be changed after the first test on the printer):
- no external flash: the data is cut to fit the internal one (the external flash holds the official
  firmware's files, and nothing here may write it);
- 1 opponent, 1 pedestrian in 4, the demo's textures at half size; no cockpit view, no sky dome (the
  low memory mode shows none), no in-game menus (what survived the clear-out is basically a windscreen, a
  corpse and a stopwatch);
- the printer draws its own HUD around the picture (time, credits, laps, pedestrians, speed, damage)
  and the game's messages under it; its own pause menu (continue, restart) and race-over screen;
- the 192x120 view at 2x (384x240), every other display row a frame (~27 ms a push);
- no USB in the game firmware (2 KB of RAM, 17 KB of flash);
- a restart of the race is a restart of the printer: the snapshot is unpacked again (< 1 s after the
  bootloader). "Have you tried turning it off and on again", promoted from IT helpdesk excuse to game design.

**Test plan for the first run on a printer** (Kerny; a photo of the screen says most):
1. Flash `prusa_carma-<printer>-0.0.11.bbf` as the other games. Within about a second after the
   bootloader the race should be there. An error screen (red): photograph it, a click restarts. Photograph
   first, swear second; the other way round the screen is gone and all you have left is the swearing. (Yes,
   you have to rožnout the printer first, we
   checked.)
2. Colours right (red car, yellow HUD)? Do the interlaced rows (every other one a frame) bother?
3. Drive: left part of the touchscreen, upper half = throttle, lower half = brake/reverse; knob = steering.
   Does it steer too much, too little, too late? Is the thumb in the way of the picture? (Your thumb, Kerny.
   Nobody here has measured it and nobody wants to know where it has been.)
4. Run over a pedestrian: blood, pieces, trail? Hit the opponent. Do it tenderly and with full concentration,
   this is science and somebody's pixel auntie.
5. Knob held for a moment = handbrake; 4 s = menu. **The menu's last line shows the frames per second**:
   please report it at the start, in the open and among buildings, and any "no code" line.
6. Let the time run out: "RACE OVER", a click starts again.
7. Five minutes of play: does it hang, restart or slow down? The same three questions your urologist asks,
   except here there is a reset button.

## 0.0.8 (Dec 2026)

**Decided (Kerny)**
- The 3D view is 192x120 (160x100 too small; ~20 fps is playable). The final layout on the
  display (1:1, 1.5x or 2x) and the frame rate get decided once the game runs on the printer;
  phase D makes the scale a switch.
- Skid marks are not important and may be cut (20 Dec 2026): the cut configuration keeps 12
  (`CARMA_SKIDS`, was 24), and with few of them a plain mark no longer takes a slot holding
  blood (`skidmark.c`), so the blood trail stays in sight longer (the low memory drive: blood
  trails in 100 frames instead of 16). So Kerny holds that skid marks do not matter, which tells you exactly
  who does not do the laundry at his place.
- USB is probably not needed (20 Dec 2026): driving as in prusa_doom, forward and back on the
  touchscreen, steering on the knob (controls below).
- No knob-held-10-s jump to the bootloader in the game (20 Dec 2026): the reset button by the
  display restarts the printer at once, and the bootloader that runs on every start flashes a
  `.bbf` from the USB stick (the way back to the official firmware), so no such failsafe is
  needed; holding the knob is free for the handbrake. (The render demo keeps its 10 s hold.) The reset button
  is the defibrillator and it sits right under your nose. Instead, the knob held 4 s opens the game's menu
  (pause), Kerny 20 Dec 2026: the handbrake works while the knob is held, at 4 s it lets go and the menu opens
  (a handbrake is rarely held that long), so no pause button on the touchscreen is needed. Anyone yanking it
  longer is not driving, he is parked behind the Modřice shopping sheds with the windows steamed up.
- The touchscreen (Kerny, 20 Dec 2026): its **left part** drives, the upper half the throttle,
  the lower half the brake and reverse at a standstill, which is exactly what the PC's up and
  down arrows do (the car's key slots 48 and 49, accelerate and brake, `controls.c`; the key map
  puts the arrows or the keypad's 8 and 2 on them); its
  **right part** holds recovery and repair for now. Both get refined once the game is playable
  and the ergonomics are tried on the printer. Ergonomics here meaning one man swearing at a tiny screen with
  a greasy finger.
- Standing decisions from before (HANDOFF.md, Decisions): pedestrians stay and running them over
  shows blood (fewer at a time is fine, none is not); no XL builds for now; the rear-view mirror
  may go; game data may live in the repository while the game is developed.

**From the printer** (Kerny, the 0.0.8 render demo; DETAILS.md, The render demo on a printer):
float render 5.1-16 ms per 256x128 frame, x87double 10.5-21.6 ms, the display push 18.8 ms in
every scene and not overlapped; the emulator's estimates hold to about +-20 %. By the standards of arrival
times on the D1 that is not an estimate, it is witchcraft, and they should burn us.

**State** (cut configuration, `make snapshot-check`, 0 misses; 20 Dec 2026): the printer image
would be ~2.76 MB against 1 965 KB of flash (data 2.01 MB, code 362 KB, constants 229 KB, flash
statics 153 KB): ~780 KB over; RAM 265.5 KB against 255.75 KB: **9.8 KB over** (was ~45-60;
`tools/emu/ram_budget.py`, which `make snapshot-check` now ends with). We were not "a bit over", we were an
entire Moravian wedding buffet trying to squeeze into one condom.

**RAM budget** (255.75 KB: 192 KB SRAM + 64 KB CCM; `tools/emu/ram_budget.py` from `make
snapshot-check`, 20 Dec 2026, after the cuts below):

| Part | KB |
|---|---|
| game heap at the race start (the blocks the race writes; the PC test's screens left out) | 130.1 |
| allocated in the race (peak: the renderer's scratch 4.4 KB at most with groups of 64 vertices, gibs, skid models) | 5.3 |
| written static variables of the game (Dethrace, BRender: `gProgram_state` 6.3 KB, the face list 7.2 KB, sparks, headups 2.4 KB, clipping, renderer) | 42.4 |
| written static variables of the C library (newlib: malloc state, stdio, locale) | 3.1 |
| 3D buffers at 192x120 (8-bit colour 22.5 KB, 16-bit depth 45 KB) | 67.5 |
| stack (12.1 KB measured in the emulator, `run.py --stack-mark`, + 2 KB for the board's interrupts) | 14.1 |
| board layer (the render demo's map: display, touch, knob, LEDs, sound 1.1 KB; TinyUSB's host 2.0 KB) | 3.1 |
| **sum** | **265.5: 9.8 KB over** |

The earlier estimates (~36-42 KB of statics) were low: the split build's map puts 48 KB of the
game's written statics in RAM before the last cuts; the tool counts them from the map now. The old guesses
were evidently made by a bloke who also tells women it is "about this big".

**Done for RAM in 0.0.8**: the AI tables sized for the race (`gProgram_state.AI_vehicles`: 2
opponents instead of 5, 1 cop slot instead of 10, `CARMA_AI_COPS`; the low memory mode has no cops:
-4.9 KB), the opponents' table (~30 opponents' names, texts and pictures) in flash with the two
fields a race writes in a small array (`CARMA_OPPO_CONST`: -5.1 KB), headup texts of 64 characters
(`CARMA_HEADUP_TEXT`: -3.6 KB; the drives' screenshots the same), groups of 64 vertices (-4.3 KB of
scratch, +12 KB of flash), the car specs' headup slots and parts shop data (2.3 KB of every
`tCar_spec`, loaded for the player's car only, read only by the headups and the menus) as blocks
of their own, NULL in the opponents' specs (`CARMA_CAR_CONST`: -7.0 KB, the same game; 20 Dec
2026), pedestrians in two parts (20 Dec 2026: the 64 of a pedestrian's 228
bytes that only loading sets, its sequences, actions, path, sounds, credit value and kind, in a
parallel array the snapshot keeps in flash, `CARMA_PED_CONST`: -11.2 KB, the same game), groups of
at most 128 vertices in prepared models (`CARMA_GROUP_VERTICES`: the renderer's scratch 17.3 ->
8.7 KB at most, and bounded: a track model's group of 576 vertices, not drawn in the drives,
would have taken 38 KB; +3.9 KB of flash, the same pictures), the cars' collision face list 150
-> 100 entries (`CARMA_FACE_LIST`: -3.6 KB; the biggest car box in four drives holds 33 faces, the
list fills 1-2 times in 100 frames instead of about once, the same races), 8 pieces of debris
instead of 15 (`CARMA_SHRAPNEL`: -1.2 KB), 12 skid marks with blood kept longest (-10.5 KB), no stored states'
cache table (`CARMA_STORED_CACHES` 0: -8.4 KB, and a race frame 0.6 % faster: ~50 materials a frame cycled
through its 16 entries, the search cost
more than the hits saved), 4 oil spills instead of 15 (-12 KB), a 6-deep state stack with 4
light slots (-7 KB), the PC's front screen no longer written (-64 KB of the PC set), shorter
stored primitive states (-1.8 KB), prepared arrays aligned to a pointer (~-11 KB of RAM models).
Checked and dropped: shrinking the pedestrian array (it is full: 177 pedestrians load, 135 of
them count for kills). The leftover ones are worth as much as a fart in a crowded šalina: present, noticeable,
credited to nobody.

**Options** (open: engineering, to do; Kerny: content, his decision):

| Option | Saves | Cost, risk | Status |
|---|---|---|---|
| Renderer scratch: groups split at <= 128 vertices in every model (`PrepareGroups`; 64 B a vertex, sized by the biggest group drawn: the player's car, 255 vertices) | 8.6 KB | +3.9 KB of flash (shared vertices twice) | **done** |
| Groups of at most 64 vertices instead of 128 (`CARMA_GROUP_VERTICES=64`) | 4.3 KB more (scratch 4.4 KB) | +12 KB of flash, more groups to set up; 1 pixel of 64 000 in one shot of each drive (a depth tie) | **done** |
| Car specs' headup slots and parts shop data out of the specs (`CARMA_CAR_CONST`) | 7.0 KB | +2.3 KB of flash | **done** |
| Headup texts 250 -> 64 characters (`gHeadups`, 15 slots, and the 4 queued) | 3.6 KB | a longer message cut short (the 192-pixel view shows ~30 characters anyway); none in the drives | **done** |
| Opponents' table in flash, dead and grudge in RAM (`CARMA_OPPO_CONST`) | 5.1 KB | +5.4 KB of flash | **done** |
| AI tables: 2 opponents, 1 cop slot (`CARMA_AI_COPS=1`; the low memory mode has no cops) | 4.9 KB | the full mode would keep 1 cop of the track's | **done** |
| The printer's allocator without newlib's `malloc` (its state, `__malloc_av_` 1 KB, and stdio's) | ~1.5 KB | phase D (the printer's platform layer) | open |
| Compact pedestrian state (the fields only loading sets in a flash array; found by a probe and the compiler: 64 of the 228 B) | 11.2 KB | +11.2 KB of flash, +1.5 KB of code | **done** |
| The rest of the car spec (4.5 KB a car now: damage units, trails, positions and the physics are written; what is left read-only is small arrays spread over many files) | ~1-2 KB | many files | low |
| Collision face list 150 -> 100 entries (`gFace_list__car`, 72 B each) | 3.6 KB | the biggest car box seen holds 33 faces | **done** |
| Shrapnel 15 -> 8 | 1.2 KB | fewer pieces of debris at once | **done** |
| Oil spills 4 -> 2 | ~2.2 KB | 4 covers a wreck of every car in the race | kept at 4 |
| Renderer state stack 6 -> 5 levels (a race reaches 5) | 1.4 KB | no spare level | open |
| Depth buffer in two half-height passes | 23 KB | the geometry twice (~+30 % a frame) | last resort |
| Pedestrians 1 in 5 (`CARMA_PED_DIVISOR` 5; now 1 in 4) | ~12 KB | fewer pedestrians | Kerny |
| Pedestrians 1 in 6 | ~20 KB | | Kerny |
| Opponents 2 -> 1 (`CARMA_MAX_OPPONENTS`) | ~10 KB | less of a race | Kerny |
| USB host left out of the game firmware (TinyUSB in the render demo: 2.0 KB of RAM measured, ~17 KB of code) | 2 KB (and ~17 KB of flash) | no keyboard | Kerny's idea, phase D |
| The display push overlapped with the next frame (DMA from a second 8-bit frame) | costs 23 KB | +~8 fps | once the RAM fits |

**Controls** (what the race reads, `controls.c`; a proposal for the printer's knob and
touchscreen, without USB):

| Action | Game key | Printer | |
|---|---|---|---|
| accelerate | up | touch, left part, upper half (hold): the PC's up arrow | needed (Kerny) |
| brake, then reverse at a standstill | down | touch, left part, lower half (hold): the PC's down arrow | needed (Kerny) |
| steer left / right | left / right | knob turn (each detent steers for a moment, faster turning longer) | needed |
| handbrake (tight turns, slides) | space | knob held (under 4 s) | needed (no bootloader jump on the knob in the game: Kerny, above) |
| recovery (car back on the track, costs credits) | Ins | touch, right part (for now) | needed: a stuck or upside-down car otherwise ends the race |
| repair (held, costs credits) | Backspace | touch, right part, held (for now) | needed |
| pause, quit the race (the game's menu) | Esc | knob held 4 s | needed (Kerny) |
| camera, look left / right / behind | C, F-keys, Q/W/E | pause menu or none | optional |
| horn, buying armour, power or offence in the race | H, F5-F7 | pause menu or none | optional |
| map, mirror, pratcam, screen size, sound, pedestrians on/off, cheats, network | Tab, M, P, ... | none | not needed (map and mirror are out) |

The touchscreen's left part is the pedals, its right part the recovery and repair buttons (for
now, Kerny); the touch controller reads several fingers, so a button works while the throttle is
held.

**Found and fixed in 0.0.8**: perspective textures of 128x128 (half-size data turns 256x256 walls
and roads into 128x128 ones): upstream had no unlit 128x128 perspective rasteriser (`BrAbort()`:
a full-detail race crashed) and its 128x128 scanline parameters had the wrong shift (the
texture read wrong texels, the road black). Both fixed in `fti8pizp.c`. Black as a Špilberk dungeon after
somebody čórnout the candle, and roughly as much fun to drive in.

**Flash in 0.0.8** (20 Dec 2026): the C library's code a race cannot reach left the image
(`tools/emu/libreach.py`: from the race's code, its data and the snapshot's RAM; the scanf family,
`strtod`, `qsort`, time, `pow`/`exp`/`log`, unwinding: the image's code 410 -> 363 KB, `make snapshot-check`
checks that nothing reachable is out). Out went the whole inbred scanf family, cousins and all, and not a
single wet eye at the funeral. A small `printf` saves less now: the
race's own `sprintf` (headups) and debug prints keep the printf family.

**Open for Kerny**: the last 9.8 KB of RAM (one pedestrian in 5, or one opponent, and USB left
out: his options above); the external flash or data cuts for the last ~780 KB of flash
(HANDOFF.md, the budget table). Pick who dies, boss; the knife is warm and the pedestrians are not getting any
younger.
