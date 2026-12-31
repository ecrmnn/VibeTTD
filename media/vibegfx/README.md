# VibeGFX

The upscaled graphics of VibeTTD: the graphics of [OpenGFX](https://github.com/OpenTTD/OpenGFX) 8.0 at four times the
resolution. Like OpenGFX, they are licensed under the GNU General Public License version 2.

The sprites are in `art/`. Most are upscaled from the originals with `upscale.py` (`art/upscaled/`). The two temperate
stadiums and the subway entrance are redrawn from the 3D models in `town/` (`art/touchup/`, which wins over the
upscaled ones).

## Packing the set

The game cannot load the sprites as they are: they have to be packed into a graphics set first. This needs a C compiler
and Python with Pillow, numpy and scipy. Put the `.grf` files of OpenGFX 8.0 in `build/vibegfx/opengfx/`; the game
downloads them in `OpenGFX-8.0.tar`. Then, from the repository root:

```sh
python media/vibegfx/pack.py build/vibegfx/opengfx media/vibegfx/art build/baseset/vibegfx-upscaled
```

The game, run from `build/`, finds the set, and uses it unless you chose another one before. To use it with another
build, copy the folder into the `baseset` folder of your OpenTTD documents.

The set has its own version of `media/baseset/vibettd.grf`, with the sprites that VibeTTD adds.

## Changing the sprites

```sh
python media/vibegfx/upscale.py                   # all of art/upscaled
python media/vibegfx/upscale.py vibettd:1         # only some sprites, here the first one of vibettd.grf
(cd media/vibegfx && python -m kit.render)        # all of art/touchup
```
