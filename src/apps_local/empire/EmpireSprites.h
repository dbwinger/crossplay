#pragma once

// Which drawing (and silhouette) stands for which building. The drawings are
// generated into EmpireArt.h, which only EmpireSprites.cpp includes: its
// arrays are file-static, and a second includer would carry a second copy.
//
// Every sprite shares one 96x96 canvas whose (48,64) sits on a tile's top
// vertex (assets_local/empire/README.md).

#include <Icon.h>

#include <cstdint>

#include "EmpireRules.h"

namespace empire {

// A tile's width on the panel. The drawings are generated at one and a half
// times it (SIZE in tools_local/empire/gen_empire_art.sh).
constexpr int kTileW = 80;
constexpr int kSpriteSize = kTileW * 3 / 2;
constexpr int kSpriteAnchorX = kSpriteSize / 2;
constexpr int kSpriteAnchorY = kSpriteSize * 2 / 3;

struct Sprite {
  const freeink::Icon* art = nullptr;
  const freeink::Icon* mask = nullptr;  // painted white first; nullptr for overlays
  // Where on the canvas the tile's top vertex goes. The airport's canvas is
  // twice the size, its 2x2 block's top vertex at the middle.
  int anchorX = kSpriteAnchorX;
  int anchorY = kSpriteAnchorY;
};

Sprite spriteFor(Type t, uint8_t kind);
// The sign a shop or restaurant of `kind` hangs out; nullptr for anything else.
const freeink::Icon* signFor(Type t, uint8_t kind);
const freeink::Icon& damageArt();
const freeink::Icon& waterArt();
const freeink::Icon& coastArt();
Sprite busSprite();
// A track tile's rails for trackShape()'s mask.
const freeink::Icon& trackArt(uint8_t shape);
// A train standing on a track tile, lengthwise along x (`alongX`) or y.
Sprite trainSprite(bool alongX);
// The boat moored beside a harbor.
Sprite mooredBoat();

}  // namespace empire
