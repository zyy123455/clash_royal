// ============================================================
// cards.c — 卡牌數值資料表（18 張卡池）
// 數值參考：皇室戰爭 11 級錦標賽標準
// 註：Arrows「122×3」採單次命中 122 傷／對塔 111（符合 CR 機制）
// ============================================================
#include "cards.h"
#include <stddef.h>

static const CardDef CARD_DEFS[CARD_COUNT] = {
    // type,               name,              elixir, category,       count, hp,    dmg,  range, cd,   speed, fly,  bldg, air,  hidden, radius, sdmg, stwr, airSp, spawnCard,        spawnN, splash, stun, bombD, bombR
    { CARD_SKELETONS,      "骷髏小兵",       1, CARD_TROOP,  3,   81,   81,  0.5f, 1.0f, 1.35f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_GOBLINS,        "哥布林",         2, CARD_TROOP,  4,  202,  120,  0.5f, 1.1f, 1.75f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_ZAP,            "電擊法術",             2, CARD_SPELL,  0,    0,    0,  0.0f, 0.0f, 0.00f, false, false, false, false, 2.5f, 192,   58,   true,  CARD_COUNT,       0,      0.0f, 0.5f, 0,    0.0f },
    { CARD_KNIGHT,         "騎士",          3, CARD_TROOP,  1, 1766,  202,  0.7f, 1.2f, 0.70f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_ARCHERS,        "弓箭手",         3, CARD_TROOP,  2,  304,  107,  5.0f, 0.9f, 0.80f, false, false, true,  false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_CANNON,         "加農砲",          3, CARD_BUILDING, 1, 824, 212,  5.5f, 1.1f, 0.00f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_ARROWS,         "箭雨",          3, CARD_SPELL,  0,    0,    0,  0.0f, 0.0f, 0.00f, false, false, false, false, 4.0f, 122,  111,   true,  CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_GOBLIN_BARREL,  "哥布林滾桶",   3, CARD_SPELL,  0,    0,    0,  0.0f, 0.0f, 0.00f, false, false, false, false, 1.5f,   0,    0,    false, CARD_GOBLINS,      3,      0.0f, 0.0f, 0,    0.0f },
    { CARD_TESLA,          "電磁砲",           4, CARD_BUILDING, 1, 1152, 220, 6.0f, 1.1f, 0.00f, false, false, true,  true,  0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_MUSKETEER,      "火槍手",       4, CARD_TROOP,  1,  720,  218,  6.0f, 0.9f, 0.80f, false, false, true,  false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_VALKYRIE,       "女武神",        4, CARD_TROOP,  1, 1908,  267,  0.7f, 1.5f, 1.00f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      2.0f, 0.0f, 0,    0.0f },
    { CARD_MINI_PEKKA,     "迷你皮卡",  4, CARD_TROOP,  1, 1361,  755,  0.5f, 1.8f, 1.35f, false, false, false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_HOG_RIDER,      "野豬騎士",       4, CARD_TROOP,  1, 1696,  318,  0.7f, 1.1f, 1.75f, false, true,  false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_FIREBALL,       "火球",        4, CARD_SPELL,  0,    0,    0,  0.0f, 0.0f, 0.00f, false, false, false, false, 2.5f, 689,  207,   false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_BABY_DRAGON,    "幼龍",     4, CARD_TROOP,  1, 1152,  160,  3.5f, 1.5f, 1.00f, true,  false, true,  false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      1.5f, 0.0f, 0,    0.0f },
    { CARD_GIANT,          "巨人",           5, CARD_TROOP,  1, 4091,  253,  0.7f, 1.5f, 0.50f, false, true,  false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
    { CARD_BALLOON,        "氣球",         5, CARD_TROOP,  1, 1680,  640,  0.7f, 3.0f, 1.00f, true,  true,  false, false, 0.0f,   0,    0,    false, CARD_COUNT,       0,      0.0f, 0.0f, 500,  2.5f },
    { CARD_ROCKET,         "火箭",          6, CARD_SPELL,  0,    0,    0,  0.0f, 0.0f, 0.00f, false, false, false, false, 2.0f, 1484, 371,   true,  CARD_COUNT,       0,      0.0f, 0.0f, 0,    0.0f },
};

const CardDef *card_get(CardType type)
{
    if (type < 0 || type >= CARD_COUNT) return NULL;
    return &CARD_DEFS[type];
}