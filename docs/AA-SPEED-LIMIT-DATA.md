# Android Auto speed-limit data and notes

Snapshot: 2026-12-27, branch `aa-speed-limit`, commit `1615798` ("android auto: the speed limit off the map in the
cluster and the HUD"). The implementation described below is now committed; it is host-tested, not car-tested and not
yet tested against pictures of a real Android Auto session. This document exports the data and behaviour behind it,
including what Android Auto actually sends, the synthetic test fixtures, and what still needs to be captured from a
real phone.

## In short

- **Google Maps and Waze send no speed limit in Android Auto's guidance data** (the navigation channel has no such
  field in the messages parsed here). The speed sign is read visually off the map picture instead.
- `decoder.speedlimit` ("Show speed limit", off by default) now drives the same visual reader for CarPlay Waze and
  for Android Auto (Google Maps or Waze) while the phone guides. Output is still
  `/fs/ram3/nbt-aa-speedlimit` (`limit=N\nalert=0|1\n`), consumed by `nbt_cluster` for the cluster and HUD.
- Android Auto rules differ from CarPlay: the whole 1280 x 480 visible picture is searched, a new sign needs to stand
  at one place for about 3 s, another number at the shown place needs two reads, the limit is dropped 6 s after its
  last read, and there is **no alert and no pulse**.
- Android Auto needs the car's hardware decoder with readback (default) or the software decoder. With hardware
  decoding and readback disabled/failed there is no sign, because there is no Android Auto key-frame request path.
- Not read: white rectangular US-style signs; only round red-ring/white-disc signs are detected. No app identity is
  available to distinguish Google Maps from Waze on Android Auto.
- Host tests pass locally at `1615798`: `test_sli_host` 206 checks, `test_sn_readback_host` 88 checks,
  `test_sn_gap_host` 6 checks, `test_cluster_stream_host` 291 checks, all 0 failed. These are synthetic images/files.

## 1. What Android Auto sends: channel 10 and `nav.state`

`src/android_auto/aa_video_capture.cpp` receives navigation status on channel 10 and writes
`/fs/ram3/nbt-aa-native/nav.state` atomically. It is rewritten on every change and every 5 s while guiding; it is
removed at session start/end. There is no speed-limit or alert field parsed or stored.

Messages and protobuf fields parsed:

```
0x8003 NavigationStatus          {1 status: 1 active, 2 inactive, 3 rerouting}
0x8006 NavigationState           {1 steps[] {
                                     1 maneuver {1 type, 2 exit_number, 3 exit_angle},
                                     2 road {1 name},
                                     3 lanes[] {1 directions[] {1 shape, 2 highlighted}},
                                     4/5 cue strings
                                 }}
0x8007 NavigationCurrentPosition {1 step_distance {1 distance {1 meters, 2 display_value, 3 display_units}},
                                  2 destination_distances[] {
                                     1 distance {1 meters, 2 display_value, 3 display_units},
                                     2 estimated_time_at_arrival,
                                     3 time_to_arrival_seconds
                                 }}
0x8004 NextTurnEvent             (older phones) {1 road, 2 turn_side, 3 event, 5 turn_number, 6 exit_angle}
0x8005 NextTurnDistanceEvent     (older phones) {1 distance_m, 3 display_distance_e3, 4 unit}
```

Units: `1 m`, `2/3 km`, `4/5 mi`, `6 ft`, `7 yd`.

`nav.state` format written by Android Auto:

```
seq=<n>
status=<0|1|2|3>
type=<maneuver type>
angle=<angle>
has_angle=<0|1>
dist_m=<meters, -1 unknown>
dist_text=<phone display text>
unit=<unit id>
road=<road / street text>
type2=<next maneuver type, -1 none>
road2=<next road>
lanes=<e.g. 4h,1o,1o>
exitno=<roundabout exit, 0 none>
eta_text=<text>
eta_sec=<seconds>
dest_dist=<text>
dest_unit=<unit id>
```

Lane shapes: `1` straight, `2/3` slight left/right, `4/5` normal left/right, `6/7` sharp left/right,
`8/9` U-turn left/right; `h` highlighted, `o` other. Maneuver types are AndroidX
`androidx.car.app.navigation.model.Maneuver` `TYPE_*` values.

