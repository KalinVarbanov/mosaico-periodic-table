# Store images

The five 1920×1080 store images and the 64×64 device icon in `release/images/`
are made from screens rendered by the app's own renderer (no mock-ups).

From the project folder, with MSYS2 gcc and Python with Pillow:

```sh
mkdir -p build/store_shots
gcc -O2 -Wall -Icomponents/app_ptable/include -Icomponents/app_ptable -Icomponents/app_elements/include \
    tools/store_shots/shots.c components/app_ptable/pt_gfx.c components/app_ptable/pt_render.c \
    components/app_ptable/pt_fonts_data.c components/app_elements/pt_elements_data.c -lm -o build/store_shots/shots.exe
build/store_shots/shots.exe build/store_shots
python tools/store_shots/make_assets.py build/store_shots release/images
```

`shots.c` writes 480×480 PPM screens (tables in each colour mode, loupe shots,
all four pages of a few elements). `make_assets.py` masks them with the R60
screen corners, places them on device faces and adds the headlines (Inter).
The icon is the table's silhouette in the real category colours.
