// ============================================================
// cards.h — 卡牌定義（A 的模組）
// 卡牌數值資料表（18 張卡池，選 8 張組牌組）
// 數值參考：皇室戰爭 11 級錦標賽標準
// ============================================================
#ifndef CARDS_H
#define CARDS_H

#include <stdbool.h>
#include <stddef.h>

// 數值單位換算：range / radius 以「格」為單位，1 格 = TILE_PX 像素
// （M2a 法術範圍、M2b 小兵攻擊距離共用此尺度）
// 16px/格：讓 18×32 格的真實皇室戰爭戰場能完整塞進 1280×720 視窗
#define TILE_PX 16.0f

typedef enum {
    CARD_SKELETONS = 0,    // 骷髏兵（1 費，3 隻）
    CARD_GOBLINS,          // 哥布林（2 費，4 隻）
    CARD_ZAP,              // 電擊（2 費，法術＋眩暈）
    CARD_KNIGHT,           // 騎士（3 費）
    CARD_ARCHERS,          // 弓箭手（3 費，2 隻，可對空）
    CARD_CANNON,           // 加農砲（3 費，建築，僅地面）
    CARD_ARROWS,           // 箭雨（3 費，法術，可對空）
    CARD_GOBLIN_BARREL,    // 哥布林滾桶（3 費，法術，落地生成 3 隻哥布林）
    CARD_TESLA,            // 電塔（4 費，建築，隱藏，對空）
    CARD_MUSKETEER,        // 火槍手（4 費，可對空）
    CARD_VALKYRIE,         // 女武神（4 費，360° 濺射）
    CARD_MINI_PEKKA,       // 迷你皮卡（4 費，高傷近戰）
    CARD_HOG_RIDER,        // 飛斧騎士（4 費，只打建築）
    CARD_FIREBALL,         // 火球（4 費，法術）
    CARD_BABY_DRAGON,      // 幼龍（4 費，飛行濺射，可對空）
    CARD_GIANT,            // 巨人（5 費，只打建築）
    CARD_BALLOON,          // 氣球（5 費，只打建築，死亡爆裂）
    CARD_ROCKET,           // 火箭（6 費，法術，可對空）
    CARD_COUNT
} CardType;

typedef enum {
    CARD_TROOP,     // 小兵卡：生成單位
    CARD_SPELL,     // 法術卡：範圍效果
    CARD_BUILDING   // 建築卡：固定不動的防禦建築
} CardCategory;

typedef struct {
    CardType type;
    const char *name;
    int elixir;
    CardCategory category;

    // --- 小兵／建築數值 (category == CARD_TROOP / CARD_BUILDING) ---
    int count;              // 生成幾隻
    int hp;
    int damage;
    float attackRange;      // 攻擊距離 (像素)
    float attackCooldown;   // 攻擊間隔 (秒)
    float moveSpeed;        // 移動速度 (像素/秒)；0 = 固定建築
    bool flying;            // 是否飛行
    bool buildingsOnly;     // 只打建築（巨人／飛斧騎士／氣球）
    bool targetsAir;        // 可對空
    bool hidden;            // 隱藏（電塔：敵人進入範圍前無法被選為目標）

    // --- 法術數值 (category == CARD_SPELL) ---
    float spellRadius;      // 範圍半徑 (像素)
    int spellDamage;
    int spellDamageTower;   // 對塔傷害（0 = 與 spellDamage 相同）
    bool spellAffectsAir;

    // --- 法術：落地生成小兵（哥布林滾桶）---
    CardType spawnCard;     // 落地生成的卡牌；CARD_COUNT = 不生成
    int spawnCount;         // 生成數量

    // --- M5a：濺射／眩暈 ---
    float splashRadius;     // 小兵：攻擊目標周圍濺射半徑 (格)；0 = 無濺射
    float stunDuration;     // 法術：命中後眩暈秒數；0 = 無眩暈

    // --- 氣球：死亡爆裂（簡化版，死亡時範圍傷害）---
    int deathBombDamage;    // 死亡時範圍傷害；0 = 無
    float deathBombRadius;  // 死亡爆裂半徑 (格)
} CardDef;

// 取得卡牌定義（唯讀）
const CardDef *card_get(CardType type);

// 取得卡牌描述文字（唯讀）
const char *card_desc(CardType type);

// 法術飛行時間（秒）：0 = 立即生效（Zap）；
// 其他法術擲出後需等飛行時間落地才造成傷害／生成小兵。
// 視覺層（render.c）用相同時間同步飛行動畫，確保「看到落地＝傷害生效」。
float card_spell_flight(CardType type);

#endif // CARDS_H