// ============================================================
// 音訊模組 (Audio Module) - M4a
// 負責 SFX（音效）和 BGM（背景音樂）播放
// ============================================================
#ifndef AUDIO_H
#define AUDIO_H

#include "raylib.h"
#include <stdbool.h>

// --- 音效類型 ---
typedef enum {
    SFX_CARD_DEPLOY,      // 出牌
    SFX_UNIT_ATTACK,      // 單位攻擊
    SFX_UNIT_DEATH,       // 單位死亡
    SFX_TOWER_HIT,        // 塔被攻擊
    SFX_TOWER_DESTROY,    // 塔被摧毀
    SFX_FIREBALL,         // 火球法術
    SFX_ARROWS,           // 箭雨法術
    SFX_ZAP,              // M5a 電擊糖
    SFX_UI_CLICK,         // UI 點擊
    SFX_WIN,              // 勝利
    SFX_LOSE,             // 失敗
    SFX_COUNT             // 音效數量（必須最後）
} SoundType;

// --- 模組初始化/關閉 ---
void audio_init(void);
void audio_shutdown(void);

// --- 音效播放 ---
void audio_play_sfx(SoundType type);
void audio_set_sfx_volume(float volume);   // 0.0 ~ 1.0
float audio_get_sfx_volume(void);

// --- 背景音樂 ---
void audio_play_bgm(const char* filename);
void audio_stop_bgm(void);
void audio_set_bgm_volume(float volume);   // 0.0 ~ 1.0
float audio_get_bgm_volume(void);
bool audio_is_bgm_playing(void);

// --- 每幀更新（必須在遊戲循環中呼叫）---
void audio_update(void);

#endif // AUDIO_H