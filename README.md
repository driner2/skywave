# Skywave

![Skywave playing a Belgian station, with the stations around it listed](docs/screenshot.png)

Every radio station in the world on a 3D globe. Turn the Earth, click a point
of light, and you're listening.

Skywave is a desktop app for [Omarchy](https://omarchy.org) (and any Linux
with Qt 6), written in C++ and Qt Quick.

## Features

- **Every station.** Skywave loads the whole
  [Radio Browser](https://www.radio-browser.info) directory (about 54,000
  stations), caches it, and refreshes it weekly.
- **A real globe.** The Earth is rendered as a lit sphere with an atmosphere,
  from Sentinel-2 cloudless satellite imagery. Zoom in and it sharpens down to
  about 10 m a pixel (city blocks, fields, roads), fetching only what's on
  screen.
- **Points, not clutter.** Stations with coordinates of their own are a point
  each. The rest share one point per country: hover it to see how many, click
  it to hear the most popular and list them all.
- **City names** come in as you zoom in, from megacities on the whole globe
  down to towns of 15,000 people.
- **Search** by name, country, language or genre; lists of stations nearby;
  favorites; a random station on R.
- **Now playing**: the current song, read from the stream's own metadata.
- **Settings** for the language (16 languages, including Arabic right to
  left), the colour and size of station and favorite points.
- **Omarchy-native**: follows the theme's accent colour and window rounding
  live, speaks the language picked under Setup > Language, and is driven from
  the keyboard.

## Install

On Omarchy or Arch Linux:

```sh
git clone https://github.com/driner2/skywave.git
cd skywave
bin/install    # builds a package with makepkg and installs it
```

Skywave then shows up in the app launcher. To build without installing, run
`bin/build` and start `build/skywave`.

It needs Qt 6.5 or newer: `qt6-base`, `qt6-declarative`, `qt6-multimedia`
with the FFmpeg backend (`qt6-multimedia-ffmpeg`), `qt6-wayland`, plus `make`
and a C++17 compiler. All of these come with Omarchy.

## Shortcuts

| Key | Action |
| --- | --- |
| Space | Play or stop |
| R | Random station |
| N / P | Next or previous station in the list |
| F | Add or remove favorite |
| / or Ctrl+F | Search stations, countries, genres |
| L | Show or hide the station list |
| C | Show or hide city names |
| S or Ctrl+, | Settings |
| ← → ↑ ↓ | Turn the globe |
| + / − | Zoom in or out |
| 0 | Show the whole globe |
| [ / ] | Volume down or up |
| M | Mute |
| Esc | Clear the search |
| ? | Show all shortcuts |
| Q | Quit |

With the mouse or touchpad: drag to turn the globe, scroll or pinch to zoom
toward the pointer, double-click to zoom in on a spot.

## Project files

```text
skywave/
├── skywave.pro            qmake project: Qt modules, sources, resources
├── bin/
│   ├── build              qmake6 + make into build/skywave
│   ├── test               builds and runs the unit tests offscreen
│   └── install            builds and installs the package (makepkg -fsi)
├── src/
│   ├── main.cpp           starts the app and hands the C++ objects to QML
│   ├── station.h          one station: name, stream, country, tags, position
│   ├── stationstore.h/.cpp  the station directory (see below)
│   ├── globemath.h        sphere maths: latitude/longitude, view rotation
│   ├── globeview.h/.cpp   the globe, its station points and city names
│   ├── earthtiles.h/.cpp  sharper imagery tiles, loaded as you zoom in
│   ├── player.h/.cpp      plays streams, reads the current song title
│   ├── theme.h/.cpp       follows the Omarchy accent and window rounding
│   ├── translator.h/.cpp  follows the Omarchy language, or the one picked
│   ├── Main.qml           the window: globe, search, lists, player, keys
│   ├── StationRow.qml     one station in the side list
│   ├── SettingsPanel.qml  the settings window
│   ├── GlyphButton.qml    round buttons with vector icons
│   ├── resources.qrc      what's compiled into the binary
│   ├── i18n/*.json        translations, one file per language
│   └── assets/
│       ├── earth.jpg      the built-in map (4096 × 2048)
│       ├── cities.tsv     34,000 cities: name, position, population
│       └── centroids.json a position for every country
├── tests/
│   ├── skywave_tests.pro  the test project
│   ├── skywave_tests.cpp  unit tests (Qt Test)
│   └── page.json          a sample page of Radio Browser data
├── pkgbuild/
│   ├── PKGBUILD           the Arch package
│   ├── skywave.desktop    the launcher entry, translated
│   ├── skywave.svg        the app icon
│   └── skywave-symbolic.svg  the monochrome icon for bars
└── docs/screenshot.png    the picture at the top of this file
```

### How the pieces work

- **`stationstore`** downloads Radio Browser's station list in pages of
  10,000, falling back across its mirrors, and caches it in
  `~/.cache/skywave/stations.bin`. It places stations on the globe (a
  country's stations without coordinates share the median position of that
  country's other stations), and answers searches, "nearby" lists and
  favorites, which are kept in `~/.local/share/skywave/favorites.json`.
- **`globeview`** renders the globe on the CPU, one band of rows per core: an
  orthographic sphere sampled from the imagery, lit from the upper left, with
  an atmosphere halo and every station as a soft point of light. City names
  are placed biggest first without overlapping, and each one is drawn once and
  reused, so a frame stays around 15–20 ms.
- **`earthtiles`** fetches Sentinel-2 cloudless tiles (EOX's WGS84 grid,
  levels 4 to 13) for the part of the globe on screen, once the built-in map
  (level 3 of the same imagery) gets too coarse. Tiles are kept in
  `~/.cache/skywave/s2tiles`, up to about 300 MB.
- **`player`** plays streams with Qt Multimedia. Qt doesn't pass on the song
  titles that Icecast and Shoutcast streams carry, so it reads them itself
  from a short side connection every 20 seconds.
- Settings (language, colours, point size, list and city names) are stored
  with Qt's settings in `~/.config/skywave/`.

## Development

```sh
bin/build      # build/skywave
bin/test       # unit tests, offscreen
```

Translations are flat JSON files in `src/i18n/`, from the English text to
the translation; counted strings ("%Ln stations") give one entry per plural
form. A new language needs its file, a line in `src/resources.qrc`, and an
entry in the language list in `src/SettingsPanel.qml`. The tests check that
every catalog has every string and the plural forms its language needs.

## Credits and licenses

- **Code:** MIT, see [LICENSE](LICENSE); the data licenses are in [NOTICE](NOTICE). Theme and translation code follow
  Omacut and Monologue (MIT, David Heinemeier Hansson).
- **Stations:** [Radio Browser](https://www.radio-browser.info), a community
  database. Skywave reports plays to it, as its API asks.
- **Earth imagery:** [Sentinel-2 cloudless 2025](https://s2maps.eu) by EOX
  IT Services GmbH (contains modified Copernicus Sentinel data 2025),
  licensed CC BY-NC-SA 4.0. The imagery, including the built-in map, is for
  non-commercial use only.
- **Cities:** [GeoNames](https://www.geonames.org), CC BY 4.0.
- **Country centres:** Google's public DSPL countries table.
