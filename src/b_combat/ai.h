// ============================================================
// ai.h — 敵方 AI（B 的模組）
// 威脅偵測、法術評估、小兵部署（防守／進攻）
// M7：三級難度（Easy／Normal／Hard）
// ============================================================
#ifndef AI_H
#define AI_H

#include "game.h"

// --- M7：AI 難度 ---
typedef enum {
    AI_DIFF_EASY = 0,     // 反應慢、視野窄、少用法術、偶發-random 失誤
    AI_DIFF_NORMAL = 1,   // 基準（原行為）
    AI_DIFF_HARD = 2,     // 反應快、視野廣、法術積極、圣水 +15%
    AI_DIFF_COUNT = 3
} AIDifficulty;

// 初始化 AI 狀態（game_init 時呼叫；保留目前難度，重設計時器／種子）
// 預設每場用時間種子 → 隨機決策不重播；測試可先 ai_seed_fixed() 鎖定。
void ai_init(void);

// 測試用：鎖定固定種子（24680），讓 AI 決策可重現（需在 ai_init 前呼叫）
void ai_seed_fixed(void);

// 每幀更新 AI（內部倒計時決定何時行動）
void ai_update(GameState *g, float dt);

// M7：設定／查詢難度（game_init_with_deck 前呼叫；預設 NORMAL）
void ai_set_difficulty(AIDifficulty d);
AIDifficulty ai_get_difficulty(void);

// M7：敵方圣水回復倍率（game.c 計算 enemyElixir 時使用）
float ai_elixir_mult(void);

// M7：難度顯示名稱（"EASY" / "NORMAL" / "HARD"）
const char *ai_difficulty_name(AIDifficulty d);

#endif // AI_H
