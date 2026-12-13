// ============================================================
// towers.h — 塔與皇冠系統（A 的模組）
// 每側 3 座塔：左公主塔、右公主塔、國王塔
// 摧毀公主塔 +1 皇冠；摧毀國王塔 = 3 皇冠（直接勝利）
// 公主塔倒下 → 啟用該側國王塔
// ============================================================
#ifndef TOWERS_H
#define TOWERS_H

#include <stdbool.h>

#define TOWERS_PER_SIDE 3

// 塔索引（每側固定順序）
typedef enum {
    TOWER_PRINCESS_L = 0,   // 左公主塔
    TOWER_PRINCESS_R,       // 右公主塔
    TOWER_KING              // 國王塔
} TowerIndex;

typedef struct {
    float hp;
    float maxHp;
    bool destroyed;
    bool activated;    // 國王塔：公主塔倒下後啟用
} Tower;

// 一側的所有塔 + 該側獲得的皇冠
typedef struct {
    Tower tower[TOWERS_PER_SIDE];
    int crowns;        // 此側摧毀對側塔所得皇冠（0~3）
} TowerSide;

// 初始化一側（公主塔/國王塔血量）
void tower_side_init(TowerSide *s, float princessHp, float kingHp);

// 對 enemy 的第 idx 塔造成 dmg 傷害；attacker 為攻擊方（獲得皇冠）。
// 回傳 true 表示「此塔剛被摧毀」。
// 自動處理：公主塔 +1 皇冠、公主塔倒下啟用國王塔、國王塔=3 皇冠。
bool tower_apply_damage(TowerSide *enemy, int idx, float dmg, TowerSide *attacker);

// 國王塔是否已被摧毀
bool tower_king_destroyed(const TowerSide *s);

#endif // TOWERS_H