Android Auto's `nav.state` has **no `src=screen` line**. `src=screen` is written only by CarPlay's Waze AltScreen
reader (`src/carplay/cp_alt.c`). Android Auto guidance is detected by `sn_android_guiding()` in
`src/android_auto/decoder/nbt_sn_readback.h`: fresh `nav.state` (at most 15 s old) with `status=1` or `status=3` and
no `src=screen`. The session state `/fs/ram3/nbt-aa-state` carries `kind=android` (used by `nbt_cluster`).

**Still unverified:** raw channel-10 message bytes from a real phone have not been captured here. The parser ignores
unknown protobuf fields, so a newer phone could send a limit field this tree does not parse. Capture `0x8006`/`0x8007`
raw bytes while Google Maps and Waze navigate past known signs to check.

## 2. Current implementation at `1615798`

### Settings and gates

| Item | Value / behaviour | Location |
|---|---|---|
| UI option | Settings > Navigation > "Show speed limit" (`id=4403`, action `4404`). Writes `both\n`; unticking removes the file. An older `cluster` / `hud` word still counts as on. Greyed out while directions are off. | `src/idrive/NbtAndroidAuto.xml`, `src/remote/test_remote_host.cpp` |
| Setting file | `/var/opt/hmi/data/rw/NbtAndroidAutoRT/decoder.speedlimit`: missing = off; empty/unknown = both; `cluster` = cluster only; `hud` = HUD only; `both` = both. | `nbt_decoder.c`, `nbt_cluster.cpp` |
| Directions switch | `/var/opt/hmi/data/rw/NbtAndroidAutoRT/cluster-nav-off` disables guidance and the speed reader. | `nbt_decoder.c`, `nbt_cluster.cpp` |
| Decoder enable | `nav_on = cluster-nav-off absent`; `sign = nav_on && decoder.speedlimit present`; `sn_on = nav_on && (g_carplay || sign)`. CarPlay screen-nav runs as before; Android Auto runs only for the speed sign (when `decoder.speedlimit` is on). | `nbt_decoder.c` `settings_poll()` |
| AA guidance gate | `sn_thread`: `android = !g_carplay`; reader requires `sn_android_guiding()` (CarPlay still uses `sn_waze_guiding()`, i.e. `status=1` + `src=screen`). | `nbt_decoder.c`, `nbt_sn_readback.h` |
| Output | `/fs/ram3/nbt-aa-speedlimit`, atomic via `.new`: `limit=N\nalert=0|1\n`; no file if both zero. Android Auto always writes `alert=0`. | `nbt_sli.h` |
| Cluster read gate | `readSpeed(n)` runs when `where && !demo && !liveDemo && (n.screen ? n.status == 1 : stateSays("kind=android"))`; `nbt_cluster` also requires fresh `nav.state` (`status=1` or `3`), `state=running`, and no `cluster-nav-off`. | `nbt_cluster.cpp` |
| File validity | Cluster accepts the file if at most 12 s old and limit 5..160 km/h. | `nbt_cluster.cpp` `readSpeed()` |

### Picture paths and cadence

- **Hardware decoder with readback (default):** surface readback is now allowed for Android Auto as well as CarPlay.
  `sn_rb_want_active(flag, symbol, failed, reader_on, hw_active)` no longer has a CarPlay argument; `g_nv_lock`
  serializes `INvVideo`/NVVA calls while readback is active. Each Android Auto read copies the full 1280 x 720
  surface and compacts the shown 480 rows; this is why the cadence is slower than CarPlay's.
- **Hardware decoder without readback (readback disabled or failed):** no Android Auto sign. Android Auto does not
  have CarPlay's key-frame request path (`cp_screen.c`), and `decode()` only hands key frames to the reader when
  `g_carplay`.
- **Software decoder:** CPU frames go through the same `nbt_sli.h` path (`SN_WORK_CPU`). A still picture is re-read
  once per second if no fresh picture arrives.
- **Still map/picture:** with hardware readback, `sn_post_still()` re-posts the last shown hardware frame every 2 s
  (`SN_STILL_MS = 2000`) when the map stands still and the phone sends no new pictures; it is marked `still` so it can
  keep an already shown limit but cannot create a new one.
