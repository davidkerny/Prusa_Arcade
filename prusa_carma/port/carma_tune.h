/*
 * prusa_carma: the printer's cuts to the game (HANDOFF.md, phase C), as compile-time switches.
 * Each defaults to upstream's behaviour, so the PC test plays the game as it is; the printer
 * build and experiments set them (CARMA_DEFS="-DCARMA_SKIDS=24 ..."), measured with
 * tools/host_test/lomem.txt (mem, write and game lines).
 */
#ifndef CARMA_TUNE_H
#define CARMA_TUNE_H

/* Skid marks (skidmark.c gSkids; upstream 100), blood trails and splats among them: each an actor
 * and its state, ~130 B. All draw one model, which gets a mark's texture coordinates just before
 * it is drawn (upstream: a model each, re-prepared when a mark is laid: 0.7 KB more a mark). */
#ifndef CARMA_SKIDS
#define CARMA_SKIDS 100
#endif

/* The low memory mode keeps one pedestrian in this many (pedestrn.c LoadInPedestrians;
 * upstream 2). Every pedestrian costs ~300 B of state written every frame plus its actor. */
#ifndef CARMA_PED_DIVISOR
#define CARMA_PED_DIVISOR 2
#endif

/* 1: a pedestrian's fields that only loading sets (its sequences, actions, path, sounds, credit
 * value, kind: 64 of its 228 bytes) live in a parallel array (dr_types.h tPed_const, pedestrn.c
 * PED_C()) that a race only reads, so the snapshot keeps them in flash and the RAM array shrinks
 * to 164 B a pedestrian (~11 KB for the low memory mode's 177). The game plays the same; 0
 * keeps upstream's one array. */
#ifndef CARMA_PED_CONST
#define CARMA_PED_CONST 1
#endif

/* At most this many vertices in a prepared model's group (BRender prepmesh.c PrepareGroups; 0:
 * as upstream, one group per material): softrend works a group's vertices out into its scratch
 * buffer, 64 B a vertex, so the biggest group drawn sizes that buffer (the player's car has a
 * group of 255 vertices: 17 KB; a track model one of 576: 38 KB). Split groups store the
 * vertices they share twice. */
#ifndef CARMA_GROUP_VERTICES
#define CARMA_GROUP_VERTICES 0
#endif

/* 0: the track's compacted models (BRender prepmesh.c BrModelCompactPrepared) store no plane
 * equations, 16 of a face's 23 bytes: collision, culling and flat lighting work a face's plane
 * out of its vertices (formats.h CARMA_GROUPF_NO_EQN). 1 keeps them. */
#ifndef CARMA_COMPACT_EQN
#define CARMA_COMPACT_EQN 0
#endif

/* 0: they store no vertex normals where the material is not lit smoothly and no UVs where it has
 * no texture, and a vertex that differed in nothing else only once (world.c MarkUnreadGroupData,
 * formats.h CARMA_GROUPF_NO_NORMALS, CARMA_GROUPF_NO_MAP). 1 keeps them. */
#ifndef CARMA_COMPACT_UNREAD
#define CARMA_COMPACT_UNREAD 0
#endif

/* 1: their vertex numbers are bytes where a group has at most 256 vertices (formats.h
 * CARMA_GROUPF_FACE8). 0: 16 bits. */
#ifndef CARMA_COMPACT_FACE8
#define CARMA_COMPACT_FACE8 1
#endif

/* 1: they store 28 of the 64 bytes of a struct v11group where the rest is empty (formats.h
 * CARMA_SHORT_GROUP). 0: whole ones. */
#ifndef CARMA_COMPACT_RECORD
#define CARMA_COMPACT_RECORD 1
#endif

/* 1: the 30 pieces a pedestrian bursts into (pedestrn.c gPed_gibs) share one small model that
 * stays as loaded, their sizes go into their actors' matrices; upstream gives each a model of
 * its own (~900 B with its prepared form) and rewrites its corners. The picture is the same but
 * for the order of the multiplications (rounding). -21 KB of RAM. */
#ifndef CARMA_ONE_GIB_MODEL
#define CARMA_ONE_GIB_MODEL CARMA_PRINTER
#endif

/* More blood than upstream: 1: a burst pedestrian leaves splats on the road (skidmark.c
 * BloodSplat(), slots of gSkids) and wheels carry the blood CARMA_BLOOD_TRAIL times as far. */
#ifndef CARMA_BLOOD
#define CARMA_BLOOD 0
#endif
#ifndef CARMA_BLOOD_TRAIL
#define CARMA_BLOOD_TRAIL 3
#endif

