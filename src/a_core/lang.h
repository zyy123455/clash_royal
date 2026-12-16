// ============================================================
// lang.h — 語言模組（EN / ZH 中英切換）
// 提供：語系狀態、在地化字串、CJK 字型載入與繪製/量測工具。
// 注意：LoadFontEx 必須在 InitWindow() 之後呼叫（GL 內容需先初始化）。
// ============================================================
#ifndef LANG_H
#define LANG_H

#include <stdbool.h>
#include "raylib.h"

typedef enum { LANG_EN = 0, LANG_ZH = 1 } Lang;

// --- 語系狀態 ---
void lang_init(void);                 // 讀存檔後呼叫：依 lang 決定語系
void lang_set(Lang l);                // 切換語系（呼叫端負責存檔）
Lang lang_get(void);
bool lang_is_zh(void);
const char *lang_code(void);          // "EN" / "ZH"

// --- 在地化字串 ---
const char *lang_t(const char *en, const char *zh);

// --- 卡牌名稱／敘述在地化 ---
const char *lang_card_name(int cardId);
const char *lang_card_desc(int cardId);

// --- 難度／競技場名稱在地化 ---
const char *lang_difficulty_name(int diff);   // diff: 0=EASY 1=NORMAL 2=HARD
const char *lang_arena_name(int arena);       // 0=Candy Meadow 1=Frosting Glacier

// --- 成就名稱／說明在地化 ---
const char *lang_achievement_name(int i);
const char *lang_achievement_desc(int i);

// --- CJK 字型（僅在語系為 ZH 時載入） ---
// 呼叫端（main.c）在 lang_font_load() 前登記 UI 字串，確保所有字元都收進 glyph 清單。
void lang_collect_strings(const char **strings, int count);
bool lang_font_load(void);            // InitWindow 之後呼叫；成功回傳 true
void lang_font_unload(void);

// --- 繪製／量測工具：依語系自動選字型 ---
// 字型未載入或語系為 EN 時退回 raylib 預設字型（ASCII）。
void lang_draw_text(const char *text, int x, int y, int fontSize, Color tint);
void lang_draw_text_center(const char *text, int cx, int y, int fontSize, Color tint);
int  lang_measure_text(const char *text, int fontSize);

// --- 強制 CJK 字型繪製（語言切換按鈕等：EN 模式下也要畫「中文」二字）---
bool lang_font_ready(void);
void lang_draw_text_force(const char *text, int x, int y, int fontSize, Color tint);
int  lang_measure_text_force(const char *text, int fontSize);

#endif // LANG_H