- **Cadence:** `sn_gap_aa_ms(pending)` = 1000 ms normally, 400 ms while confirming a change at the shown sign's place
  (`sli_aa_pending()`). CarPlay keeps its existing 500 ms / 2000 ms readback cadence.
- **Switch between phones:** `sli_reset(android)` clears the detector state and removes the output file when the phone
  kind changes or the sign is turned off.

## 3. Existing reader and Android Auto-specific rules

The base reader (`src/android_auto/decoder/nbt_sli.h`) detects a European round speed sign: red ring, white disc,
dark digits classified against eight fonts of 8 x 12 templates in `nbt_screen_nav_digits.h`. Valid limits are
`5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 60, 70, 80, 90, 100, 110, 120, 130, 140` km/h. `nbt_cluster` accepts
5..160 km/h from the file. The number is displayed as read (mph or km/h as drawn by the map).

### Android Auto mode (`g_sli_aa.on`)

| Aspect | Behaviour |
|---|---|
| Search area | Whole visible picture: `y1_pct = 100`, `x0 = 0` (CarPlay stays top half). `act_h` is capped at 480 rows. |
| Ring measurement | `rf_max = 110` instead of `100` so 2 px thin Google Maps rings are matched (also bounds-checked near picture edges). |
| Shown place | Last found location is kept in `g_sli_aa.x/y`; the currently shown limit's place `ax/ay` gets +1000 confidence, so the app's sign wins over a better-drawn sign elsewhere on the map. |
| Location tolerance | `SLI_AA_NEAR = 4` px in both axes. |
| No pulse/alert | In AA mode `sli_analyze_yuv_aspect()` returns before pulse and alert detection. `sli_track_aa()` forces `alert = 0`. |
| Pixel aspect | The decoder computes `x_aspect_q8 = 410` for stretched 800 x 480 AA over a 1280-wide display; 1280 x 480 / 1280 x 720-top-480 uses `256`. |
| New limit | Needs `SLI_AA_NEW = 3` reads at one place over `SLI_AA_NEW_MS = 2800` ms, with reads no more than `SLI_AA_CAND_MS = 2500` ms apart. A moving map camera/limit does not satisfy the place test. |
| Change at shown place | Needs `SLI_AA_CHANGE = 2` reads at the shown place. `sli_aa_pending()` shortens the next read to 400 ms. |
| Expiry | `SLI_AA_HOLD_MS = 6000` ms after the last read at the shown place; then the limit clears. |
| Still picture | Marked `still`: can refresh/keep the shown limit at its place, never starts a new candidate (a picture always agrees with itself). |
| Read cadence | 1000 ms normally; 400 ms while confirming a change. A gap over `SLI_AA_CAND_MS = 2500` ms expires a candidate; one miss between reads does not. |
| Not supported | White rectangular US signs, Waze alert badge/report card/pulse, and telling Google Maps from Waze. |

### CarPlay rules (unchanged for comparison)

- Search top half of picture, full width (`sli_x0_pct=0`, `sli_y1_pct=50`).
- Two agreeing reads confirm a new limit; last limit held 9 s without a read; cluster accepts file 12 s.
- Waze alert badge/report card/pulse are detected and written as `alert=1`; speed pulse holds alert 4 s.
- CarPlay reader only runs while Waze guides through `src=screen`; Apple Maps/Google Maps on CarPlay never show a sign.
- Readback every 2.0 s for the sign (or key-frame request path every 2 s when readback is off), 500 ms / faster while
  confirming.

## 4. Synthetic test fixtures and current evidence

Host tests were run at `1615798`:

| Test | Result | Android Auto cases covered |
|---|---|---|
| `src/android_auto/decoder/test_sli_host.c` | 206 checks, 0 failed | Whole-picture search; signs at (180,420) day and (1200,430) night on 1280 x 480 for limits 5..130; 60 thin-ring cases (radius 16..30 px, 2 px ring, four subpixel offsets); picture edge at (1255,448); stretched 800 x 480 at (120,420), `x_aspect_q8=410`, 60 km/h; pulse returns 0; shown-place priority over a second sign; `sli_track_aa` timing/hold/still/moving-map tests; CarPlay tests still pass afterwards. |
| `src/android_auto/decoder/test_sn_readback_host.c` | 88 checks, 0 failed | `sn_rb_want_active` on/off conditions without CarPlay arg; `sn_nav_android` status 1/3 accepted, status 0/2 and empty rejected, `src=screen` excluded. |
| `src/android_auto/decoder/test_sn_gap_host.c` | 6 checks, 0 failed | AA cadence: 1000 ms normal, 400 ms to confirm. |
| `src/android_auto/knob/test_cluster_stream_host.cpp` | 291 checks, 0 failed (no local arrow shape files present) | 6WA cluster draws AA sign 50 and AA status=3 sign 40; no sign when no file/word missing; no sign with CarPlay's own guidance. |