/* The pieces of pedestrians that fly at once (pedestrn.c gPed_gibs, ~130 B each; upstream 30), how
 * many one of them bursts into at most (upstream 15), and for how long, in ms (upstream 2000). */
#ifndef CARMA_GIBS
#define CARMA_GIBS 30
#endif
#ifndef CARMA_GIBS_EACH
#define CARMA_GIBS_EACH 15
#endif
#ifndef CARMA_GIB_MS
#define CARMA_GIB_MS 2000
#endif

/* Pieces of debris a crash throws at once (spark.c gShrapnel; upstream 15): each an actor kept in
 * RAM with its state (~170 B). */
#ifndef CARMA_SHRAPNEL
#define CARMA_SHRAPNEL 15
#endif

/* Splashes a frame (spark.c gSplash; upstream 32, at most 32: a bit each): made anew every frame where
 * a car's box, its wheels and corners cut the water, each an actor kept in RAM with its state (~120 B). The
 * last ones of a frame replace the first. */
#ifndef CARMA_SPLASHES
#define CARMA_SPLASHES 32
#endif

/* Entries of the cars' collision face list (car.c gFace_list__car, 72 B each; upstream 150): a
 * ring each car appends the track faces near it to; when it is full it starts again from 0 and
 * the other cars find their faces again (gFace_num__car), so fewer entries cost time, not
 * correctness. */
#ifndef CARMA_FACE_LIST
#define CARMA_FACE_LIST 150
#endif

/* 1: a car spec's headup slots and parts shop data (dr_types.h tCar_spec: 2.3 KB, loaded for the
 * player's car only and only read in a race) in blocks of their own, NULL in the opponents' specs:
 * the snapshot keeps the player's in flash and every car spec in RAM is 2.3 KB smaller. The game
 * plays the same; 0 keeps upstream's arrays. */
#ifndef CARMA_CAR_CONST
#define CARMA_CAR_CONST 1
#endif

/* 1: the opponents' table (dr_types.h tOpponent, ~30 of them: names, texts, pictures; 5.8 KB)
 * keeps only what loading sets; the two fields a race writes, dead and the grudge, live in a small
 * array of their own (gOppo_live, OPPO_LIVE()), so the snapshot puts the table in flash. The game
 * plays the same; 0 keeps upstream's table. */
#ifndef CARMA_OPPO_CONST
#define CARMA_OPPO_CONST 1
#endif

/* Characters of a headup's text (dr_types.h tHeadup, tQueued_headup: 15 + 4 slots; upstream 250 and
 * 256): a longer message is cut at this length (192 pixels of 3D view show ~30 characters of the
 * headup font anyway). */
#ifndef CARMA_HEADUP_TEXT
#define CARMA_HEADUP_TEXT 250
#endif

/* Cops the AI tables hold (dr_types.h tIntelligent_vehicles, 400 B each in gProgram_state;
 * upstream 10): the low memory mode has none (opponent.c reads no cop start points), so the
 * printer needs one slot at most; more start points in a track file are read and dropped. */
#ifndef CARMA_AI_COPS
#define CARMA_AI_COPS 10
#endif

/* 1: the race is drawn for the printer (port/printer_view.c): from the race start the back screen
 * is the game's 3D window alone (CARMA_VIEW_W x CARMA_VIEW_H, the game's screen size step 4 is
 * 192x120), the depth buffer the same size, the race's 2D drawing off; the texts and pictures of
 * its headups go to the platform as messages and the platform draws its own HUD from
 * carma_hud_frame(). The menus before the race draw as ever (only the snapshot builder shows
 * them). 0: upstream's screen. */
#ifndef CARMA_PRINTER
#define CARMA_PRINTER 0
#endif
#ifndef CARMA_VIEW_W
#define CARMA_VIEW_W 192
#define CARMA_VIEW_H 120
#endif

/* The printer's race: the skill level the game's menu would ask for (0 the easiest: the most time on
 * the clock; upstream starts at 1). */
#ifndef CARMA_SKILL
#define CARMA_SKILL 0
#endif

/* 1: BRender's resources (models, actors, materials, ... with their 24-byte headers in front) get
 * their headers in blocks of their own while loading, and none in the race (core/fw/resource.c):
 * the race frees nothing loaded and asks no loaded resource for its class or children, so the
 * image holds ~5000 headers less (RAM -12 KB, flash -92 KB). Only with CARMA_PRINTER, whose race
 * is the program's end. */
