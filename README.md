# Periodic Table for ESP-Mosaico

All 118 elements on the 480×480 ESP-Mosaico screen, colour-coded by category.
Slide a finger across the table and a loupe shows the element under it; lift to
open it. Every element has four pages: an overview with an animated Bohr atom,
eight ranked properties, its electrons, and the story of its discovery and uses.

![Periodic Table](release/images/cover.jpg)

| | |
| --- | --- |
| ![Explore](release/images/02_explore.png) | ![Four pages](release/images/03_four_pages.png) |
| ![Colour modes](release/images/04_colour_modes.png) | ![Stories](release/images/05_stories.png) |

## Features

| Screen | What it shows |
| --- | --- |
| Table | All 118 elements, a loupe that follows your finger, seven colour modes, legend highlight, last viewed element outlined |
| Overview | Symbol, number, mass, animated Bohr atom, category, state, group and period, year of discovery |
| Properties | Mass, density, melting and boiling point (°C and K), electronegativity, ionization energy, electron affinity, van der Waals radius, each ranked among all elements |
| Electrons | Configuration, electrons per shell, outer orbitals with spins, oxidation states |
| Story | Discoverer and year, name origin, a short story, three everyday uses |

Colour modes: category, state at 20 °C, block, electronegativity, density,
melting point, discovery era.

## Hardware

ESP-Mosaico (ESP32-S31) with Vibe Mode 0.2 or later. No modules or network.

## Usage

| Input | Action |
| --- | --- |
| Slide on the table | Loupe over the element under the finger |
| Lift | Open that element |
| Tap the pill at the top | Next colour mode (arrows: previous / next) |
| Tap a legend chip | Highlight that group (tap again to clear) |
| Swipe left / right | Previous / next element |
| Swipe up / down | Next / previous page |
| Tap "‹ TABLE", pull down on the first page, AI button | Back to the table |

Settings (colour mode, last viewed element) are kept in NVS.

## Install a release

From the project folder (`esp-mosaico-vibe/projects/periodic_table`):

```sh
python ../../mosaico.py iris system-update --bundle release/periodic-table-1.0.0.irisfw
```

Use System Update for the first install.

## Build from source

From the workspace root (`esp-mosaico-vibe`):

```sh
python mosaico.py project sim --project projects/periodic_table --interactive
python mosaico.py iris system-update --project projects/periodic_table
```

Simulator seeding (environment variables of the host backend):
`PT_SIM_MODE=0..6`, `PT_SIM_LAST=<z>`, `PT_SIM_ELEMENT=<z>`, `PT_SIM_PAGE=0..3`,
`PT_SIM_BENCH=1`. Set `PT_BENCHMARK` to 1 in `main/main.c` to log frames per
second and bake times on the device.

Regenerate data and fonts (Python with Pillow for the fonts):

```sh
python components/app_elements/tools/gen_elements.py --strict
python components/app_ptable/tools/gen_fonts.py
python components/app_ptable/tools/gen_scene.py
```

The host render test (`components/app_ptable/test/render_test.c`) paints every
screen to PPM files, times the bakes and checks that discoverer names, uses and
stories fit their boxes.

## How it is drawn

The UI is one full-screen GSP canvas drawn by a small anti-aliased RGB565
renderer with Inter glyphs rasterised at build time. The table and each
detail page are baked into 480×480 PSRAM layers; neighbouring pages are baked
while the app is idle, so a swipe only composes two layers per frame. The loupe,
the orbiting electrons and the chrome are drawn on top.

## Project layout

| Path | Contents |
| --- | --- |
| `components/app_elements` | Element records generated from PubChem data and `data/stories.json` |
| `components/app_ptable` | Renderer, fonts, pages, touch controller, PC simulator backend, render test |
| `components/app_device` | Haptics, AI button, NVS settings |
| `components/app_display` | Display and touch setup |
| `main` | Device start-up and composition |
| `tools/store_shots` | Store image generator |
| `tools/ideas` | IDEA Center package notes |
| `release` | Release bundle, store images, listing texts |

## Data and licences

- Element data: [PubChem Periodic Table](https://pubchem.ncbi.nlm.nih.gov/periodic-table/) (public domain).
- Stories, name origins and uses: written for this app.
- Font: Inter (SIL Open Font License 1.1, `components/app_ptable/tools/fonts/OFL.txt`).
- Code: Apache-2.0 (`LICENSE`).
