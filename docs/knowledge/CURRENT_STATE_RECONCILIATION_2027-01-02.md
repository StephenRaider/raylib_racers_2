# Codex reconciliation: 2027-01-02

Audit scope: the owner's downloaded `Formula_Apex_Codex_Context_Handoff.md`, repository documentation, recent history, renderer/car generator/runtime paths, raw APK 06 logs/CSVs and local APK/build records. This is an audit and recommendation, not authorisation to implement the attachment's proposed modules. No game code, assets, phone settings or installed apps were changed; no new performance measurements or builds were run.

## Checkout and evidence boundary

- Started at local merge `5e46eb6`, `claude/project-thread-hm3vje`, ten commits ahead of the locally recorded origin ref `0a1526f`. No remote fetch was performed, so this does not establish the current server head. Created `codex/current-state-audit` from that merge, preserving all local history.
- Latest game-source commit is still `2ad8d6b` (0.7.3). Changes from it to the starting merge are documentation, data and pictures, not newer renderer/game code. `mobile/android/app/build.gradle`: versionCode 14, versionName 0.7.3.
- Existing untracked Android `.gradle/`, `app/.cxx/` and `mobile/docs/lab/presets/raw_{dust,shots_high,shots_low,shots_medium}/` were left untouched. Tracked files were clean on arrival. No running-agent ownership was inferred from that alone.
- Local `07_spray.apk` exists (96,723,526 bytes); `D:\rrgo_tools\wt_07.log` ends with a successful release build. This resolves the old handoff's “being built” statement. It does not establish the currently installed APK, a device verdict, or measured 07 performance.
- SHA256 of local APK 06: `0003338eb3dee24fb479ac79affe39a2f465de1d81ea387f48a5ebb695a34650`; APK 07: `e03e9e2bd32ea9e413381b6e28a9632f6487276640836faa97cc00b13778d0d0`. Source associations are recorded provenance (`f739a0b`, `2ad8d6b`), not a new reproducible-build verification or proof of the historical installed binary's hash.
- Existing 39/39 desktop-test and desktop-mobile-build passes are Claude's recorded checks, not checks rerun by Codex. Phone was not contacted during this audit.

## Vision and open decisions

The handoff agrees with the repository on the two distinct products, original fictional Formula Apex content, accessible “arcade pro” handling, touch wheel/buttons, five base eras plus a possible sixth, evolving teams and a non-linear career. Today the phone game is practice, not that career. Preserve silhouette, livery, contact with the road, weather and responsiveness; spend fewer operations for a convincing picture.

The attachment adds useful historical preferences: meaningful base career free, expansion/convenience purchases only ideas; simplify the player as well as opponents; pursue weak Android/tablet compatibility. Those are context, not implemented features or settled store/support specifications. The exact low-end support floor remains open: the scope labels “half a Pixel” SUGGESTED, whereas later knowledge summaries call it a floor. No device capability ratio should become a shipping requirement without a concrete device/test definition. Fuel mass/refuelling and later-era strategy also remain unresolved: the attachment and older “probably no fuel management” notes must not silently become implementation decisions.

## Current-state matrix

“Verified” below means source path corroborated by existing recorded evidence; it does not mean Codex newly ran the game. Performance is measured on Pixel 8a unless explicitly labelled counted or estimated. Historical audit counts are not fresh counts at HEAD.

