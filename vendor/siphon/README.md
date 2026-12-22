# SIPHON

Fetches what a link points at: films and sound (yt-dlp), plain files and torrents (aria2, curl), a whole recording or a part of it. A Qt 6 program in C++, for any Linux desktop; part of [ZORIA](https://github.com/zoria-project/zoria).

Paste a link and press Enter. When the site says it is a recording, the recording is drawn: pull its two ends to take a part, or write the times. Below is the queue, a line for each; closed, the window leaves it working.

```
sh build.sh        # needs a C++20 compiler and Qt 6 (Widgets, DBus)
./install.sh       # for you alone, in ~/.local
siphon --help      # the command line: --add, --state, --do
```

yt-dlp fetches recordings (ffmpeg joins and cuts them), aria2 or curl everything else. SIPHON keeps its settings in `~/.config/siphon/siphon.json` and asks nothing of any server but the ones you give it.

Tests: `python3 tests/test_core.py` and `python3 tests/test_window.py`. They use stand-ins for the downloaders and never touch the network.

MPL-2.0.
