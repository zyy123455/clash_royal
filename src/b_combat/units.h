// ============================================================
// units.h — 小兵系統（B 的模組）
// 生成、移動（橋樑尋路）、索敵、攻擊、死亡
// ============================================================
#ifndef UNITS_H
#define UNITS_H

#include <stdbool.h>
#include "cards.h"

#define MAX_UNITS 64

// 索敵半徑（像素）：敵方小兵在此範圍內才會被主動鎖定，
// 否則小兵往最近的敵方塔推進。
#define AGGRO_RANGE (5.5f * TILE_PX)

// 追擊距離（像素）：已鎖定的目標超過此距離時解除鎖定，
// 小兵繼續往最近敵塔前進（重新索敵）。
#define CHASE_RANGE (12.0f * TILE_PX)

// 索敵鎖定優化（換目標遲滯）：
// RETARGET_INTERVAL —— 黏著性重索敵週期（秒）：目標仍有效時，
//   每隔此時間才評估是否換目標，避免每幀抖動。
// RETARGET_SWITCH_RATIO —— 換目標門檻：新目標距離 < 目前目標距離 × 此比例
//   才切換（滯後效應，防止在兩個距離相近的目標間反覆跳換）。
#define RETARGET_INTERVAL     0.25f
#define RETARGET_SWITCH_RATIO 0.7f

// 攻擊距離邊界滯後（像素）：目標距離 ≤ reach + 此值就持續攻擊不移動，
// 防止單位在攻擊邊緣進進退退。
#define ATTACK_HYSTERESIS (0.15f * TILE_PX)

// 小兵繪製/碰撞半徑（0.55 格）
#define UNIT_RADIUS (0.55f * TILE_PX)

// 部署延遲（皇室戰爭規則）：放卡後小兵需約 1 秒「部署時間」，
// 在此期間不能移動／攻擊／索敵（但可被攻擊）。多隻交錯生成（每隻 +0.1 秒）。
#define DEPLOY_DELAY   (1.0f)   // 基礎部署延遲（秒）
#define DEPLOY_STAGGER (0.1f)   // 多隻交錯生成間隔（秒）

// 開／關部署延遲（預設開）。headless 邏輯測試關掉，讓小兵立即行動。
void units_set_deploy_delay(bool enabled);

// 塔攻擊（11 級錦標賽標準）
#define TOWER_DAMAGE 109.0f                    // 公主塔／國王塔傷害相同
#define PRINCESS_TOWER_RANGE (7.5f * TILE_PX)  // 公主塔射程
#define PRINCESS_TOWER_CD   0.8f               // 公主塔攻擊間隔（秒）
#define KING_TOWER_RANGE    (7.0f * TILE_PX)   // 國王塔射程
#define KING_TOWER_CD       1.0f               // 國王塔攻擊間隔（秒）

// 陣營
typedef enum {
    TEAM_PLAYER = 0,   // 我方（下方）
    TEAM_ENEMY  = 1    // 敵方（上方）
} UnitTeam;

// 攻擊目標類型
typedef enum {
    TARGET_NONE = 0,
    TARGET_UNIT,        // 敵方小兵（targetIndex = units 索引）
    TARGET_TOWER        // 敵方塔（targetIndex = 塔索引 0~2）
} TargetType;

typedef struct {
    CardType card;          // 來源卡牌
    UnitTeam team;          // 陣營
    bool alive;             // 是否存活
    bool flying;            // 飛行
    bool buildingsOnly;     // 只打建築（巨人／飛斧騎士／氣球）
    bool targetsAir;        // 可對空
    bool isBuilding;        // 建築（加農砲／電塔）：固定不動、可被只打建築單位鎖定
    bool hidden;            // 隱藏（電塔）：敵人進入範圍前無法被選為目標

    float x, y;             // 位置（中心）
    float hp, maxHp;
    float damage;
    float attackRange;      // 攻擊距離（像素）
    float attackCooldown;   // 攻擊間隔（秒）
    float attackTimer;      // 攻擊冷卻計時
    float moveSpeed;        // 移動速度（像素/秒）
    float vx, vy;           // 目前速度向量（像素/秒）；AI 法術預判以 flight 秒外推位置
    float radius;           // 繪製半徑
    float splashRadius;     // M5a：攻擊濺射半徑（像素）；0 = 無濺射
    float stunTimer;        // M5a：眩暈剩餘秒數（>0 時無法移動/攻擊）
    float deployTimer;      // 部署延遲剩餘秒數（>0 時無法移動/攻擊/索敵）
    float deathBombDamage;  // 氣球：死亡時範圍傷害；0 = 無
    float deathBombRadius;  // 氣球：死亡爆裂半徑（像素）

    // 目標
    TargetType targetType;
    int targetIndex;        // TARGET_UNIT: 小兵索引；TARGET_TOWER: 塔索引
    float retargetTimer;    // 黏著性重索敵：距下次「換目標評估」的剩餘秒數
} Unit;

// 前向宣告（避免循環引用；game.h 才含完整定義）
struct GameState;

// 初始化小兵池（全部清空）
void units_init(Unit *units);

// 從卡牌生成 N 隻小兵到指定位置；回傳實際生成數量
int units_spawn(Unit *units, CardType card, UnitTeam team, float x, float y);

// 同 units_spawn，但強制使用指定數量（哥布林滾桶落地生成 3 隻哥布林用）
int units_spawn_ex(Unit *units, CardType card, UnitTeam team,
                   float x, float y, int count);

// 擊殺一個單位：標記死亡＋死亡音效＋觸發死亡爆裂（氣球，可連鎖）
void units_kill(Unit *u, Unit *units, struct GameState *g);

// 更新所有小兵（塔反擊、移動、索敵、攻擊、死亡）
// g 用於對塔造成傷害、取得塔狀態、判定勝負
void units_update(Unit *units, struct GameState *g, float dt);

#endif // UNITS_H