| Work item | Earlier claim | Current status and evidence | Performance evidence / next test |
|---|---|---|---|
| Practice, own cars, handling/aids | One track, 11 teams, 2013 | IMPLEMENTED + VERIFIED in existing records; `mobile/src/{view,drive,sim,assist,tyres,feel}.cpp`; `mobile/cars`; carlab `GENERATIONS` contains only 2013 | No AI race/career benchmark; other eras, race opponents, career, pit/radio systems outstanding |
| Full grid test | Audit mainly standing | IMPLEMENTED + VERIFIED test harness: `Benchmark::begin` creates copies, `putCarsAhead` positions them; four moving scenes in APK 06 | Real phone logs exist; copies have no independent driving/physics/collisions. Not race performance |
| Post AA/upscaler | Present but silently inactive in APKs 01–05 | IMPLEMENTED + VERIFIED after `fe42e0d` / APK 06; `Renderer::Impl::setPost` preserves `edges` and `upscale` from target setup; `gfx.cpp` selects edge pass | FINE 0–2 ms in noisy paired 06 results; 4x MSAA roughly 2.5–3 ms more. Prior claims of free FINE/upscaling remain invalid |
| Mips | MEDIUM/HIGH mode 4 unmeasured | IMPLEMENTED + VERIFIED in 06 lab: `kTiers`, `loadTextureSets`; LOW mode 2, MEDIUM/HIGH mode 4 protects tarmac | Day 20-car removal test: about 3.7 ms; wet night inconclusive. Grain rejection still applies to road mips |
| Plain light / HIGH waste removed | Modules C/E/F | IMPLEMENTED + VERIFIED from prior lab; `LITE_KIND`, `shaderDefs`, `kTiers` | SSAO, wide light format, haze blur disabled by default; LOW road and car still retain more expensive paths |
| Trees and terrain culling | Optimised | PARTIAL: existing tree LODs selected sooner; `drawTreesNear`, `gather`, `HiddenMap`; instancing exists | Prior measured modest LOD savings; new grouped/multi-view impostors and scenery occluders not built. Hidden-map counts prove less submitted work, not an FPS win |
| Current car simplification | “Cars simpler sooner” | PARTIAL, active in all phone tiers: `CarRender::load` builds 2 cm/5 cm copies; `draw` selects by world metres/pixel; `drawShadow` uses merged rough caster | Existing 06 LOW day saving about 1.3 ms; MEDIUM inconclusive. This is clustering, not a proper offline multi-budget LOD pipeline |
| Player geometry reduction | Earlier audit said keep more player detail | NOT IMPLEMENTED as dedicated simplified base asset. Near player uses original mesh whenever pixel size <= 2 cm; no player-specific lower triangle budget | Must include player in next visual experiment, especially follow and T-cam; budget chosen by picture quality, not older advice |
| Fewer car calls | H first step | PARTIAL: paired far wheels, omitted far steering wheel/hands/arms, merged rough near-map caster; bodies retain material-part draws | Audit counted 310 car-scene GL calls and 7,549 uniforms on MEDIUM day. Material merging/instancing beyond current step remains outstanding |
| Car contact shadows | Patch already cheap? | IMPLEMENTED + VERIFIED analytic per-fragment `carOcclusion`, NOT a decal; selected `blobs` list feeds shared shaders | Old one-car percentages are not a promise; 06 contact removal saves ~1.2 ms MEDIUM day, inconclusive wet night |
| Dynamic/cached maps | Near every other frame | PARTIAL: `renderer2.cpp` redraws near map every frame when non-fine visible cars exist; LOW/MEDIUM whole-track far map cached; close car cascade retained | Reducing casters alone leaves receiver sampling and contact work. Near map still draws cars at night even with scenery omitted |
| Decal + era atlas shadows | Owner idea once discouraged | NOT IMPLEMENTED; not rejected. No generator, shipping atlas or replacement draw path found; maps/contact loop still active | Atlas byte sizes and ~373k caster saving in audit are calculations/counts, not measured FPS. Trial must account for slopes, kerbs, walls and other cars |
| Existing baked lighting | “Sunlight is all runtime” | PARTIAL: terrain sky visibility/plantation shade in `buildTerrain`; `poolLight` writes static lamp pool modulation into ground map; carlab bakes AO into paint | These precomputations exist already. They are not full sun visibility masks or bounced-light lightmaps, and have no isolated phone win established |
| Baked sun / local car lighting | Planned | NOT IMPLEMENTED: no scenario sun masks or track-local SH probe field; global SH exists; dynamic highlights remain | Audit storage/gain ceilings are estimates from old scenes. Start with one track section/scenario, never assume all shadow reads disappear |
| Lamp selection / wet | G “not begun” | PARTIAL existing foundation predates G: `prepareWeather` gathers/sorts lights every frame; baked pools coexist with dynamic lights and wet-road shading | Tier lamp budgets 3/6/12 are not hard total-light counts: wet car rear lights are capped at 8 first; 06 MEDIUM wet lab records 8. No section-precomputed lamp lists |
| Spray fix 0.7.3 | Being built | IMPLEMENTED + NOT BENCHMARKED: `emitSpray` distance reduction, `drawSpray` ranks, `drawSoft` priority budgets; `mixWeather` stronger fog | Local release build successful, recorded pictures checked. Need 07/06 matched moving tests and owner's motion/visibility verdict |
| Truly lightweight LOW | LOW already optimised | PARTIAL: smaller targets/reach, plain scenery light, reduced trees/lamps, rough shadows; retains road/car/wet/contact costs | Audit counted LOW 1.368M vs MEDIUM 1.552M triangles and 750 vs 793 real GL calls in day. Current weak-Adreno results absent |
| Governor / sustained heat | Done | PARTIAL validation: governor/pacer/endurance exist; previous USB endurance throttled around 11–13 min | Latest full-grid 07 sustained 20-minute run and 40 FPS thermal behaviour unverified |

## Geometry cross-check and cautions

Read-only GLB JSON/accessor count for `mobile/cars/f1_2013_01`: body 33,326 triangles; DRS 80; front wheel 4,424; rear wheel 4,424. Instancing two of each wheel gives 51,102 triangles before runtime driver additions (calculated from asset counts). This is one team's source geometry, not a measured rendered frame or the exact count for all teams. carlab's body surface already calls `fast_simplification`; the missing work is a complete runtime-ready car LOD family, including small parts, driver and wheels, rather than introducing simplification for the first time.

