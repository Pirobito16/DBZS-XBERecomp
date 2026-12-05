<p align="center">
  <img src="./dbzs-title.png" alt="Dragon Ball Z: Sagas" width="520">
</p>

<h1 align="center">Unofficial Windows PC Recompilation</h1>

<p align="center">
  <a href="https://github.com/Pirobito16/DBZS-XBERecomp/releases"><strong>Windows releases</strong></a>
  &nbsp; · &nbsp;
  <a href="#getting-started">Installation</a>
  &nbsp; · &nbsp;
  <a href="https://github.com/Pirobito16/DBZS-XBERecomp/issues">Report an issue</a>
</p>

Play the original Xbox version of **Dragon Ball Z: Sagas** on Windows x64 with your own game files. Choose your frame rate, play with a controller or keyboard, and adjust the camera, HUD, and combat effects from the in-game settings.

## Getting started

1. Open [Windows releases](https://github.com/Pirobito16/DBZS-XBERecomp/releases). Under **Assets** for v118, download `DBZSagas-v118-Windows-x64.zip` and extract the entire ZIP.
2. Copy your own extracted **NTSC original Xbox** game into the included `assets` folder. You should see `assets/default.xbe` and `assets/data_xbox/worlds/chptr01.dbu`.
3. Double-click **`Play.cmd`**. It prepares the menu artwork and compiles the game code on your PC. Leave at least **1 GiB free** for this step.
4. Select **Start** when compilation finishes. For later sessions, launch **`DBZSagas.exe`** directly.

## PC features

Open **Settings → Recomp Settings** from the main menu or during a level.

| Feature | What you can do |
| --- | --- |
| Display and frame rate | Choose fullscreen, borderless, or windowed mode. Set your output resolution and frame rate. |
| Keyboard and controller | Set **Keyboard Player** to **Auto** to share Player 1. Button prompts follow the device you use. |
| Camera and HUD | Adjust targeting, camera behavior, and HUD placement. |
| Visual effects | Change particle capacity and toggle aura improvements. |

## Troubleshooting

If Windows reports a missing Visual C++ runtime, install the [Microsoft Visual C++ x64 Redistributable](https://aka.ms/vs/17/release/vc_redist.x64.exe). If first-launch compilation stops, check `logs/compile.log` in the extracted release folder.

To [report a bug](https://github.com/Pirobito16/DBZS-XBERecomp/issues), include the release version, your frame-rate setting, and the steps that reproduce it. For input issues, mention which devices were connected.

---

An independent, fan-maintained project by [Pirobito16](https://github.com/Pirobito16). Original game files are required and are supplied by the player.