Commands used:

```
gcc -std=gnu99 -Wall -Wextra -Wno-unused-function -Isrc/android_auto/decoder \
    src/android_auto/decoder/test_sli_host.c -lm -o /tmp/test_sli && /tmp/test_sli
gcc -Wall -Wextra -std=gnu99 -Isrc/android_auto/decoder \
    src/android_auto/decoder/test_sn_readback_host.c -o /tmp/test_sn_readback && /tmp/test_sn_readback
gcc -Wall -Wextra -std=gnu99 -Isrc/android_auto/decoder \
    src/android_auto/decoder/test_sn_gap_host.c -lm -o /tmp/test_sn_gap && /tmp/test_sn_gap
g++ -std=gnu++11 -Wall -Isrc/android_auto/knob -Isrc/android_auto/knob/ref \
    src/android_auto/knob/test_cluster_stream_host.cpp -o /tmp/test_cluster_stream -lm && /tmp/test_cluster_stream
```

**Evidence limits:** all sign images are synthetic drawings. The repository has **no real Android Auto frame
captures** and no car test of the new AA path. The synthetic test says the geometry/math works; it does not prove
Google Maps' or Waze's actual AA UI (ring size, digit font, colors, day/night, map noise, other red signs) behaves the
same.

## 5. Display placement (unchanged; already supports any producer)

`nbt_cluster.cpp` draws the sign/alert from `/fs/ram3/nbt-aa-speedlimit`; no new rendering code was needed for AA.

| Display | Placement |
|---|---|
| 6WB cluster | Top-line road-sign picture areas `0x18` / `0x19` (305 x 44), after the road shield. |
| 6WA cluster | Filled polygons in draw buffers. Plain 6WA owner tuning: sign `168,96` radius 28 (64 sides); alert `168,49` radius 28; picture moved 13 px right at 80%. Colours: white `0x04`, black `0x0A`, red `0x0B`. |
| 6WA HUD via `hud-6wa-05` | Sign `18,49`; alert `102,49`. |
| 6WB HUD plane | Sign left of arrow box in x `9..45`, y `34..98` of 176 x 116; alert below. With `hud.on` bitmaps, sign uses HUD's own top-line picture. |
| Colour HUD (`cluster-f15-hud`) | Sign `33,103` radius 14; alert `33,74` when sign present else `33,103`; ring/alert colour `0x02`, digits `0x04`. |

## 6. Geometry / picture resolutions

- Head-unit display: 1280 x 480.
- Default sharp AA: phone encodes 1280 x 720 with interface in top 480 rows; decoder shows top 480 rows 1:1; full
  surface readback still reads the 1280 x 720 surface, which is why AA read cadence is 1 s not 0.5 s.
- `decoder.800` / `split800`: 800 x 480 stream; full width is stretched horizontally over 1280 x 480 (1.6x
  anamorphic, `x_aspect_q8=410`); `split800` shows 800 x 480 at left edge with split screen visible.
- AA navigation rail is provisionally 110 px (`decoder.aabar` override); CarPlay dock provisional 140 px. Right-side
  trip/vehicle overlay boxes can sit over the picture (`decoder.panelsize`, etc.).
- Resolution can switch in place between sessions (`car_reconfigure_hw()`); the AA reader uses the current `g_sn.w/h`
  and aspect each frame.

## 7. Emulator and tests: what still cannot be exercised

- `scripts/emulator.py --phone android` is state-only: it writes AA state/steps and has no real Android Auto video or
  app UI. It cannot validate the new visual AA speed-limit reader.
- `scripts/emulator.py` only creates `decoder.screennav` / `decoder.speedlimit` at boot with web enabled and
  `--phone carplay`; `nav_emu` pulls CarPlay frames from ChairPlay and feeds `nbt_sli.h`. That is still the CarPlay
  Waze path only.
