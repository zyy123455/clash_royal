// ============================================================
// cards.c — 卡牌數值資料表（18 張卡池）
// 數值參考：皇室戰爭 11 級錦標賽標準
// 註：Arrows「122×3」採單次命中 122 傷／對塔 111（符合 CR 機制）
// ============================================================
#include "cards.h"
#include <stddef.h>

static const CardDef CARD_DEFS[CARD_COUNT] = {
    // type,               name,              elixir, category,       count, hp,    dmg,  range, cd,   speed, fly,  bldg, air,  hidden, radius, sdmg, stwr, airSp, spawnCard,        spawnN, splash, stun, bombD, bombR
    { CARD_SKELETONS,      "Skeletons",       1, CARD_TROOP,  3,   81,   81,  0.5f, 1.0f, 1.35f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_GOBLINS,        "Goblins",         2, CARD_TROOP,  4,  202,  120,  0.5f, 1.1f, 1.75f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_ZAP,            "Zap",             2, CARD_SPELL,  0,    0,    0,  0.0f, 0.0f, 0.00f, false, false, false, false, 2.5f, 192,   58,   true,  CARD_COUNT,       0,      0.0f, 0.5f, 0,    0.0f },
    { CARD_KNIGHT,         "Knight",          3, CARD_TROOP,  1, 1766,  202,  0.7f, 1.2f, 0.70f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_ARCHERS,        "Archers",         3, CARD_TROOP,  2,  304,  107,  5.0f, 0.9f, 0.80f, false, false, true,  false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_CANNON,         "Cannon",          3, CARD_BUILDING, 1, 824, 212,  5.5f, 1.1f, 0.00f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_ARROWS,         "Arrows",          3, CARD_SPELL,  0,    0,    0,  0.0f, 0.0f, 0.00f, false, false, false, false, 4.0f, 122,  111,   true,  CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_GOBLIN_BARREL,  "Goblin Barrel",   3, CARD_SPELL,  0,    0,    0,  0.0f, 0.0f, 0.00f, false, false, false, false, 1.5f,   0,    0,    false, CARD_GOBLINS,      3,      0.0f, 0.0f, 0,    0.0f },
    { CARD_TESLA,          "Tesla",           4, CARD_BUILDING, 1, 1152, 220, 6.0f, 1.1f, 0.00f, false, false, true,  true,  0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_MUSKETEER,      "Musketeer",       4, CARD_TROOP,  1,  720,  218,  6.0f, 0.9f, 0.80f, false, false, true,  false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_VALKYRIE,       "Valkyrie",        4, CARD_TROOP,  1, 1908,  267,  0.7f, 1.5f, 1.00f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      2.0f, 0.0f, 0,    0.0f },
    { CARD_MINI_PEKKA,     "Mini P.E.K.K.A",  4, CARD_TROOP,  1, 1361,  755,  0.5f, 1.8f, 1.35f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_HOG_RIDER,      "Hog Rider",       4, CARD_TROOP,  1, 1696,  318,  0.7f, 1.1f, 1.75f, false, true,  false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_FIREBALL,       "Fireball",        4, CARD_SPELL,  0,    0,    0,  0.0f, 0.0f, 0.00f, false, false, false, false, 2.5f, 689,  207,   false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_BABY_DRAGON,    "Baby Dragon",     4, CARD_TROOP,  1, 1152,  160,  3.5f, 1.5f, 1.00f, true,  false, true,  false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      1.5f, 0.0f, 0,    0.0f },
    { CARD_GIANT,          "Giant",           5, CARD_TROOP,  1, 4091,  253,  0.7f, 1.5f, 0.50f, false, true,  false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_BALLOON,        "Balloon",         5, CARD_TROOP,  1, 1680,  640,  0.7f, 3.0f, 1.00f, true,  true,  false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 500,  2.5f },
    { CARD_ROCKET,         "Rocket",          6, CARD_SPELL,  0,    0,    0,  0.0f, 0.0f, 0.00f, false, false, false, false, 2.0f, 1484, 371,   true,  CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
};

const CardDef *card_get(CardType type)
{
    if (type < 0 || type >= CARD_COUNT) return NULL;
    return &CARD_DEFS[type];
}