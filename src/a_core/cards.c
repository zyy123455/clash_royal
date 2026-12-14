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

// --- 卡牌描述（選牌畫面資訊面板用）---
static const char *CARD_DESCS[CARD_COUNT] = {
    [CARD_SKELETONS]    = "Three cheap skeletons that swarm anything. A perfect distraction for big tanks.",
    [CARD_GOBLINS]      = "Four fast goblins with deadly daggers. High damage, but fragile.",
    [CARD_ZAP]          = "Instantly zaps a small area, damaging and stunning everything for 0.5 seconds.",
    [CARD_KNIGHT]       = "A sturdy melee fighter. A reliable, no-nonsense defensive pick.",
    [CARD_ARCHERS]      = "Two sharpshooters with long range that can hit both ground and air.",
    [CARD_CANNON]       = "A fixed defense building that shoots ground troops. Draws enemy fire.",
    [CARD_ARROWS]       = "A wide volley that shreds every enemy in a large area. Great against swarms.",
    [CARD_GOBLIN_BARREL]= "Throws three goblins anywhere on the arena. Surprise pressure from above!",
    [CARD_TESLA]        = "A hidden defense building that hits air and ground. Reveals only when enemies come close.",
    [CARD_MUSKETEER]    = "A long-range sharpshooter. Hits air and ground with deadly precision.",
    [CARD_VALKYRIE]     = "A tough warrior whose axe spins to hit everything around her.",
    [CARD_MINI_PEKKA]   = "A lone warrior with devastating single hits. Shreds tanks and fighters alike.",
    [CARD_HOG_RIDER]    = "Leaps over the river and only attacks buildings. Fast, relentless pressure.",
    [CARD_FIREBALL]     = "A huge fireball that blasts a medium area. Heavy damage to grouped troops.",
    [CARD_BABY_DRAGON]  = "A flying dragon that breathes splash fire. Hits both air and ground.",
    [CARD_GIANT]        = "A massive wall of health that only attacks buildings. Lead the charge.",
    [CARD_BALLOON]      = "A flying bomb that only attacks buildings. Explodes on death for area damage.",
    [CARD_ROCKET]       = "The hardest-hitting spell in the game. Slow, huge damage, hits air.",
};

const char *card_desc(CardType type)
{
    if (type < 0 || type >= CARD_COUNT) return "";
    return CARD_DESCS[type];
}

// 法術飛行時間：Zap 立即；火球／箭雨／火箭／滾桶各有擲出→落地的延遲。
// 數值偏長，讓玩家有足夠時間看到法術飛入並反應（可再依手感調整）。
float card_spell_flight(CardType type)
{
    switch (type) {
        case CARD_FIREBALL:      return 0.9f;
        case CARD_ARROWS:        return 1.0f;
        case CARD_ROCKET:        return 1.4f;
        case CARD_GOBLIN_BARREL: return 1.4f;
        default:                 return 0.0f;   // Zap 等＝立即生效
    }
}