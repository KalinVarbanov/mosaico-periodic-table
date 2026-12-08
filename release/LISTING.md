# IDEA Center listing: Periodic Table 1.0.0

Uploaded as one IDEA Center package (`build/ideas/periodic-table-1.0.0-ideas.zip`,
built from `mosaico-ideas.json`, see `tools/ideas/README.md`). It carries the
website fields below and the device icon, name and description (English and
Simplified Chinese). The fields stay here for reference.

## Title

Periodic Table

## Summary (500 characters max)

All 118 elements on the ESP-Mosaico, colour-coded on one screen. Slide a finger across the table and a loupe shows each element; lift to open it. Every element has four pages: an overview with an animated Bohr atom, eight properties ranked among all elements, its electron shells and orbitals, and the story of its discovery and uses. Seven colour modes, from category to discovery era.

## Software Category

Tools (id 30)

## GitHub Link

https://github.com/KalinVarbanov/mosaico-periodic-table

## Images (first image is the cover)

All 1920×1080, in this order:

1. `images/cover.jpg` (cover)
2. `images/02_explore.png`
3. `images/03_four_pages.png`
4. `images/04_colour_modes.png`
5. `images/05_stories.png`

Device icon: `images/icon_64.png` (64×64), shipped in the package, not as a website image.

## Software Files

`periodic-table-1.0.0.irisfw` (Vibe Mode 0.2 System Update bundle, 1,437,872 bytes,
SHA-256 `b1c3ac71f89e645b453edbdc078a78bd959072f8177ad98907b9aa37897c3747`)

## Content (Markdown)

Same text as `ideas/content.md`:

```markdown
## Periodic Table

All 118 elements on the ESP-Mosaico, colour-coded on one screen. Slide a finger across the table and a loupe shows the element under it; lift to open it. Every element has four pages, and you can swipe straight through the table from hydrogen to oganesson.

### The table
- **Loupe:** a large copy of the element (symbol and name) follows your finger, placed where your hand does not cover it.
- **Seven colour modes:** tap the pill at the top to switch between category, state at 20 °C, block, electronegativity, density, melting point and discovery era.
- **Legend:** tap a legend chip to highlight one group. The last element you opened stays outlined.

### Four pages per element
- **Overview:** symbol, atomic number and mass, an animated Bohr atom, category, state, group and period, year of discovery.
- **Properties:** atomic mass, density, melting and boiling point (°C and K), electronegativity, ionization energy, electron affinity and van der Waals radius, each with a bar showing its rank among all elements.
- **Electrons:** electron configuration, electrons per shell, outer orbitals with spin arrows, and oxidation states.
- **Story:** who discovered it and when, where the name comes from, a short story and three everyday uses.

### How to use
1. Slide a finger across the table; lift on the element you want.
2. Swipe left or right for the previous or next element.
3. Swipe up or down to change pages.
4. Tap "‹ TABLE", pull down on the first page or press the AI button to go back.

### Compatibility
- ESP-Mosaico (ESP32-S31), Vibe Mode 0.2 or later. No modules or network needed.
- Install with System Update the first time.
- Built with ESP-IDF commit 7b9cc1ac and ESP-GSP 1.5.1.

### Data
Element data from the PubChem Periodic Table (public domain). Stories, name origins and uses written for this app. Font: Inter (SIL Open Font License 1.1).

### Source code
Full source, simulator support and build instructions are on GitHub (link above). Licensed under Apache 2.0.
```
