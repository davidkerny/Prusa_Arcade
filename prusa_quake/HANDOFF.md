# prusa_quake handoff (work in progress)

- PC host (`make host`, 32-bit, ASan/UBSan) runs start + e1m1..e1m8 from the converted pak; data via port/pcache.c (pak on USB stick, per-level copy into internal-flash cache).
- 1280 KB cache: e1m2..e1m5 do not fit with all models; frames of the biggest models are streamed from the stick (slow).
- ARM: engine ~581 KB code at -Os; 6 files do not compile yet; no board layer, no bbf.
- Next: streaming fallback non-fatal, ARM build + board layer + USB host, boot diagnostics, controls, bbfs, docs.
