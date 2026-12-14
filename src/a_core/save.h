// ============================================================
// save.h — 存檔／統計／成就（M8 系統模組）
//
// 職責：
//   1. 將玩家進度（牌組、難度、統計、成就）持久化到檔案
//   2. 提供成就定義表（名稱／說明）
//   3. 純資料層：不依賴GameState、不畫圖、不發音
//
// 資料流：main.c 啟動時 save_load() → 結算時更新統計／成就 →
//         結束或退出時 save_write()。
// ============================================================
#ifndef SAVE_H_INCLUDED
#define SAVE_H_INCLUDED

#include <stdbool.h>
#include "cards.h"
#include "ai.h"

// 成就數量
#define ACH_COUNT 10

// --- 存檔資料 ---
typedef struct {
    // 玩家偏好
    bool     deckValid;              // deck[] 是否為有效牌組
    CardType deck[DECK_SIZE];        // 上次使用的牌組
    int      difficulty;             // AIDifficulty
    int      arenaTheme;             // M5c：ArenaTheme（0=糖果草原 1=糖霜冰川）
    int      lang;                   // 語系（0=EN 1=ZH；CANDYRV3 起）

    // 統計
    int battles;                     // 總場次
    int wins, losses, draws;         // 勝／敗／平
    int crownsEarned;                // 累計獲得皇冠
    int cardsPlayed;                 // 累計出牌（玩家）
    int kingKills;                   // 累計拆國王塔
    int overtimeWins;                // 加時賽獲勝場次

    // 成就解鎖旗標
    bool ach[ACH_COUNT];
} SaveData;

// 設定存檔路徑（預設 %APPDATA%/CandyRoyale/save.dat）；測試可指向暫存檔
void save_set_path(const char *path);

// 取得目前存檔路徑
const char *save_get_path(void);

// 初始化為預設值（空進度）
void save_default(SaveData *d);

// 載入存檔；成功回傳 true，檔案缺失／損毀回傳 false（不修改 d 以外）
bool save_load(SaveData *d);

// 寫入存檔；成功回傳 true
bool save_write(const SaveData *d);

// --- 成就定義表 ---
int  achievement_count(void);
const char *achievement_name(int i);
const char *achievement_desc(int i);

// --- M8c：成就判定 ---
// 一場戰鬥的結果摘要（由 main.c 從 GameState 摘出；save 模組不依賴 GameState）
typedef struct {
    bool win;                // 玩家獲勝
    int  crownsThisBattle;   // 本場獲得皇冠數
    bool kingTowerKilled;    // 玩家摧毀敵方國王塔
    bool overtimeWin;        // 加時賽獲勝
    bool lostNoTower;        // 玩家未失去任何塔
} BattleResult;

// 檢查並解鎖成就；新解鎖的索引寫入 newly[]（容量 newCap），回傳新解鎖數量。
// 呼叫前應已更新 d 的統計欄位（battles/wins/...）。
int achievements_check(SaveData *d, const BattleResult *r, int *newly, int newCap);

#endif // SAVE_H_INCLUDED