![Screenshot](https://i.imgur.com/O1G0EUq.png)
# What is this?
A plugin that keeps track of how long you played your games, and an app to show you the values.

# How is this "Better"?
- As it's rewritten as a kernel plugin, the files that record the playtime won't ever get corrupted.
- It only writes to file when you close/launch or suspend/resume the games so it doesn't murder your memory card, unlike the old one.
- Complete support for Adrenaline and Adrenaline Bubbles.
- You can add apps/games you selected to a blacklist (located at ux0:/data/TrackPlug/blacklist.txt)
- The app works at 60FPS instead of 30FPS.

# How do I install this?
Just put BetterTrackPlug.skprx under *KERNEL in config.txt
```
*KERNEL
ur0:tai/BetterTrackPlug.skprx
```
install the vpk.
Reboot.

# How do I use this?
- UP/DOWN to navigate.
- Triangle to prompt clearing playtime of the selected record, asks if you want to blacklist if you do clear the playtime.

# Notes
![Bubbles](https://i.imgur.com/qZwPMXU.png)
I would advise you to set up your bubbles in a way that their title ID's will be the same as the corresponding PSP game's title ID instead of the default PSPEMUXXX, this way, they will use the same file that stores the playtime and you won't see the game twice on the list if you launch it both from bubble or directly from adrenaline.

As it's currently not possible for me to extract icons from inside Adrenaline, games launched directly from Adrenaline won't have any icons if there is no corresponding bubble for the said game. I also don't think it would be efficient even if I knew how to do it.

Please let me know if you see any bugs, it would be extremely helpful.

## Developing session history

Run `make -C tests test` with a host C99 compiler. No Vita SDK is needed.

[`src/session_history.h`](src/session_history.h) describes the portable model. It
returns completed play intervals with a title ID, a Unix start timestamp, and
elapsed playtime in microseconds. An interval marks whether it began with a
launch or a resume, so a resume does not count as another launch.

To calculate calendar totals, a consumer can split each interval at its chosen
local calendar boundaries and sum the overlap with each day, week, month, or
year. Use `[start, start + duration)` so adjacent periods never count the same
time twice. The model does not choose a time zone or store intervals.

[`src/session_journal.h`](src/session_journal.h) encodes completed intervals
into versioned records. See the [journal format](docs/session-journal.md) for
how to read a sequence of records and handle incomplete or damaged entries.
The codec does not open or write files. The Vita plugin and app do not call
these modules yet, so existing records and device behavior are unchanged.

# Credits
- Special thanks to **teakhanirons**, [dots-tb](https://github.com/dots-tb), [cuevavirus](https://github.com/cuevavirus/) and Team CBPS for helping me make this plugin and not losing their minds because of my questions. Without their help I wouldn't even know where to start.
- [Rinnegatamante](https://github.com/Rinnegatamante) for [LPP-Vita](https://github.com/Rinnegatamante/lpp-vita) and making the idea of TrackPlug in the first place.
- [Electry](https://github.com/Electry/) for his code chunk responsible for getting titles inside Adrenaline.
- **ecamci** for making the assets.
- chinseng85 for adding the ability to store games' icons so when you remove them, you will still be able to see their icons.
