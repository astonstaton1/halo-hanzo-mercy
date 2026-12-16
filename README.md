# Hanzo & Mercy for Halo: Combat Evolved

A single-player campaign mod for OpenCE on Windows. Play as Hanzo alongside an AI Mercy companion. The mod adds a chargeable bow, movement abilities, Dragonstrike, healing, damage boost and resurrection.

[Download the Windows preview](https://github.com/astonstaton1/halo-hanzo-mercy/releases/download/v0.1.0-preview/Hanzo-Mercy-Windows-preview.zip) · [Release notes and checksum](https://github.com/astonstaton1/halo-hanzo-mercy/releases/tag/v0.1.0-preview)

**This preview requires your own compatible Halo campaign maps.** The gameplay code runs without the separate character pack. The custom character bodies, first-person bow model, sounds, portraits and some HUD elements will be missing. The ZIP contains the modded OpenCE build, SDL, a launcher and notices. It contains no disc image, Halo map files or extracted Overwatch media.

## What the download looks like

Captured during a clean test of this Windows release on The Silent Cartographer, using only local Halo maps.

![Windows preview without optional character assets](screenshots/preview.png)

## Install

1. Extract **Hanzo-Mercy-Windows-preview.zip** to a new writable folder. Keep the original game and your regular OpenCE install separate.
2. Copy the **maps** folder from your working OpenCE installation to **mod-runtime/maps**. Check that **mod-runtime/maps/ui.map** and the campaign levels are present.
3. Double-click **Play Hanzo Mod.cmd** and start a campaign. The launcher stores progress in **saves/hanzo** inside this copy.
4. To go back to the original game, start it from your usual installation. Keep your saves before replacing any preview folder.

Use a Windows computer with OpenGL 4.5 support. A retail PC or MCC install alone does not provide the expected OpenCE map layout. If startup fails, check **mod-runtime/halo.log**. The development build also records mod events in **mod-runtime/hm-play.log**. Check logs for local paths before sharing them.

## Development screenshots

The following captures show a local development setup with **additional media that is absent from the download**. They illustrate the art and effects in that setup.

| First-person view | Dragonstrike |
|---|---|
| ![Bow and campaign HUD](screenshots/09600.png) | ![Blue dragon effect](screenshots/14400.png) |
| Mercy supporting the player | Campaign vehicle sequence |
| ![Mercy on the beach](screenshots/28800.png) | ![Vehicle section with companion](screenshots/31200.png) |

## Build from source

The green Code button downloads the source overlay. For the compiled build, use the release link above. Start with a fresh checkout and the [OpenCE Windows build prerequisites](https://github.com/OpenCommunityEdition/OpenCE/blob/76addf661f02e2fd090d7b00f9dd12c29e562a9b/port/windows/README.md).

```powershell
git clone https://github.com/OpenCommunityEdition/OpenCE.git engine
git -C engine checkout 76addf661f02e2fd090d7b00f9dd12c29e562a9b
python tools/Apply-Mod.py
Set-Location engine
python configure.py --release --portable --lto=off --pgo=off
ninja windows
```

The installer modifies the source tree under **engine**. Copy **halo.exe** and **SDL3.dll** from **engine/build/windows** to **mod-runtime** inside the folder that contains the launcher. Keep release builds free of local debug paths.

This is an unofficial fan project. Halo, Overwatch, their characters and their assets belong to their respective owners. OpenCE and its dependencies retain their own notices in this repository. No affiliation or endorsement is implied.
