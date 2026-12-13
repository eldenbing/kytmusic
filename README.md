# KytMusic

Native KDE Plasma 6 desktop client for YouTube Music built with **C++20**, **Qt 6**, **Kirigami 6**, **KDE Frameworks 6**, **libmpv**, and **yt-dlp**.

## Highlights
- Native Breeze / Kirigami 6 UI (no Electron or embedded browser UI)
- Native C++ Innertube API client for Home, Search, Library, Playlists, Radio, Lyrics, and Telemetry
- `libmpv` audio playback over PipeWire with gapless transitions, 10-band equalizer, loudness normalization, and synced lyrics
- Encrypted credential storage via KWallet / Freedesktop Secret Service (`Qt6Keychain`)
- Full KDE integration: MPRIS2 (`org.mpris.MediaPlayer2.kytmusic`), System Tray (`KStatusNotifierItem`), Global Shortcuts (`KGlobalAccel`), and `KNotification`

## Build & Test
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
```

## Run
```bash
./build/kytmusic
```