Car rendering uses raylib `Mesh` with `unsigned short` indices, and `solidOf` flushes at 65,535 vertices. The audit's blanket “32-bit indices” statement applies to the custom static mesh path; it must not motivate a redundant index conversion of car meshes. Audit's object/material counters also must not be renamed GL calls. Use its actual GL counter tools for new before/after evidence.

## Measured baseline and its limits

APK 06, 0.7.2, Pixel 8a/Mali-G715, Android 16; 2400x1080 window, MEDIUM native target 1560x702. Moving four-scene test, 9 seconds/scene, 20 car pictures, uncapped. Two default runs in `mobile/docs/lab/bench_06/log_d_A{1,2}.txt`:

| Scene | Mean FPS, run 1 / 2 | Median ms, run 1 / 2 | P99 ms, run 1 / 2 |
|---|---|---|---|
| Clear day | 48.6 / 54.1 | 15.69 / 12.58 | 22.94 / 21.66 |
| Rain day | 39.8 / 55.3 | 24.64 / 17.11 | 34.85 / 31.92 |
| Clear night | 55.6 / 73.3 | 17.55 / 13.35 | 26.37 / 17.98 |
| Heavy rain night | 41.7 / 48.8 | 23.33 / 20.04 | 35.73 / 28.47 |

Battery in these logs 38.5–39.5 C, thermal status 2–3. Day contains ~2.1–2.6 second startup stalls; do not describe the mean or P99 as a stall-free experience. Warm short runs establish average render-grid feasibility, not stable >=30 FPS, real racing headroom or low-end support. “Slowest 1% FPS” printed by the benchmark is a distinct statistic from reciprocal P99 frame time.

Standing `grid2` uses RAIN (`weather=4`) at night, not the moving test's HEAVY RAIN. MEDIUM roughly 21.5 ms total, 14.9 ms at 5% picture scale, main-thread CPU around 16 ms. This supports a substantial CPU limit in that scene; it does not identify the culprit or turn “5% scale” into 5% pixel area. `lightSpray`, submission/uniforms, light gathering and synchronization need tracing. Day `floor` plain colours: 8.8 ms for 20 versus 5.3 ms for one car; removing 19 cars removes all their submission/geometry work, not just triangles.

LOW/HIGH/mode-4 and later floor results are already present locally and tracked in `72b6015`; do not request them again as missing laptop data. Detailed current-module results on Adreno 642L/619 and Redmi Pad SE remain absent. Older different-build FPS cannot predict gains on them. Current wet-grid CSV reports about 1,631 MB process memory; this is not directly comparable to the old 0.78 GB single-car claim and warrants measuring full-grid memory on weaker phones.

## Recommended next modules (proposal, not started)

1. Establish 07 baseline first: confirm installed APK/hash and settings without disrupting play, obtain spray verdict, then matched 06/07 moving ABBA tests and a main-thread trace in wet night. Preserve 06 as last measured baseline. Capture actual draws/uniforms/triangles, CPU and supported GPU timers separately. A 90-second fixed route and full-grid 20-minute endurance remain stronger acceptance tests than the existing 9-second scenes.
2. Build one original car's offline LOD family including a simplified player base, all four wheels and driver. Trial total-car budgets around 20k player, 10k near, 5k middle, 2k far, ~600 tiny are starting proposals, not enforced caps. Remove hidden/interior geometry deliberately, preserve silhouette/UV/material boundaries, bake fine detail where useful, add screen-size hysteresis. Show same-position phone-resolution follow/T-cam/near-opponent pictures and motion before finalising; then generalise to 11 teams. Check dependency licences rather than assuming every installed simplifier is approved.
3. Reduce per-car CPU submission as a separate switchable module: consolidate compatible materials/texture regions while retaining tyre, chrome/metal, driver and moving DRS behaviour. Reuse existing wheel/caster merging. Geometry reduction alone is not a call-count reduction; measure both independently and combined.
4. Trial contact decals separately, then the era directional-shadow atlas for farther cars. Keep close/player dynamic shadow fallback. Preserve self/cross-object contact and wet reflection data still using blobs; do not delete the entire blob list just because road contact moved to a decal. Project to slope/kerb receivers and test walls, overlaps and dusk/night. Measure caster cost, contact-loop cost and combined path separately.
5. Extend existing baked lighting: one static sun-visibility mask scenario/section with a switch, then additional scenarios and local car-light probes. Reuse existing terrain AO and lamp pools. Keep dynamic view-dependent specular and car lighting; handle upright receivers separately. Investigate precomputed track-section lamp candidates before rebuilding night lighting wholesale. Full lightmaps and horizon maps are alternatives, not commitments.
6. Validate a genuine LOW budget on the same current APK on Nothing Phone (1), then a selected weaker phone/tablet: native tier and equal-resolution comparisons, full-grid moving rain/night, memory, shader fallback and thermal limits. Only those results can establish the support floor. Retain LOW road-grain/AA and HIGH-target choices as owner decisions.

No savings above are promised or added together. No visual or architecture module has been started by this audit. Continue on an isolated branch; check live status and remote changes before any future push, and stage only intentional files.
