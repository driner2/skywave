# Skywave

![Skywave playing a Belgian station, with the stations around it listed](docs/screenshot.png)

Every radio station in the world on a 3D globe. Turn the Earth, click a point
of light, and you're listening. Skywave loads the whole
[Radio Browser](https://www.radio-browser.info) directory (about 54,000
stations), caches it, and refreshes it weekly.

Stations with coordinates of their own are a point each. The rest share one
point per country (where that country's other stations are): hover it to see
how many, click it to hear the most popular and list them all. The player
marks those as "location approximate". Stations with no country at all can
still be found by searching.

Zoom in and the Earth sharpens: Skywave fetches NASA's Blue Marble Next
Generation tiles (down to about 500 m a pixel) for what's on screen, keeps
them in `~/.cache/skywave/tiles` (up to about 300 MB), and falls back to the
built-in map offline. Press L to put the station list away and give the globe
the whole window.

It follows the Omarchy theme accent and window rounding live, and speaks the
language picked under Setup > Language (English, Russian and Spanish so far).

## Shortcuts

| Key | Action |
| --- | --- |
| Space | Play or stop |
| R | Random station |
| N / P | Next or previous station in the list |
| F | Add or remove favorite |
| / or Ctrl+F | Search stations, countries, genres |
| L | Show or hide the station list |
| ← → ↑ ↓ | Turn the globe |
| + / − | Zoom in or out |
| 0 | Show the whole globe |
| [ / ] | Volume down or up |
| M | Mute |
| Esc | Clear the search |
| ? | Show all shortcuts |
| Q | Quit |

Drag to turn the globe; scroll or pinch on the touchpad to zoom toward the pointer; double-click to zoom in on a spot.

## Build

```sh
bin/build      # build/skywave
bin/test       # unit tests, offscreen
bin/install    # makepkg -fsi: installs it so it shows up in the launcher
```

Needs Qt 6 (base, declarative, multimedia with the FFmpeg backend, wayland),
all part of Omarchy.

## How it works

- `src/stationstore.*` downloads Radio Browser's station list in pages of
  10,000, falls back across its mirrors, places stations on the globe, and
  answers searches, "nearby" and favorites. The cache lives in
  `~/.cache/skywave`, favorites in `~/.local/share/skywave/favorites.json`.
- `src/globeview.*` renders the globe on the CPU, one band of rows per core:
  an orthographic sphere sampled from NASA's Blue Marble, lit from the upper
  left, with an atmosphere halo and every station as a soft point of light.
- `src/earthtiles.*` loads NASA GIBS tiles for the visible part of the globe
  when the built-in 4096-pixel map gets too coarse, from disk or the network.
- `src/player.*` plays streams with Qt Multimedia and reads the song title
  from the stream's ICY metadata, which Qt doesn't pass on by itself.

## Credits

Station data: [Radio Browser](https://www.radio-browser.info), a community
database. Skywave reports plays to it as its API asks. Earth: NASA's Blue Marble
Next Generation, served by NASA GIBS (public domain); the built-in map is
stitched from the same tiles. Country centres: Google's public
DSPL countries table. Theme and translation code follow Omacut and Monologue
(MIT, David Heinemeier Hansson).