- `nav_feed` scripts `nav.state`, `/fs/ram3/nbt-aa-speedlimit` and `decoder.speedlimit` for `nbt_cluster`; it can test
  display rules but has no video.
- `nbt_cluster` emulator default is plain 6WA; `NBT_EMULATOR_CLUSTER=6wb` or `6wa-f15` selects the other layouts. The
  Remote page Cluster tab Demo/Manual scenes include limits 30/50/70/90 and alert flags for display tests.
- Emulator state for `kind=android` is written by the emulated Android session (`state=running`, `phone=1`,
  `session=1`, `kind=android`).

## 8. What data is still needed to validate or extend AA speed limits

1. **Real Android Auto frames** from Google Maps and Waze at known limits, day/night, both 1280 x 720 top-480 sharp
   and 800 x 480 anamorphic modes. Run them through `sli_analyze_yuv_aspect()` with `x_aspect_q8 = 256` / `410` and
   compare with synthetic results; check sign position/size, font, ring color/thickness, false positives on other
   red map elements, and whether the sign is low on the screen.
2. **Waze AA alert/pulse UI** if alerts are ever wanted on AA: currently deliberately not detected; only known from
   Waze on CarPlay.
3. **Rectangular signs** (US market): current detector only matches round red-ring/white-disc signs. If US speed
   signs should show, a new detector/templates and tests are needed.
4. **App identity** if the product wants Waze-only on AA like CarPlay: `nav.state` has no app identity; Google Maps
   and Waze are treated alike on AA.
5. **Raw channel-10 protobuf** captures to verify whether a future/real phone sends any unparsed speed-limit field
   (would be more reliable than OCR).
6. **Car validation** with hardware readback and software decoder, including hardware readback failure/disabled
   behavior (no AA sign in that case) and the still-picture reread at red lights.

Keep route/location screenshots and captures private; do not commit personal navigation data.

## 9. Source and history index

| File | Relevance |
|---|---|
| `src/android_auto/decoder/nbt_sli.h` | Visual detector, AA rules (`sli_track_aa`), reset, output file. |
| `src/android_auto/decoder/nbt_screen_nav_digits.h` | Digit templates. |
| `src/android_auto/decoder/nbt_decoder.c` | Settings gates, readback/CPU paths, AA still-picture reread, cadence, output file. |
| `src/android_auto/decoder/nbt_screen_nav.h` | `sn_gap_aa_ms()`. |
| `src/android_auto/decoder/nbt_sn_readback.h` | `sn_android_guiding()`, `sn_nav_android()`, readback activation. |
| `src/android_auto/decoder/test_sli_host.c` | Synthetic AA sign/tracking tests. |
| `src/android_auto/decoder/test_sn_readback_host.c`, `test_sn_gap_host.c` | Gating/cadence tests. |
| `src/android_auto/knob/nbt_cluster.cpp` | Speed-file read gate and cluster/HUD drawing. |
| `src/android_auto/knob/test_cluster_stream_host.cpp` | AA cluster gating/display tests. |
| `src/android_auto/aa_video_capture.cpp` | AA channel-10 parser and `nav.state` writer. |
| `scripts/emulator.py`, `scripts/emulator/nav_emu.c`, `nav_feed.c` | Emulator guidance/speed hooks. |
| `docs/CLUSTER-GUIDANCE.md` | Updated user-facing AA rules and display locations. |
| `docs/DECODER.md` | Decoder readback, resolution and gating details. |
| `docs/FORK-CHANGES.md`, `docs/SETTINGS.md`, `CHANGELOG.md` | Updated feature notes. |

Key implementation commit:

| Commit | Date | Change |
|---|---|---|
| `1615798` | 2026-12-27 | Android Auto speed limit read off Google Maps/Waze map for cluster/HUD; AA-specific tracking, readback, tests; docs. |

Earlier related history on `main`: `7564c86`, `9146449`, `34fe46c`, `5926b52`, `454840d` (2026-12-14/15, initial Waze
reader); `b30f09e`, `baa04ce`, `b9a1816`, `765c99a` (2026-12-19, CarPlay Waze-only reader/readback); `5247f57`
(2026-12-19, speeding pulse); `11d525d` (2026-12-21, emulator cluster speed limit).
