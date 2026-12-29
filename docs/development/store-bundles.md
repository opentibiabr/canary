# Store bundles

The Bundles category sells six packages for 1,500 Tibia Coins each. A bundle
unlocks the full outfit (both addons, both sexes) and the mount, and delivers its
decorations as decoration kits to the Store inbox of the buyer.

| Offer | Bundle | Outfit (male/female) | Mount (server ID / client look) | Decorations |
| --- | --- | --- | --- | --- |
| 70010 | Rotten Blood | Darklight Evoker 1675/1676 | Darkfire Devourer 216/1677 | Mask of the Defiler 44030 |
| 70011 | Sweet Honey | Beekeeper 1776/1777 | Bumblebee 231/1778 | Candy Chest 48574, Beehive 48576 |
| 70012 | Field Surgeon | Field Surgeon 1814/1815 | Pallbearer 237/1813 | Sickbed parts 50213/50214 |
| 70013 | Martial Artist | Martial Artist 1837/1838 | Satin Moth 238/1836 | Wooden Dummy 50435 |
| 70014 | Shadow Vengeance | Bat Knight 1874/1875 | Battle Werewolf 239/1873 | Effigy of Winged Vengeance 51706 |
| 70015 | Burning Ash | Phoenix Evoker 1920/1921 | Flame Bear 240/1919 | Barebone Grill 52867 |

The catalog is `data/modules/scripts/gamestore/catalog/bundles.lua`. The purchase
code is `data/libs/gamestore/bundles.lua`.

## Client versions

The bundles were released over several client versions. The newest looks and items
are from client 15.20, so the purchase requires client 15.20 or newer.

The package contents use the product list of the `StoreOffers` packet:

- `u16` product count;
- for each product, a `string` name and a `u8` display type;
- display type 1 (mount): `u16` look;
- display type 2 (outfit): `u16` look and four `u8` colours;
- display type 3 (item): `u16` item ID.

The reader of the 15.25 client and the reader of the 15.32 client use this same
layout. OTClient reads a fixed layout without the outfit colours, so the server
sends it an empty list. OTClient still shows and sells the bundles.

## Purchase

1. The server checks the client version, the components, the ownership, the coins,
   the Store inbox space and the capacity.
2. It creates every decoration kit and unlocks the outfit and the mount.
3. It charges the coins once.

If any step fails, the server removes the new kits and restores the exact outfits,
addons and mount that the character had before.

A character that owns the full outfit and the mount cannot buy the bundle, and a
bundle can be bought only once for each character. A character that owns only one
of them can buy it for the full price.

`Player:hasOutfit(lookType, addon, true)` and `Player:hasMount(mountId, true)` read
the real ownership. Without the last argument, characters with access and other
rules can change the result.

## Images

This repository does not include the Store images. The client downloads them from
`coinImagesURL` in `config.lua`. Put each PNG file in the `64` folder of that
address, with the name used in the `icons` field of the offer.

The bundles need these files: `Bundle_Rotten_Blood_1525.png`,
`Bundle_Sweet_Honey_1525.png`, `Bundle_Field_Surgeon_1525.png`,
`Bundle_Martial_Artist_1525.png`, `Bundle_Shadow_Vengeance_1525.png` and
`Bundle_Burning_Ash_1525.png`. The category uses `Category_Bundles.png`. Without a
file, the offer works but has no preview image.

## Tests

- `tests/lua/test_store_bundles.lua`: purchase, ownership, failures and packet.
- `tests/unit/players/cosmetic_ownership_test.cpp`: outfit and mount ownership.

The server must be restarted after an update that adds outfits, mounts or items.
