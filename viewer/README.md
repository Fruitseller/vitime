# BetterTrackPlug Viewer

This native Vita app reads `ux0:/data/TrackPlug/sessions.bin` from the journal-writing BetterTrackPlug kernel plugin. It opens the file read-only and does not use the old Lua app's undated `Records/*.bin` totals. It installs separately from the Lua app under title ID `BTPVIEW01`.

The ranking covers all completed intervals recorded in the journal. Open a title to see its playtime, launches, average playtime per recorded launch, first start, last end, and last four intervals in recording order. Timestamps are UTC. An interval started by resume adds playtime but does not add a launch. Incomplete, corrupt, or unsupported records stop the scan; the viewer reports what happened and shows any valid earlier records. Calendar views and legacy totals import are not part of this viewer yet.

## Build

Install [VitaSDK](https://vitasdk.org/) and its `libvita2d` package. With `VITASDK` set and `$VITASDK/bin` on `PATH`, run from the repository root:

```sh
cmake -S viewer -B viewer/build/vita -DCMAKE_BUILD_TYPE=Release
cmake --build viewer/build/vita
make -C viewer test
```

The output is `viewer/build/vita/BetterTrackPlugViewer.vpk`. The host test checks the reader with real-format bytes emitted by the shared journal codec, including invalid and incomplete inputs. It does not need VitaSDK.

## Install and use

Install the VPK with VitaShell. VitaShell may warn about extended permissions because the app needs read access to the shared `ux0:/data` directory. Install and activate the journal-writing kernel plugin separately. Play a tracked title and close or suspend it to record a completed interval.

- D-pad Up/Down to select a title, L/R to change pages, and Cross to open details. You can also tap a title or the page buttons.
- Circle or **Back** closes details.
- Square or **Sort** switches the ranking between playtime and launches.
- Triangle or **Reload** rereads the on-disk journal. Start exits.
