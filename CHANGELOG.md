# Changelog

What changed between releases, newest first. The release workflow publishes
the section for the tag it builds, and refuses to build a version that has no
section here (see `RELEASE.md`). Unreleased work goes under `[Unreleased]`.

## [Unreleased]

## [1.3.4] - 2026-12-24

### Changed

- **FG Mode "Dynamic"** now shows a note that it may not work under Proton yet:
  DXVK-NVAPI lacks functions it needs. A fixed Multi-Frame Count is the
  reliable choice.
- A `DXVK_NVAPI_DRS_SETTINGS` in the custom launch parameters is added to the
  DLSS overrides set in ProtonForge. It used to replace them.

### Fixed

- Importing launch options from Steam kept only the `DXVK_NVAPI_DRS_SETTINGS`
  entries ProtonForge has an option for. The others — such as DLSS 5 Neural
  Rendering's `NGX_DLSS_NR_OVERRIDE` — are now preserved, and entries written
  in lower case are recognised.
- The `.deb` download links in the release notes led to a "not found" page.

## [1.3.3] - 2026-12-15

### Changed

- **DLSS overrides reach Streamline games.** Every Super Resolution, Ray
  Reconstruction or Frame Generation override now also writes
  `SL_DLSS_OVERRIDE=on`, which NVIDIA's R620 guide documents as extending the
  driver overrides to games that use DLSS through Streamline — most recent
  ones. Read by GE-Proton 11-7, Proton-CachyOS 11.0-20261005, Proton 11.0-3
  and newer; older versions ignore it. **The launch options of every game with
  a DLSS override change** — apply them to Steam again if you launch from
  Steam.
- **VKD3D Descriptor Heap.** GE-Proton 11-19 turns the descriptor heap off
  again on NVIDIA's driver (black scene with only the HUD in some DX12 games,
  vkd3d-proton#2872). *Force on* now also sets
  `PROTON_VKD3D_DESCRIPTOR_HEAP=1`, which keeps it on there, and is no longer
  called "not needed" on GE-Proton. It is on Proton-CachyOS 11.0-20261203 and
  newer, which ships vkd3d-proton 3.2. *Off* works on that Proton-CachyOS too,
  and is reported as not needed on GE-Proton 11-19 and newer with NVIDIA's
  driver.
- **Reflex** is reported as not needed on Proton-CachyOS 11.0-20261005 and
  newer as well (NVIDIA driver 615 or newer), whose DXVK-NVAPI drives Reflex
  without the Vulkan layer.

## [1.3.2] - 2026-12-04

### Added

- **VKD3D Descriptor Heap** is a choice of three: vkd3d-proton's default,
  *Force on* (`VKD3D_CONFIG=descriptor_heap`) or *Off*
  (`VKD3D_CONFIG=no_descriptor_heap`). vkd3d-proton 3.2 — in GE-Proton from
  11-13 — uses the descriptor heap by default and no longer reads the old flag;
  *Off* is the way back for a game that crashes with it.

### Changed

- Notes that an option is **not needed** any more:
  - **Descriptor heap forced on**, on GE-Proton 11-13 and newer.
  - **D7VK**, on GE-Proton 11-14 and newer, where it is the default for 32-bit
    D3D7/6/5/3 games. Proton-CachyOS still needs it.
  - **Reflex**, now also on Valve's Proton 11.0-3 and newer (with NVIDIA driver
    615 or newer), whose DXVK-NVAPI drives Reflex without the Vulkan layer.
- **NGX Updater** warns below NVIDIA driver 620, the first to ship the updater
  (`nvngx_update.exe`).
- The **Flatpak bundle** on the releases page carries its version in the name,
  like the AppImage: `ProtonForge-X.Y.Z-x86_64.flatpak` instead of
  `protonforge.flatpak`.

## [1.3.1] - 2026-11-18

### Added

- **Force HDR** in the HDR tab (`PROTON_FORCE_HDR=1`, GE-Proton 11-12 and
  newer): offers HDR even when the desktop reports SDR — KDE Plasma with the SDR
  brightness at the monitor's peak, or Hyprland's `cm_auto_hdr`. From GE-Proton
  11-12, `PROTON_ENABLE_HDR=1` no longer does this. Only for monitors that really
  are HDR, and only with Wayland enabled; ProtonForge says so when Wayland is off.
- **Streamline Upgrade** in the DLSS tab (`PROTON_STREAMLINE_UPGRADE=1`,
  GE-Proton 11-12 and newer): downloads a current NVIDIA Streamline for games
  whose own copy is too old for the Frame Generation override.

### Changed

- **Reflex** gets a note that the switch is not needed with NVIDIA driver 615 or
  newer and DXVK-NVAPI 0.9.3 (GE-Proton 11-12 and newer): Reflex works there
  without the separately installed Vulkan layer.
- **HDR on GE-Proton 11-9 and newer** gets a note that the option is no longer
  needed: GE detects HDR per monitor by itself and recommends leaving
  `PROTON_ENABLE_HDR` off — Wayland and HDR enabled in the desktop are enough.
  The launch string is unchanged; Proton-CachyOS still reads `DXVK_HDR`.

