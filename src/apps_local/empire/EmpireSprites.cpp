#include "EmpireSprites.h"

#include "EmpireArt.h"

namespace empire {
namespace {

// Generated at kSpriteSize (120) px.
#define EMPIRE_ART(name) icon_empire_##name##_120
#define EMPIRE_SPRITE(name) Sprite{&EMPIRE_ART(name), &EMPIRE_ART(name##_mask)}

constexpr const freeink::Icon* kShopSigns[kKinds] = {
    &EMPIRE_ART(sign_bakery),   &EMPIRE_ART(sign_cheese),  &EMPIRE_ART(sign_tailor),
    &EMPIRE_ART(sign_blacksmith), &EMPIRE_ART(sign_bookshop), &EMPIRE_ART(sign_toyshop),
    &EMPIRE_ART(sign_florist),  &EMPIRE_ART(sign_butcher),
};
constexpr const freeink::Icon* kRestaurantSigns[kKinds] = {
    &EMPIRE_ART(sign_cafe),     &EMPIRE_ART(sign_pancakes), &EMPIRE_ART(sign_creperie),
    &EMPIRE_ART(sign_pizzeria), &EMPIRE_ART(sign_fishchips), &EMPIRE_ART(sign_noodles),
    &EMPIRE_ART(sign_icecream), &EMPIRE_ART(sign_bistro),
};

}  // namespace

Sprite spriteFor(const Type t, const uint8_t kind) {
  switch (t) {
    case Type::Campfire:
      return EMPIRE_SPRITE(campfire);
    case Type::Hut:
      return EMPIRE_SPRITE(hut);
    case Type::House:
      return EMPIRE_SPRITE(house);
    case Type::Farm:
      return EMPIRE_SPRITE(farm);
    case Type::Market:
      return EMPIRE_SPRITE(market);
    // Two bodies each, alternating by kind, so a street of shops is not one
    // building repeated.
    case Type::Shop:
      return kind % 2 ? EMPIRE_SPRITE(shop_b) : EMPIRE_SPRITE(shop_a);
    case Type::Restaurant:
      return kind % 2 ? EMPIRE_SPRITE(restaurant_b) : EMPIRE_SPRITE(restaurant_a);
    case Type::Barracks:
      return EMPIRE_SPRITE(barracks);
    case Type::Library:
      return EMPIRE_SPRITE(library);
    case Type::Mine:
      return EMPIRE_SPRITE(mine);
    case Type::BusDepot:
      return EMPIRE_SPRITE(busdepot);
    case Type::Harbor:
      return EMPIRE_SPRITE(harbor);
    case Type::ShippingBoat:
      return kind % 2 ? EMPIRE_SPRITE(fishing_boat) : EMPIRE_SPRITE(cargo_ship);
    case Type::TrainStation:
      return EMPIRE_SPRITE(trainstation);
    case Type::Track:
      return Sprite{&trackArt(0), nullptr};
    case Type::University:
      return EMPIRE_SPRITE(university);
    case Type::Airport:
      return Sprite{&icon_empire_airport_240, &icon_empire_airport_mask_240, kSpriteSize, kSpriteSize};
    default:
      return EMPIRE_SPRITE(hut);
  }
}

const freeink::Icon& trackArt(const uint8_t shape) {
  static constexpr const freeink::Icon* kTracks[16] = {
      &EMPIRE_ART(track_00), &EMPIRE_ART(track_01), &EMPIRE_ART(track_02), &EMPIRE_ART(track_03),
      &EMPIRE_ART(track_04), &EMPIRE_ART(track_05), &EMPIRE_ART(track_06), &EMPIRE_ART(track_07),
      &EMPIRE_ART(track_08), &EMPIRE_ART(track_09), &EMPIRE_ART(track_10), &EMPIRE_ART(track_11),
      &EMPIRE_ART(track_12), &EMPIRE_ART(track_13), &EMPIRE_ART(track_14), &EMPIRE_ART(track_15),
  };
  return *kTracks[shape & 15];
}

Sprite trainSprite(const bool alongX) { return alongX ? EMPIRE_SPRITE(train_u) : EMPIRE_SPRITE(train_v); }

Sprite mooredBoat() { return EMPIRE_SPRITE(fishing_boat); }

const freeink::Icon* signFor(const Type t, const uint8_t kind) {
  if (kind >= kKinds) return nullptr;
  if (t == Type::Shop) return kShopSigns[kind];
  if (t == Type::Restaurant) return kRestaurantSigns[kind];
  return nullptr;
}

const freeink::Icon& damageArt() { return EMPIRE_ART(damage); }
const freeink::Icon& waterArt() { return EMPIRE_ART(water); }
const freeink::Icon& coastArt() { return EMPIRE_ART(coast); }
Sprite busSprite() { return EMPIRE_SPRITE(bus); }

#undef EMPIRE_SPRITE
#undef EMPIRE_ART

}  // namespace empire