#ifndef CARMA_RES_APART
#define CARMA_RES_APART CARMA_PRINTER
#endif

/* At most this many opponents in a race (structur.c SelectOpponents; 0: as upstream, 5). A
 * car's spec alone is 6.8 KB of written state. */
#ifndef CARMA_MAX_OPPONENTS
#define CARMA_MAX_OPPONENTS 0
#endif

/* 1: no cockpit view. The race stays with the camera behind the car (controls.c ToggleCockpit; the
 * low memory mode never goes back into the cockpit either) and what only the cockpit shows is not
 * loaded (loading.c LoadCar): the player's car's bonnet, freed as the opponents' are, and the
 * driver's hands. */
#ifndef CARMA_NO_COCKPIT
#define CARMA_NO_COCKPIT 0
#endif

/* 1: no sky (depth.c, world.c). The low memory mode draws none already: it drops a track's sky
 * texture and fogs the track instead; this leaves out the rest: the horizon's material with its
 * 256x256 blend table (64 KB, an identity) and the two models of a sky dome that hang in the
 * world unseen (~24 KB). */
#ifndef CARMA_NO_SKY
#define CARMA_NO_SKY 0
#endif

/* 1: free BRender's scratch buffer when a race starts (structur.c DoGame): it grew to the
 * biggest model prepared while loading (~28 KB) and stays; in the race only small models
 * (skid marks, pedestrians) are prepared again. */
#ifndef CARMA_SCRATCH_FLUSH
#define CARMA_SCRATCH_FLUSH 0
#endif

/* 1: the solid car shadow (the game's own option, ShadowMode: one shadow material) instead of the
 * translucent one, which draws the track faces under the car again with their own materials
 * switched to lit and back (graphics.c ProcessShadow): it writes any road material, so with it
 * every such material and its renderer states would have to stay in RAM (HANDOFF.md, phase C). */
#ifndef CARMA_SOLID_SHADOW
#define CARMA_SOLID_SHADOW 0
#endif

/* 1: the non-car objects in the track (lamp posts, signs, barrels: actors "&NN...") stay where
 * they are, solid as the track, instead of being knocked loose: a hit (car.c
 * DoPullActorFromWorld) rewrites the actor's name and moves it to another list, so each of
 * them (~500 on the demo track) with its list neighbours would have to be RAM (~140 KB). The
 * better way, later: copy the actor into a small RAM pool on a hit and hide the flash one. */
#ifndef CARMA_STATIC_NON_CARS
#define CARMA_STATIC_NON_CARS 0
#endif

/* BRender's stored renderer states (one per material) keep their render cache (520 of their
 * 652 bytes, softrend sstate.h) in a RAM table of this many entries instead (softrend sstate.c):
 * a state in flash could not take it anyway. A state not in the table has its cache worked out
 * again when it is drawn; 0 entries: always. Each entry ~528 B of RAM. */
#ifndef CARMA_STORED_CACHES
#define CARMA_STORED_CACHES 0 /* measured Dec 2026: a race frame -0.6 % instructions without the
                                 table (~50 materials a frame cycle through it, the search costs
                                 more than the few hits save) and 8.4 KB of RAM less than 16 */
#endif

/* Stored primitive states (pentprim, one per material) have no cache of their own (pstate.c
 * CarmaPrimitiveStateNewStored): the rasteriser each one last matched is kept in a RAM table of
 * this many entries (20 B each) instead; restored, only its ranges are worked out again. A state
 * not in the table is matched again when it is drawn (~1 900 instructions on the M4); 0 entries:
 * always. A race frame restores ~50 different ones. */
/* Oil spills a race keeps ready (oil.c: an actor, a model and a material each, all in RAM once
 * a snapshot runs, since a wrecked car's spill rewrites them: ~0.9 KB a spill); upstream 15. */
#ifndef CARMA_OIL_SPILLS
#define CARMA_OIL_SPILLS 15
#endif

/* softrend's renderer state stack and the lights each state holds (state.h: 1 864 B a state with
 * 8 lights, ~104 B a light; the stack plus the current state). A race reaches 5 levels and 1
 * light (the PC test prints both peaks); a push past the stack is refused (BRE_OVERFLOW: that
 * actor is not drawn), lights past the slots are not set. */
#ifndef CARMA_STATE_STACK
#define CARMA_STATE_STACK 8
#endif
#ifndef CARMA_STATE_LIGHTS
#define CARMA_STATE_LIGHTS 8
#endif

#ifndef CARMA_PSTATE_MATCHES
#define CARMA_PSTATE_MATCHES 64
#endif

#endif
