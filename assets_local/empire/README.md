# CAMP TO EMPIRE's drawings

Black line art in the mood of woodcuts and hand-drawn city maps: clean outlines,
hatching for shade, no grey. Ours, drawn for this game.

**Written by [`tools_local/empire/draw_empire_svgs.py`](../../tools_local/empire/draw_empire_svgs.py)**,
not by hand: edit the script and rerun it so every drawing stays on the same
geometry, then run [`tools_local/empire/gen_empire_art.sh`](../../tools_local/empire/gen_empire_art.sh)
to regenerate `src/apps_local/empire/EmpireArt.h`.

## The rules these files follow

**One shared `viewBox="0 0 96 96"`, and one tile on it.** The generator
rasterizes that canvas at 120px for the map's 80px tiles (`empire::kTileW`).
Within the canvas, the ground diamond's
corners are (48,64) top, (80,80) right, (48,96) bottom, (16,80) left. The map
draws a sprite with its canvas's (48,64) on the tile's top vertex, so nothing
needs a per-sprite offset. A building may rise to the top of the canvas; the
Airport, which covers 2x2 tiles, is the one exception and gets its own canvas.

**Light from the left.** The left face (largest v) is white and carries doors,
windows and signs; the right face (largest u) is hatched.

**Strokes:** 2.2 for outlines, 1.5 for hatching and detail. Anything thinner
antialiases to grey and the generator's threshold drops it.

**White fills are not opaque on their own.** The generator packs white as
transparent, so each building also gets a silhouette (`<alias>_mask`) that the
map paints white before the drawing. Overlays (damage, water, coast, signs)
have none.

**Signs** hang in the box `SIGN` names in the script, beside the left wall of
every shop and restaurant body, so one sign drawing fits every body.
