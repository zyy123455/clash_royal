// ============================================================
// game.h — 遊戲核心狀態（A 的模組）
// 圣水系統、計時器、出牌、遊戲流程
// ============================================================
#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include "cards.h"
#include "deck.h"
#include "towers.h"
#include "units.h"

// 圣水上限（共用）
#define ELIXIR_MAX 10.0f

// 塔血量（11 級錦標賽標準）
#define PRINCESS_TOWER_HP 3052.0f
#define KING_TOWER_HP     4824.0f

// 自己蓋的建築（加農砲／電塔）隨時間自動掉血速率（HP/秒）。
// 場上公主塔／國王塔不掉血；只有玩家部署的建築會融化。
#define BUILDING_DECAY_RATE  8.0f

// --- 遊戲階段 ---
typedef enum {
    PHASE_PLAYING,   // 進行中
    PHASE_WIN,       // 玩家獲勝
    PHASE_LOSE,      // 玩家落敗
    PHASE_DRAW       // 平手
} GamePhase;

// --- 結束原因（結束畫面顯示用）---
typedef enum {
    END_NONE = 0,
    END_KING_TOWER,  // 國王塔被拆（直接勝／敗）
    END_CROWNS,      // 時間到，皇冠多者勝
    END_TIEBREAKER,  // 加時平手→比最低血量塔（低者敗）
    END_DRAW         // 時間到，平手（Tiebreaker 也完全相同時）
} GameEndReason;

// --- M6c：攻擊 FX 事件（純視覺）---
// 資料流：units.c 攻擊時 push → game.c 每幀老化 → render.c 只讀取繪製。
// GameState 之外的模組不直接操作；重啟／初始化時清空。
#define FX_MAX 64

typedef enum {
    FX_MELEE = 0,    // 近戰揮擊（目標位置的弧光＋閃光）
    FX_PROJECTILE,   // 遠程攻擊（糖果球從攻擊者飛向目標）
    FX_TOWER_SHOT,   // 塔反擊（較大的糖果球）
    FX_EXPLOSION     // 爆炸（氣球死亡爆裂： expanding 圓環）
} FxKind;

typedef struct FxEvent {
    bool active;
    FxKind kind;
    float x0, y0;    // 發射位置（小兵／塔）
    float x1, y1;    // 命中位置（目標）
    float t;         // 已流逝秒數
    float life;      // 總壽命（秒）
    int team;        // 攻擊方（0=玩家 1=敵方；繪製用陣營色）
} FxEvent;

// --- 遊戲狀態 ---
typedef struct GameState {
    // 圣水
    float elixir;             // 目前圣水（0~10）— 玩家
    float enemyElixir;        // 敵方圣水（0~10）— AI 專用
    float elixirMultiplier;   // 目前圣水倍率（1 / 2 / 3）

    // 計時
    float timeLeft;           // 剩餘秒數
    bool overtime;            // 是否為加時賽（平手後 +2 分鐘）

    // 牌組
    Deck playerDeck;
    Deck enemyDeck;

    // 塔與皇冠
    TowerSide player;   // 我方（下方）
    TowerSide enemy;    // 敵方（上方）

    // 小兵池
    Unit units[MAX_UNITS];

    // 狀態
    GamePhase phase;
    int winnerSide;        // 0=玩家 1=電腦 -1=平手（僅結束時有效）
    GameEndReason endReason; // 結束原因（僅結束時有效）

    // M8b：統計（玩家出牌數；game_init 時清零）
    int playerCardsPlayed;

    // 敵方最近一次出牌（UI 回饋用）
    int   lastEnemyCard;   // CardType；CARD_COUNT = 尚無
    float lastEnemyX, lastEnemyY;
    float lastEnemyTimer;  // 剩餘顯示秒數

    // M6c：攻擊 FX 事件池（純視覺；render 只讀）
    FxEvent fx[FX_MAX];
} GameState;

// 初始化遊戲（預設牌組）
void game_init(GameState *g);

// M5a：以自選玩家牌組初始化；敵方牌組隨機（playerDeck 可為 NULL = 預設）
void game_init_with_deck(GameState *g, const CardType *playerDeck);

// 更新遊戲狀態（每幀呼叫，dt 為秒）
void game_update(GameState *g, float dt);

// 嘗試出牌（玩家）：回傳 true 成功、false 失敗（圣水不足/位置非法）
bool game_play_card(GameState *g, int handSlot, float x, float y);

// 嘗試出牌（指定側）：side 0=玩家、1=敵方（AI）
// 扣該側圣水、用該側牌組、生成該側小兵、法術打對側塔＋小兵
bool game_play_card_side(GameState *g, int side, int handSlot, float x, float y);

// 取得手牌卡牌（無效回傳 CARD_COUNT）
CardType game_get_hand_card(const GameState *g, int handSlot);

// 取得「下一張」將補進手牌的卡牌（預覽用）
CardType game_get_next_card(const GameState *g);

// 判斷座標是否可部署（己方半場；摧毀敵方公主塔後可擴大到該側敵方半場）
bool game_can_deploy(const GameState *g, float x, float y);

// 判斷指定側是否可部署（side 0=玩家、1=敵方；規則上下對稱）
bool game_can_deploy_side(const GameState *g, int side, float x, float y);

// 檢查並更新勝負狀態（國王塔被拆=直接勝；時間到比皇冠）。
// 若有結果會設定 phase / winnerSide。
void game_check_end(GameState *g);

// M6c：推入一個攻擊 FX 事件（自動找空位；已滿則覆寫剩餘時間最短的）
void fx_push(GameState *g, FxKind kind, int team,
             float x0, float y0, float x1, float y1, float life);

#endif // GAME_H