### Fixed

- **Disable auto-HDR** was reported as having no effect on GE-Proton. GE-Proton
  detects HDR automatically from 11-9 and honours `DXVK_NO_HDR` there as well.

## [1.3.0] - 2026-10-14

### Action needed: games with a scaling ratio

A scaling ratio saved without the mode **CUSTOM** never took effect, because
the driver reads a ratio in no other mode. ProtonForge now writes CUSTOM with it,
so the launch string of those games changes. If you start such a game from
Steam, open it, close Steam and click **Write to Launcher** once. A direct
launch from ProtonForge needs nothing, and no other game is affected.

### Added

- **Controller input** in the Proton tab: *without Steam Input*
  (`PROTON_NO_STEAMINPUT=1`, hides Steam's virtual controller — against doubled
  inputs, while DualSense haptics keep working) or *SDL for all controllers*
  (`PROTON_PREFER_SDL=1`, for controllers that are not detected or misbehave).
  Proton-CachyOS and GE-Proton (SDL from 10-7, without Steam Input from 10-8 and
  there only with Wayland); Valve's Proton has neither, and says so.
- **More compatibility warnings**, checked against the Proton the game would
  really start with:
  - the DLSS overrides (Super Resolution, Ray Reconstruction, Frame
    Generation) on a Proton whose DXVK-NVAPI cannot pass them on — Valve's
    Proton before 10.0-1, GE-Proton before 9-26, Proton-CachyOS before
    9.0-20250227;
  - the DLSS indicator, Wayland and HDR on Valve's Proton, which has no switch
    for any of them;
  - DLSS on a GTX card;
  - DLSS, Reflex and the other NVIDIA options on a machine without an NVIDIA
    GPU (one line for all of them);
  - `ENABLE_HDR_WSI` with NVIDIA driver 595 or newer, which no longer needs it.
- **Scaling ratio as a slider** (33–100 %) for Super Resolution and Ray
  Reconstruction. It is live with mode **CUSTOM** — the only mode the driver
  reads a ratio in — which Ray Reconstruction now offers as well. A Proton
  whose DXVK-NVAPI does not know the ratio yet (Valve's Proton before 10.0-2,
  GE-Proton before 10-4, Proton-CachyOS before 10.0-20250601) gets a warning.
- **Frame Generation preset C** ("Performance Mode", beta): NVIDIA's lighter
  frame generation model, up to 35 % faster at some cost in image quality, for
  Frame Generation, Multi-Frame Generation and Dynamic Multi-Frame Generation on
  RTX 40/50. NVIDIA has not said which DLSS version brings it, so choosing it
  shows a note; a DLL that does not know it keeps its default preset — the DLSS
  indicator shows which one is in use.
- **Refresh Artwork** in the Library menu and in a game's right-click menu:
  downloads the cover art again and retries images that failed to load. A
  download that fails keeps the image already shown. Cover art also refreshes
  itself once a day, quietly in the background.
- The command line reports the same warnings: `featureWarnings` in the JSON of
  `--apply` and `--launch` (also with `--dry-run`), and `warning:` lines on
  stderr for `--print-launch-options`, whose stdout stays the launch string.

### Changed

- **Enable All HDR Options** leaves `ENABLE_HDR_WSI` off with NVIDIA driver 595
  or newer, and counts as "all on" without it there.

### Fixed

- **Newer Steam games had no cover art** (Corsair Cove, Graveyard Keeper 2, many
  demos and playtests): Steam keeps their artwork under a path that cannot be
  derived from the app id, so the old address answered "not found". Cover art
  now comes from the Steam client's own cache when it has one, and otherwise
  from the Steam store's data — in the library and the Game Stores dialog.
- **A scaling ratio did nothing** unless the mode was CUSTOM, which ProtonForge
  never wrote. A saved ratio without a mode now gets CUSTOM, so it takes effect
  — the launch string of those games changes, so write them to Steam again if
  you start them from there. A ratio under 33 % is no longer written; the
  driver does not accept it.
- **Launching from the command line ignored the executable chosen in the
  settings panel** (`--launch` started whatever the search found); every launch
  now starts the chosen one.
- Without a chosen executable, the settings panel and a launch could pick
  **different files** — they used two searches with different rules. There is
  one now: GOG's own play task first, never a launcher if the game itself is
  there, and for native games no more libraries or Node addons mistaken for the
  game (an Electron game used to resolve to a `package.json`).

## [1.2.0] - 2026-10-09

### Action needed: write your launch options to Steam again

Proton 11 and DXVK 3.0 stopped reading several variables ProtonForge used to
write, so the launch strings it builds have changed. **ProtonForge never writes
to Steam by itself** — launch options you wrote with an earlier version stay in
Steam unchanged, and a game started from Steam keeps using them. Open each game
you configured, close Steam, and click **Write to Launcher**. If you only launch
from ProtonForge, nothing needs doing: a direct launch always uses the current
settings. `--list-games` reports per game whether Steam's stored options are
current (`launchOptionsCurrent`).

### Changed

