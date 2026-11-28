# BetterTrackPlug Viewer

This native Vita app reads `ux0:/data/TrackPlug/sessions.bin` from the journal-writing BetterTrackPlug kernel plugin. It installs separately from the Lua app under title ID `BTPVIEW01` and opens both the journal and legacy records read-only.

Browse all recorded play or select a day, week, month, or year. The calendar and timestamps use UTC, not the Vita's local time zone. Weeks start on Monday. The week and month grids mark days with play; the year grid groups play by month. Bars are relative to the busiest cell in the view.

Each journal view shows playtime, launches, and a per-title ranking. Open a title to see its average playtime per launch, first and last played, and up to four recent intervals in recording order. Playtime and timestamps are clipped to the selected period. A launch counts only in the period where it started, so a title can have playtime with no launches and no average. Resumes never count as launches.

Incomplete, damaged, or unsupported journal records stop the scan. The viewer reports what happened and shows any usable earlier records.

The **Legacy** tab lists undated lifetime playtime per title from `ux0:/data/TrackPlug/Records/*.bin`, even if there is no journal. It accepts four- and eight-byte little-endian totals in seconds and skips malformed records. The plugin still updates these files, so their totals can include play already in the journal. The viewer never adds the two totals or uses legacy data to infer dates, launches, or intervals.

## Build

Install [VitaSDK](https://vitasdk.org/) and its `libvita2d` package. With `VITASDK` set and `$VITASDK/bin` on `PATH`, run from the repository root:

```sh
cmake -S viewer -B viewer/build/vita -DCMAKE_BUILD_TYPE=Release
cmake --build viewer/build/vita
make -C viewer test
```

The output is `viewer/build/vita/BetterTrackPlugViewer.vpk`. The host tests check calendar boundaries, the period reader, and legacy totals loaded from a fixture directory. They do not need VitaSDK.

## Install and use

Install the VPK with VitaShell. VitaShell may warn about extended permissions because the app needs read access to the shared `ux0:/data` directory. To collect dated intervals, install and activate the journal-writing kernel plugin separately. Play a tracked title and close or suspend it to record a completed interval. You can browse existing legacy records without installing the new plugin.

- D-pad Left/Right or tap a tab to switch views. In a dated view, L/R or **Prev/Next** moves one period and Circle or **Today** jumps to the current UTC period.
- Tap a calendar cell to open its day or month. With buttons, press Select to focus the calendar, use the D-pad to move, then press Cross to open a cell. Select returns focus to the title list.
- D-pad Up/Down selects a title. In journal views, Cross or a tap opens details, and Circle or **Back** closes them. Tap the page buttons to page through a long list. In **All** and **Legacy**, L/R also changes title pages.
- Square or **Sort** cycles through playtime, launches, average, first played, last played, and title ID in journal views. In **Legacy**, it toggles between lifetime playtime and title ID.
- Triangle or **Reload** rereads the data for the active tab. Start exits.