- **Frame rate limit** is written as `DXVK_CONFIG=dxvk.maxFrameRate=N` (plus
  `VKD3D_FRAME_RATE`). DXVK 3.0 removed `DXVK_FRAME_RATE`, and Valve's Proton
  11 ignores it — the cap had stopped working for D3D8–11 games there.
- **NVAPI** is on by default in every current Proton, so nothing is written
  while it is enabled. Disabling it writes `PROTON_DISABLE_NVAPI=1`;
  `PROTON_ENABLE_NVAPI`, which no current Proton reads, is no longer written.
- **NTSync** is a three-way choice: Proton default, force on
  (`PROTON_USE_NTSYNC`, Proton 10 and older) or off (`PROTON_NO_NTSYNC`,
  Proton 11, where it is on by default).
- **HDR** writes `DXVK_HDR=1` alongside `PROTON_ENABLE_HDR=1` — Proton-CachyOS
  retired the latter. **D7VK** likewise writes `PROTON_D7VK_DDRAW=1`, the name
  Proton-CachyOS reads, alongside `PROTON_USE_D7VK=1`.
- **High Priority** (`PROTON_PRIORITY_HIGH`) is gone: no current Proton reads
  it. A string that has it keeps it as a custom parameter.
- The Proton selector's default is now **Automatic** — Steam's choice for the
  game, else the newest installed Proton — and shows which Proton it resolves
  to. **Latest Proton-CachyOS** is a separate entry that ignores Steam's
  choice, and the "Latest …" entries are only offered for kinds that are
  actually installed.
- **Render presets** describe themselves: each entry names its model and what
  it is for (K: default for DLAA/Quality/Balanced, M: Performance, L: Ultra
  Performance; A–D removed in DLSS 310, E/F deprecated). "LATEST" is now
  called **Recommended**, which is what DLSS 310 made it mean. G/H/I/N/O, which
  were never real models, are no longer offered — a game that has one saved
  keeps it and shows it as "(saved, not in list)".
- **Ray Reconstruction** has its own preset list (D, E and the new F) instead
  of sharing Super Resolution's.

Older launch strings still import: the retired variables are recognised and
rewritten in the new form on the next write.

### Added

- Pin a DLSS version for the DLSS upgrade (`PROTON_DLSS_UPGRADE=310.9.1`,
  Proton-CachyOS and GE-Proton 10-26+).
- Compatibility warnings know the GPU generation (Smooth Motion needs RTX 40
  with driver 580.82+ or RTX 50; Frame Generation RTX 40+; Multi-Frame
  Generation RTX 50) and Valve's own Proton (no d7vk, no DLSS upgrade, no
  descriptor heap in 11.0).
- `--list-games` reports `launchOptionsCurrent`: whether the launch options
  Steam has stored for a game are the ones ProtonForge would write.
- **Dynamic Multi-Frame Generation:** with FG mode "Dynamic", a target frame
  rate and a maximum frame count
  (`NGX_DLSSG_DYNAMIC_TARGET_FRAME_RATE`, `NGX_DLSSG_DYNAMIC_MULTI_FRAME_COUNT_MAX`;
  RTX 50, DXVK-NVAPI 0.9.2+). Support under Proton is still incomplete.
- Ray Reconstruction preset **F** (Ray Reconstruction 2, DLSS 310.9.1+).
- **Smooth Motion: present on graphics queue** (`NVPRESENT_QUEUE_FAMILY=1`)
  makes third-party overlays such as MangoHud work with Smooth Motion, at a
  small performance cost.
- A warning when Smooth Motion and the DLSS Frame Generation override are both
  on — NVIDIA advises against combining them.
- **D3D12 NVIDIA Shader Extensions** (`DXVK_NVAPI_D3D12_NV_SHADER_EXTN=1`,
  experimental): Shader Execution Reordering for DirectX 12 ray and path
  tracing, e.g. in Alan Wake 2, Cyberpunk 2077 and many Unreal Engine 5 games.
  Needs DXVK-NVAPI 0.9.2 and vkd3d-proton 3.0.1 (Valve Proton 11.0-2+).

### Fixed

- **Direct launch picked the wrong Proton:** "Latest Proton-GE" chose
  GE-Proton9-20 over GE-Proton11-7, the default took the *oldest*
  Proton-CachyOS, and Steam's own per-game choice (`proton_11`,
  `proton_experimental`, `proton-stable`, or a custom tool's registered name)
  was never found, so the default was used instead.
- The compatibility warnings now judge the Proton a launch would really use,
  including Steam's per-game choice.
- A `DXVK_CONFIG` or `VKD3D_CONFIG` in Custom Launch Parameters no longer
  silently replaces the frame cap or the descriptor heap; both are merged.
- Foreign `VKD3D_CONFIG` flags imported from Steam (e.g. `dxr`) were dropped
  on the first edit in the settings panel.
- The `.deb` for Debian trixie and Ubuntu 26.04 showed no icons: Qt's SVG
  plugin moved from `libqt6svg6` to `qt6-svg-plugins` there, and the package
  only depended on the former.

## [1.1.0] - 2026-08-11

GOG support: sign in, browse and install GOG games, and launch them through
Proton next to the Steam library. See the GitHub release for the full list.
