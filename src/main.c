// ============================================================
// 皇室戰爭 (Clash Royale) - C + raylib
// M1: 核心循環 —— 圣水、出牌、計時器、牌組循環
// ============================================================
#include "raylib.h"
#include <stdlib.h>   // M5a: rand()（ RANDOM 按鈕）
#include <string.h>   // M7: strcmp()（--selftest 參數解析）
#include "game.h"
#include "cards.h"
#include "arena.h"
#include "render.h"
#include "audio.h"
#include "ai.h"       // M7: AI 難度
#include "save.h"     // M8: 存檔／統計／成就
#include "lang.h"     // M9: 中英切換

// M8：全域存檔資料（啟動載入、結算更新、退出寫回）
static SaveData g_save;

// --- 手牌列（加大版：112×126，水平居中）---
#define HAND_Y        584
#define HAND_X        395
#define CARD_W        112
#define CARD_H        126
#define CARD_GAP      14

// --- 圣水條（加大版：42×500）---
#define ELIXIR_X      48
#define ELIXIR_Y      70
#define ELIXIR_W      42
#define ELIXIR_H      500

// --- 出牌特效（部署回饋）---
#define MAX_EFFECTS   8
typedef struct {
    float x, y;        // 部署位置
    float timer;       // 剩餘時間
    float duration;    // 總時長
    char name[24];     // 卡牌名稱
    bool active;
} DeployEffect;

// 繪製皇冠計數：改用 render 模組（M3d）

// M5a：應用層狀態（牌組選擇 → 戰鬥）
typedef enum {
    APP_DECK_SELECT,
    APP_PLAYING
} AppState;

// --- M5a：牌組選擇畫面版面（M5b：17 張卡 → 3 列）---
#define DS_COLS       7
#define DS_CARD_W     112
#define DS_CARD_H     110     // 110 + 18px 名稱區 = 128 < 列距 130，避免名稱壓到上一列
#define DS_GAP        14
#define DS_ROW_Y      180     // 第一列頂部
#define DS_ROW_PITCH  130     // 列距

// --- M7：難度選擇列（卡牌網格下方、RANDOM/START 上方）---
#define DS_DIFF_W     160
#define DS_DIFF_H     32
#define DS_DIFF_GAP   20
#define DS_DIFF_Y     558
#define DS_DIFF_N     AI_DIFF_COUNT

// --- M5c：場景主題選擇列（與難度列同列、難度群組右側）---
#define DS_ARENA_W    150
#define DS_ARENA_H    32
#define DS_ARENA_GAP  12
#define DS_ARENA_Y    558
#define DS_ARENA_N    ARENA_THEME_COUNT
#define DS_GROUP_GAP  44    // 難度群組與場景群組之間的間距

// M5c：整列（難度群組＋間距＋場景群組）置中 → 回傳最左 x
static int ds_row_x0(int screenW)
{
    int diffW  = DS_DIFF_N  * DS_DIFF_W  + (DS_DIFF_N  - 1) * DS_DIFF_GAP;
    int arenaW = DS_ARENA_N * DS_ARENA_W + (DS_ARENA_N - 1) * DS_ARENA_GAP;
    return (screenW - (diffW + DS_GROUP_GAP + arenaW)) / 2;
}

// 難度按鈕矩形（i = 0..2）
static Rectangle ds_diff_rect(int i, int screenW)
{
    int x0 = ds_row_x0(screenW);
    return (Rectangle){
        (float)(x0 + i * (DS_DIFF_W + DS_DIFF_GAP)),
        (float)DS_DIFF_Y, (float)DS_DIFF_W, (float)DS_DIFF_H
    };
}

// M5c：場景主題按鈕矩形（i = 0..1，難度群組右側）
static Rectangle ds_arena_rect(int i, int screenW)
{
    int diffW = DS_DIFF_N * DS_DIFF_W + (DS_DIFF_N - 1) * DS_DIFF_GAP;
    int x0 = ds_row_x0(screenW) + diffW + DS_GROUP_GAP;
    return (Rectangle){
        (float)(x0 + i * (DS_ARENA_W + DS_ARENA_GAP)),
        (float)DS_ARENA_Y, (float)DS_ARENA_W, (float)DS_ARENA_H
    };
}

// 牌組選擇：第 i 張卡的矩形（7 欄網格，置中）
static Rectangle ds_card_rect(int i, int screenW)
{
    int col = i % DS_COLS, row = i / DS_COLS;
    int gridW = DS_COLS * DS_CARD_W + (DS_COLS - 1) * DS_GAP;
    int x0 = (screenW - gridW) / 2;
    return (Rectangle){
        (float)(x0 + col * (DS_CARD_W + DS_GAP)),
        (float)(DS_ROW_Y + row * DS_ROW_PITCH),
        (float)DS_CARD_W, (float)DS_CARD_H
    };
}

// --- 選牌畫面：滑移資訊面板（卡牌描述＋數值）---

// 自動換行繪製文字，回傳佔用的像素高度（行數×行高）
static int ds_wrap_text(const char *text, float x, float y, float maxW,
                        int fontSize, Color col, int lineH)
{
    int lines = 0;
    char line[512];
    int lineLen = 0;
    const char *p = text;

    if (lang_is_zh()) {
        // 中文：逐字元（UTF-8）換行
        while (*p) {
            unsigned char c = (unsigned char)*p;
            int n = ((c >> 5) == 0x6) ? 2 : ((c >> 4) == 0xE) ? 3
                  : ((c >> 3) == 0x1E) ? 4 : 1;
            if (n > 4 || p[n] == '\0') n = (p[n] == '\0') ? (int)strlen(p) : n;
            char ch[8];
            for (int i = 0; i < n; i++) ch[i] = p[i];
            ch[n] = '\0';
            p += n;

            if (lineLen > 0 &&
                lang_measure_text(line, fontSize) + lang_measure_text(ch, fontSize) > maxW) {
                lang_draw_text(line, (int)x, (int)y, fontSize, col);
                y += lineH; lines++;
                lineLen = 0; line[0] = '\0';
            }
            memcpy(line + lineLen, ch, (size_t)n);
            lineLen += n;
            line[lineLen] = '\0';
        }
        if (lineLen > 0) {
            lang_draw_text(line, (int)x, (int)y, fontSize, col);
            lines++;
        }
        return lines * lineH;
    }

    // 英文：以單詞為單位換行
    char word[64];
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        int wl = 0;
        while (*p && *p != ' ' && wl < (int)sizeof(word) - 1) word[wl++] = *p++;
        word[wl] = '\0';

        if (lineLen > 0 &&
            lang_measure_text(line, fontSize) + lang_measure_text(" ", fontSize) +
            lang_measure_text(word, fontSize) > maxW) {
            lang_draw_text(line, (int)x, (int)y, fontSize, col);
            y += lineH; lines++;
            lineLen = 0; line[0] = '\0';
        }
        if (lineLen > 0) { strcat(line, " "); lineLen++; }
        strcat(line, word); lineLen += wl;
    }
    if (lineLen > 0) {
        lang_draw_text(line, (int)x, (int)y, fontSize, col);
        lines++;
    }
    return lines * lineH;
}

// 數值列：左邊標籤、右邊數值
static void ds_stat_row(int x, int w, int y, const char *label, const char *value,
                        Color labelCol, Color valueCol)
{
    int fs = lang_is_zh() ? 15 : 13;   // 中文小字放大以提升可讀性
    lang_draw_text(label, x, y, fs, labelCol);
    int vw = lang_measure_text(value, fs);
    lang_draw_text(value, x + w - vw, y, fs, valueCol);
}

// 數值列（資訊面板與全螢幕詳情共用）：回傳畫完後的 y
static int ds_draw_stats(const CardDef *def, int lx, int lw, int ty)
{
    Color labelCol = (Color){ 190, 160, 130, 255 };
    Color valueCol = (Color){ 255, 245, 225, 255 };
    const int pitch = lang_is_zh() ? 19 : 17;
    char buf[64] = { 0 };

    if (def->category == CARD_SPELL) {
        TextFormat(buf, sizeof buf, lang_t("%.1f tiles", "%.1f 格"), def->spellRadius);
        ds_stat_row(lx, lw, ty, lang_t("Radius", "範圍"), buf, labelCol, valueCol); ty += pitch;
        ds_stat_row(lx, lw, ty, lang_t("Damage", "傷害"), TextFormat("%d", def->spellDamage), labelCol, valueCol); ty += pitch;
        if (def->spellDamageTower != def->spellDamage) {
            ds_stat_row(lx, lw, ty, lang_t("vs Towers", "對塔"), TextFormat("%d", def->spellDamageTower), labelCol, valueCol); ty += pitch;
        }
        ds_stat_row(lx, lw, ty, lang_t("Hits Air", "對空"),
                    def->spellAffectsAir ? lang_t("Yes", "是") : lang_t("No", "否"), labelCol, valueCol);
        ty += pitch;
        if (def->stunDuration > 0) {
            TextFormat(buf, sizeof buf, "%.1f s", def->stunDuration);
            ds_stat_row(lx, lw, ty, lang_t("Stun", "眩暈"), buf, labelCol, valueCol); ty += pitch;
        }
        if (def->spawnCard != CARD_COUNT) {
            TextFormat(buf, sizeof buf, "%s %s", TextFormat("%d", def->spawnCount),
                       lang_card_name(def->spawnCard));
            ds_stat_row(lx, lw, ty, lang_t("Spawns", "生成"), buf, labelCol, valueCol); ty += pitch;
        }
    } else {
        if (def->count > 1) {
            TextFormat(buf, sizeof buf, "x%d", def->count);
            ds_stat_row(lx, lw, ty, lang_t("Units", "數量"), buf, labelCol, valueCol); ty += pitch;
        }
        ds_stat_row(lx, lw, ty, lang_t("HP", "生命"), TextFormat("%d", def->hp), labelCol, valueCol); ty += pitch;
        ds_stat_row(lx, lw, ty, lang_t("Damage", "傷害"), TextFormat("%d", def->damage), labelCol, valueCol); ty += pitch;
        TextFormat(buf, sizeof buf, lang_t("%.1f tiles", "%.1f 格"), def->attackRange);
        ds_stat_row(lx, lw, ty, lang_t("Range", "距離"), buf, labelCol, valueCol); ty += pitch;
        if (def->moveSpeed > 0) {
            TextFormat(buf, sizeof buf, lang_t("%.2f tiles/s", "%.2f 格/秒"), def->moveSpeed);
            ds_stat_row(lx, lw, ty, lang_t("Speed", "速度"), buf, labelCol, valueCol); ty += pitch;
        } else {
            ds_stat_row(lx, lw, ty, lang_t("Speed", "速度"), lang_t("Fixed", "固定"), labelCol, valueCol); ty += pitch;
        }
        TextFormat(buf, sizeof buf, "%.1f s", def->attackCooldown);
        ds_stat_row(lx, lw, ty, lang_t("Attack", "攻速"), buf, labelCol, valueCol); ty += pitch;
    }
    return ty;
}

// 特性列（非法術卡；以「、」或 ", " 串接）：回傳畫完後的 y
static int ds_draw_traits(const CardDef *def, int lx, int lw, int ty)
{
    if (def->category == CARD_SPELL) return ty;
    const char *sep = lang_is_zh() ? "、" : ", ";
    char traits[128] = "";
    if (def->flying)              strcat(traits, lang_t("Flying", "飛行"));
    if (def->targetsAir)          { if (traits[0]) strcat(traits, sep); strcat(traits, lang_t("Hits air", "對空")); }
    if (def->buildingsOnly)       { if (traits[0]) strcat(traits, sep); strcat(traits, lang_t("Buildings only", "僅建築")); }
    if (def->hidden)              { if (traits[0]) strcat(traits, sep); strcat(traits, lang_t("Hidden", "隱形")); }
    if (def->splashRadius > 0)    { if (traits[0]) strcat(traits, sep); strcat(traits, lang_t("Splash", "濺射")); }
    if (def->deathBombDamage > 0) { if (traits[0]) strcat(traits, sep); strcat(traits, lang_t("Death bomb", "死亡爆炸")); }
    if (!traits[0]) return ty;
    int fs = lang_is_zh() ? 14 : 12;
    return ty + ds_wrap_text(traits, lx, ty, lw, fs,
                             (Color){ 255, 245, 225, 255 }, fs + 3);
}

// 面板本體：cardIdx < 0 時顯示提示文字
static void ds_draw_info_panel(int cardIdx)
{
    const int px = 1082, py = 180, pw = 192, ph = 372;

    DrawRectangle(px, py, pw, ph, (Color){ 62, 40, 26, 245 });
    DrawRectangleLinesEx((Rectangle){ (float)px, (float)py, (float)pw, (float)ph },
                         3, (Color){ 255, 200, 60, 255 });

    if (cardIdx < 0 || cardIdx >= CARD_COUNT) {
        const char *t1 = lang_t("Hover over a card", "滑鼠移過卡牌");
        const char *t2 = lang_t("to see details", "查看詳情");
        lang_draw_text_center(t1, px + pw / 2, py + 160, 15,
                 (Color){ 200, 170, 140, 255 });
        lang_draw_text_center(t2, px + pw / 2, py + 182, 15,
                 (Color){ 200, 170, 140, 255 });
        return;
    }

    const CardDef *def = card_get((CardType)cardIdx);
    if (!def) return;

    // 小卡預覽（卡名由 render_draw_card 畫在卡片上方）
    float cw = 84;
    render_draw_card(px + (pw - cw) / 2, py + 26, cw, cw,
                     (CardType)cardIdx, def->elixir, true, false);

    int ty = py + 124;

    // 類別＋聖水費用
    const char *cat = def->category == CARD_TROOP ? lang_t("TROOP", "部隊")
                    : def->category == CARD_SPELL ? lang_t("SPELL", "法術")
                                                  : lang_t("BUILDING", "建築");
    const char *meta = TextFormat("%s  |  %s", cat,
                        TextFormat(lang_t("%d elixir", "%d 聖水"), def->elixir));
    lang_draw_text_center(meta, px + pw / 2, ty, lang_is_zh() ? 16 : 14,
             (Color){ 255, 210, 120, 255 });
    ty += 24;

    // 描述（自動換行）
    ty += ds_wrap_text(lang_card_desc((CardType)cardIdx), px + 12, ty, pw - 24,
                       lang_is_zh() ? 15 : 13,
                       (Color){ 235, 215, 190, 255 }, lang_is_zh() ? 19 : 16);
    ty += 8;

    int lx = px + 12, lw = pw - 24;
    ty = ds_draw_stats(def, lx, lw, ty);
    ds_draw_traits(def, lx, lw, ty);
}

// --- 全螢幕卡牌詳情（卡牌左上角「i」按鈕開啟）---
static Rectangle ds_detail_add_rect(int screenW)
{
    return (Rectangle){ (float)(screenW / 2 - 235), 636, 220, 46 };
}
static Rectangle ds_detail_close_rect(int screenW)
{
    return (Rectangle){ (float)(screenW / 2 + 15), 636, 160, 46 };
}

static void ds_draw_detail(int cardIdx, bool picked, int screenW)
{
    const CardDef *def = card_get((CardType)cardIdx);
    if (!def) return;
    int screenH = GetScreenHeight();

    // 全螢幕半透明背景
    DrawRectangle(0, 0, screenW, screenH, (Color){ 18, 10, 6, 246 });

    // 大卡
    float cw = 180;
    float cx = screenW / 2.0f - cw / 2, cy = 52;
    render_draw_card(cx, cy, cw, cw, (CardType)cardIdx, def->elixir, true, picked);

    int ty = (int)(cy + cw) + 12;

    // 卡名
    lang_draw_text_center(lang_card_name(cardIdx), screenW / 2, ty, 28,
                          (Color){ 255, 235, 190, 255 });
    ty += 40;

    // 類別＋聖水費用
    const char *cat = def->category == CARD_TROOP ? lang_t("TROOP", "部隊")
                    : def->category == CARD_SPELL ? lang_t("SPELL", "法術")
                                                  : lang_t("BUILDING", "建築");
    const char *meta = TextFormat("%s  |  %s", cat,
                        TextFormat(lang_t("%d elixir", "%d 聖水"), def->elixir));
    lang_draw_text_center(meta, screenW / 2, ty, 16, (Color){ 255, 210, 120, 255 });
    ty += 28;

    // 描述（置中盒、寬 620）
    const int dw = 620;
    ty += ds_wrap_text(lang_card_desc(cardIdx), screenW / 2.0f - dw / 2, ty, dw,
                       lang_is_zh() ? 17 : 15,
                       (Color){ 235, 215, 190, 255 }, lang_is_zh() ? 24 : 21);
    ty += 12;

    // 數值（左欄）＋特性（右欄）
    int statsY = ty;
    ds_draw_stats(def, screenW / 2 - 320, 300, statsY);
    ds_draw_traits(def, screenW / 2 + 20, 300, statsY);

    // 加入牌組／移除按鈕
    Rectangle ar = ds_detail_add_rect(screenW);
    bool aHover = CheckCollisionPointRec(GetMousePosition(), ar);
    DrawRectangleRec(ar, picked
        ? (aHover ? (Color){ 255, 170, 120, 255 } : (Color){ 245, 140, 90, 255 })
        : (aHover ? (Color){ 130, 215, 130, 255 } : (Color){ 95, 185, 95, 255 }));
    DrawRectangleLinesEx(ar, 3, (Color){ 255, 205, 90, 255 });
    const char *at = picked ? lang_t("Remove", "移除") : lang_t("Add to deck", "加入牌組");
    lang_draw_text_center(at, (int)(ar.x + ar.width / 2), (int)ar.y + 12, 19, RAYWHITE);

    // 關閉按鈕
    Rectangle cr = ds_detail_close_rect(screenW);
    bool cHover = CheckCollisionPointRec(GetMousePosition(), cr);
    DrawRectangleRec(cr, cHover ? (Color){ 120, 100, 85, 255 }
                                : (Color){ 95, 75, 60, 255 });
    DrawRectangleLinesEx(cr, 3, (Color){ 255, 205, 90, 255 });
    const char *ct = lang_t("Close", "關閉");
    lang_draw_text_center(ct, (int)(cr.x + cr.width / 2), (int)cr.y + 12, 19, RAYWHITE);
}

// RANDOM 按鈕：隨機填滿 8 張
static void ds_fill_random(bool *picked, int *count)
{
    int idx[CARD_COUNT];
    for (int i = 0; i < CARD_COUNT; i++) idx[i] = i;
    for (int i = CARD_COUNT - 1; i > 0; i--) {   // Fisher-Yates
        int j = rand() % (i + 1);
        int t = idx[i]; idx[i] = idx[j]; idx[j] = t;
    }
    for (int i = 0; i < CARD_COUNT; i++) picked[i] = false;
    for (int i = 0; i < DECK_SIZE; i++) picked[idx[i]] = true;
    *count = DECK_SIZE;
}

// M8b：記錄本次使用的牌組、難度與場景
static void remember_deck(const CardType *chosen, AIDifficulty diff, ArenaTheme theme)
{
    g_save.deckValid = true;
    for (int i = 0; i < DECK_SIZE; i++) g_save.deck[i] = chosen[i];
    g_save.difficulty = (int)diff;
    g_save.arenaTheme = (int)theme;
    save_write(&g_save);
}

// M8c：新解鎖成就通知（結算畫面顯示；計時歸零後消失）
static int   g_newAch[ACH_COUNT];
static int   g_newAchCount = 0;
static float g_newAchTimer = 0.0f;

// M8b：記錄一場戰鬥結果（統計）並寫回存檔
static void record_battle_result(const GameState *g)
{
    g_save.battles++;
    if (g->phase == PHASE_WIN)  g_save.wins++;
    if (g->phase == PHASE_LOSE) g_save.losses++;
    if (g->phase == PHASE_DRAW) g_save.draws++;
    g_save.crownsEarned += g->player.crowns;
    g_save.cardsPlayed  += g->playerCardsPlayed;
    if (g->winnerSide == 0 && g->enemy.tower[TOWER_KING].destroyed)
        g_save.kingKills++;
    if (g->phase == PHASE_WIN && g->overtime)
        g_save.overtimeWins++;

    // M8c：成就判定
    BattleResult r;
    r.win              = (g->phase == PHASE_WIN);
    r.crownsThisBattle = g->player.crowns;
    r.kingTowerKilled  = (g->winnerSide == 0 && g->enemy.tower[TOWER_KING].destroyed);
    r.overtimeWin      = (g->phase == PHASE_WIN && g->overtime);
    r.lostNoTower      = !g->player.tower[TOWER_PRINCESS_L].destroyed
                      && !g->player.tower[TOWER_PRINCESS_R].destroyed
                      && !g->player.tower[TOWER_KING].destroyed;
    g_newAchCount = achievements_check(&g_save, &r, g_newAch, ACH_COUNT);
    g_newAchTimer = (g_newAchCount > 0) ? 6.0f : 0.0f;

    save_write(&g_save);
}

int main(int argc, char *argv[])
{
    const int screenWidth = 1280;
    const int screenHeight = 720;

    // M7：--selftest 自動驗證模式（無頭環境截圖用）
    bool selftest = false;
    for (int i = 1; i < argc; i++)
        if (strcmp(argv[i], "--selftest") == 0) selftest = true;
    float stTimer = 0.0f;
    int stStage = 0;
    int stFrames = 0;   // M8: 幀計數（首幀初始化耗時長，截圖前需確認已繪製足夠幀）

    SetConfigFlags(FLAG_MSAA_4X_HINT);   // 4x 多重取樣抗鋸齒：圓形與線條邊緣更平滑（必須在 InitWindow 前設定）
    InitWindow(screenWidth, screenHeight, "Candy Royale");
    SetTargetFPS(60);

    // M4a: 初始化音訊系統
    audio_init();

    // M8b: 載入存檔（失敗則用預設值）
    if (!save_load(&g_save)) save_default(&g_save);

    // M9: 語系（存檔還原；ZH 需先登記 UI 字串再載入 CJK 字型）
    lang_set(g_save.lang == 1 ? LANG_ZH : LANG_EN);
    {
        static const char *uiZh[] = {
            "選擇你的牌組",
            "從 %d 張卡牌選 8 張，點擊切換",
            "生涯：%d 場  %d勝 - %d負 - %d平  |  成就 %d/%d",
            "已選：%d / %d",
            "隨機", "開始戰鬥", "選滿 8 張後按 ENTER 開始",
            "滑鼠移過卡牌", "查看詳情",
            "部隊", "法術", "建築", "聖水",
            "範圍", "傷害", "對塔", "對空", "是", "否", "眩暈", "生成",
            "數量", "生命", "距離", "速度", "固定", "攻速", "格", "格/秒",
            "飛行", "僅建築", "隱形", "濺射", "死亡爆炸",
            "中文", "加入牌組", "移除", "關閉",
            "敵方上一張",
            "加時賽", "x%d 聖水", "下一張",
            "選一張卡牌，再點擊部署；", "法術可丟到任何位置",
            "平手！", "你贏了！", "你輸了！",
            "皇冠  你 %d - %d 敵方",
            "摧毀敵方國王塔！", "你的國王塔被摧毀！",
            "時間到－皇冠領先。", "時間到－平手。",
            "生涯：%d 場 | %d勝 - %d負 - %d平 | %d 皇冠 | 成就 %d/%d",
            "成就解鎖！", "重新開始  (R)", "%d 聖水",
        };
        lang_collect_strings(uiZh, (int)(sizeof(uiZh) / sizeof(uiZh[0])));
        // 字型一律載入：EN 模式的「中文」切換按鈕也要靠它繪製
        lang_font_load();
    }

    // M4c: 播放背景音樂
    audio_play_bgm("assets/audio/bgm.wav");

    GameState game;
    game_init(&game);

    int selectedSlot = -1;
    DeployEffect effects[MAX_EFFECTS] = {0};
    GamePhase prevPhase = PHASE_PLAYING;   // M3e：偵測結束瞬間（生成彩帶）
    float winConfettiTimer = 0.0f;         // M3e：勝利畫面持續彩帶計時
    bool paused = false;                   // 對戰暫停（ESC／空白鍵切換）

    // M5a：牌組選擇狀態
    AppState appState = APP_DECK_SELECT;
    bool deckPicked[CARD_COUNT] = { false };
    int deckPickedCount = 0;
    int detailCard = -1;              // 全螢幕卡牌詳情（-1＝關閉）
    AIDifficulty aiDiff = AI_DIFF_NORMAL;   // M7：AI 難度（重啟後保留）
    ArenaTheme arenaTheme = ARENA_THEME_CANDY;   // M5c：場景主題（重啟後保留）

    // M8b：還原上次使用的牌組與難度（存檔有效時）
    if (g_save.deckValid) {
        bool seen[CARD_COUNT] = { false };
        int cnt = 0;
        for (int i = 0; i < DECK_SIZE; i++) {
            CardType c = (CardType)g_save.deck[i];
            if (c >= 0 && c < CARD_COUNT && !seen[c]) {
                seen[c] = true;
                deckPicked[c] = true;
                cnt++;
            }
        }
        deckPickedCount = cnt;
        if (g_save.difficulty >= 0 && g_save.difficulty < AI_DIFF_COUNT)
            aiDiff = (AIDifficulty)g_save.difficulty;
        if (g_save.arenaTheme >= 0 && g_save.arenaTheme < ARENA_THEME_COUNT)
            arenaTheme = (ArenaTheme)g_save.arenaTheme;
    }

    while (!WindowShouldClose())
    {
        float dt = GetFrameTime();
        audio_update();  // M4a: 更新音訊串流

        // M4c: 音量快捷鍵（兩個畫面共用）
        if (IsKeyPressed(KEY_M)) {
            // 靜音/取消靜音（記住調整前的音量）
            static bool muted = false;
            static float savedSfx = 0.7f, savedBgm = 0.5f;
            muted = !muted;
            if (muted) {
                savedSfx = audio_get_sfx_volume();
                savedBgm = audio_get_bgm_volume();
                audio_set_sfx_volume(0.0f);
                audio_set_bgm_volume(0.0f);
            } else {
                audio_set_sfx_volume(savedSfx);
                audio_set_bgm_volume(savedBgm);
            }
        }
        if (IsKeyPressed(KEY_LEFT_BRACKET)) {
            // [ 降低 SFX 音量
            float v = audio_get_sfx_volume() - 0.1f;
            audio_set_sfx_volume(v < 0.0f ? 0.0f : v);
        }
        if (IsKeyPressed(KEY_RIGHT_BRACKET)) {
            // ] 提高 SFX 音量
            float v = audio_get_sfx_volume() + 0.1f;
            audio_set_sfx_volume(v > 1.0f ? 1.0f : v);
        }
        if (IsKeyPressed(KEY_F12)) {
            // M7：F12 內部截圖（程式內直接存檔，不依賴桌面擷取）
            TakeScreenshot("candy_shot.png");
        }

        // --- M7：--selftest 狀態機（自動截圖驗證難度 UI／戰鬥）---
        if (selftest) {
            stTimer += dt;
            stFrames++;
            switch (stStage) {
                case 0:  // 牌組選擇畫面（NORMAL 預設高亮）
                    // M8：需累積足夠幀數（首幀初始化耗時長，雙緩衝後緩衝區需至少完整繪製一次）
                    if (stTimer >= 1.0f && stFrames >= 10) { TakeScreenshot("m7_a_deck.png"); stStage = 1; }
                    break;
                case 1:  // 模擬點擊 HARD 按鈕＋切換冰川場景（M5c）
                    if (stTimer >= 1.5f) {
                        aiDiff = AI_DIFF_HARD;
                        arenaTheme = ARENA_THEME_FROST;
                        stStage = 2;
                    }
                    break;
                case 2:  // HARD 高亮的牌組選擇畫面
                    if (stTimer >= 2.0f) { TakeScreenshot("m7_b_hard.png"); stStage = 3; }
                    break;
                case 3: {  // 隨機填牌組 → 開始戰鬥
                    if (stTimer >= 2.5f) {
                        ds_fill_random(deckPicked, &deckPickedCount);
                        CardType chosen[DECK_SIZE];
                        int n = 0;
                        for (int i = 0; i < CARD_COUNT; i++)
                            if (deckPicked[i]) chosen[n++] = (CardType)i;
                        ai_set_difficulty(aiDiff);
                        game_init_with_deck(&game, chosen);
                        remember_deck(chosen, aiDiff, arenaTheme);   // M8b＋M5c
                        selectedSlot = -1;
                        paused = false;
                        for (int i = 0; i < MAX_EFFECTS; i++) effects[i].active = false;
                        render_clear_particles();
                        appState = APP_PLAYING;
                        stStage = 4;
                    }
                    break;
                }
                case 4:  // 戰鬥畫面（HARD 難度＋M5c 冰川場景已生效）
                    if (stTimer >= 5.0f) { TakeScreenshot("m5c_battle_frost.png"); stStage = 5; }
                    break;
                case 5:  // M8：直接摧毀敵方國王塔 → 觸發勝利結算
                    if (stTimer >= 6.0f) {
                        tower_apply_damage(&game.enemy, TOWER_KING, 999999.0f, &game.player);
                        stStage = 6;
                    }
                    break;
                case 6:  // M8：結算畫面截圖（生涯統計列＋成就解鎖橫幅）
                    if (stTimer >= 7.5f) { TakeScreenshot("m8_a_end.png"); stStage = 7; }
                    break;
                case 7:
                    if (stTimer >= 8.0f) { save_write(&g_save); CloseWindow(); return 0; }
                    break;
            }
        }

        // --- M5a：牌組選擇畫面（獨立輸入／繪製分支）---
        if (appState == APP_DECK_SELECT)
        {
            Vector2 dsm = GetMousePosition();
            bool startRequested = false;

            if (detailCard >= 0)
            {
                // 詳情覆層：只處理覆層輸入（ESC／加入移除／關閉／點外面關閉）
                if (IsKeyPressed(KEY_ESCAPE)) {
                    detailCard = -1;
                } else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    if (CheckCollisionPointRec(dsm, ds_detail_add_rect(screenWidth))) {
                        if (deckPicked[detailCard]) {
                            deckPicked[detailCard] = false;
                            deckPickedCount--;
                        } else if (deckPickedCount < DECK_SIZE) {
                            deckPicked[detailCard] = true;
                            deckPickedCount++;
                        }
                        audio_play_sfx(SFX_UI_CLICK);
                    } else {
                        detailCard = -1;   // 關閉按鈕或點外面 → 關閉
                        audio_play_sfx(SFX_UI_CLICK);
                    }
                }
            }
            else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            {
                // 0) 語言切換按鈕（右上角）
                Rectangle lb = { (float)(screenWidth - 104), 24, 84, 36 };
                if (CheckCollisionPointRec(dsm, lb)) {
                    lang_set(lang_is_zh() ? LANG_EN : LANG_ZH);
                    g_save.lang = lang_is_zh() ? 1 : 0;
                    save_write(&g_save);
                    audio_play_sfx(SFX_UI_CLICK);
                } else {
                    // 0b) 每張卡左上角「i」詳情按鈕
                    bool openedDetail = false;
                    for (int i = 0; i < CARD_COUNT; i++) {
                        Rectangle r = ds_card_rect(i, screenWidth);
                        if (CheckCollisionPointCircle(dsm,
                                (Vector2){ r.x + 16, r.y + 16 }, 14)) {
                            detailCard = i;
                            openedDetail = true;
                            audio_play_sfx(SFX_UI_CLICK);
                            break;
                        }
                    }

                    // 1) 點卡牌 → 選取／取消（上限 8 張）
                    if (!openedDetail) {
                        for (int i = 0; i < CARD_COUNT; i++)
                        {
                            if (CheckCollisionPointRec(dsm, ds_card_rect(i, screenWidth)))
                            {
                                if (deckPicked[i]) {
                                    deckPicked[i] = false;
                                    deckPickedCount--;
                                    audio_play_sfx(SFX_UI_CLICK);
                                } else if (deckPickedCount < DECK_SIZE) {
                                    deckPicked[i] = true;
                                    deckPickedCount++;
                                    audio_play_sfx(SFX_UI_CLICK);
                                }
                                break;
                            }
                        }
                    }
                }

                // 2) RANDOM 按鈕 → 隨機填滿 8 張
                Rectangle rb = { (float)(screenWidth / 2 - 250), 600.0f, 210, 54 };
                if (CheckCollisionPointRec(dsm, rb)) {
                    ds_fill_random(deckPicked, &deckPickedCount);
                    audio_play_sfx(SFX_UI_CLICK);
                }

                // 2b) M7：難度按鈕 → 切換 AI 難度
                for (int i = 0; i < DS_DIFF_N; i++) {
                    if (CheckCollisionPointRec(dsm, ds_diff_rect(i, screenWidth))) {
                        aiDiff = (AIDifficulty)i;
                        audio_play_sfx(SFX_UI_CLICK);
                        break;
                    }
                }

                // 2c) M5c：場景主題按鈕 → 切換戰場外觀
                for (int i = 0; i < DS_ARENA_N; i++) {
                    if (CheckCollisionPointRec(dsm, ds_arena_rect(i, screenWidth))) {
                        arenaTheme = (ArenaTheme)i;
                        audio_play_sfx(SFX_UI_CLICK);
                        break;
                    }
                }

                // 3) START 按鈕（恰好 8 張時才有效）
                Rectangle sb = { (float)(screenWidth / 2 + 40), 600.0f, 210, 54 };
                if (deckPickedCount == DECK_SIZE && CheckCollisionPointRec(dsm, sb))
                    startRequested = true;
            }

            // Enter 開始
            if (IsKeyPressed(KEY_ENTER) && deckPickedCount == DECK_SIZE)
                startRequested = true;

            // 滑移卡牌偵測 → 右側資訊面板顯示描述與數值
            int hoverCard = -1;
            for (int i = 0; i < CARD_COUNT; i++) {
                if (CheckCollisionPointRec(dsm, ds_card_rect(i, screenWidth))) {
                    hoverCard = i;
                    break;
                }
            }

            if (startRequested)
            {
                CardType chosen[DECK_SIZE];
                int n = 0;
                for (int i = 0; i < CARD_COUNT; i++)
                    if (deckPicked[i]) chosen[n++] = (CardType)i;

                ai_set_difficulty(aiDiff);   // M7：先定難度，game_init 內 ai_init 即套用
                game_init_with_deck(&game, chosen);
                remember_deck(chosen, aiDiff, arenaTheme);   // M8b＋M5c：記住牌組、難度與場景
                selectedSlot = -1;
                paused = false;
                for (int i = 0; i < MAX_EFFECTS; i++) effects[i].active = false;
                render_clear_particles();
                appState = APP_PLAYING;
                audio_play_sfx(SFX_UI_CLICK);
            }

            // --- 繪製 ---
            BeginDrawing();
                ClearBackground((Color){ 255, 245, 226, 255 });   // 奶油色背景

                // 標題
                const char *title = lang_t("CHOOSE YOUR DECK", "選擇你的牌組");
                lang_draw_text_center(title, screenWidth / 2, 52, 44,
                                      (Color){ 80, 45, 25, 255 });
                const char *sub = TextFormat(lang_t("Pick 8 of %d cards - click to toggle",
                                                    "從 %d 張卡牌選 8 張，點擊切換"), CARD_COUNT);
                lang_draw_text_center(sub, screenWidth / 2, 114, 18, GRAY);

                // M8d：生涯統計列（標題與卡牌網格之間）
                int dsAch = 0;
                for (int i = 0; i < ACH_COUNT; i++) if (g_save.ach[i]) dsAch++;
                const char *dsStats = TextFormat(
                    lang_t("Career: %d battles  %dW - %dL - %dD  |  Achievements %d/%d",
                           "生涯：%d 場  %d勝 - %d負 - %d平  |  成就 %d/%d"),
                    g_save.battles, g_save.wins, g_save.losses, g_save.draws, dsAch, ACH_COUNT);
                lang_draw_text_center(dsStats, screenWidth / 2, 146, 14,
                                      (Color){ 140, 100, 65, 255 });

                // 語言切換按鈕（右上角）
                Rectangle lb = { (float)(screenWidth - 104), 24, 84, 36 };
                bool lHover = CheckCollisionPointRec(dsm, lb);
                DrawRectangleRec(lb, lHover ? (Color){ 255, 235, 200, 255 }
                                            : (Color){ 245, 225, 190, 255 });
                DrawRectangleLinesEx(lb, 2, (Color){ 170, 130, 90, 255 });
                if (lang_is_zh()) {
                    lang_draw_text_center("EN", (int)(lb.x + lb.width / 2),
                                          (int)lb.y + 8, 18, (Color){ 110, 75, 45, 255 });
                } else if (lang_font_ready()) {
                    const char *lt = "中文";
                    int lw2 = lang_measure_text_force(lt, 18);
                    lang_draw_text_force(lt, (int)(lb.x + (lb.width - lw2) / 2),
                                         (int)lb.y + 6, 18, (Color){ 110, 75, 45, 255 });
                }

                // 卡牌網格（17 張：7 + 7 + 3）
                for (int i = 0; i < CARD_COUNT; i++)
                {
                    Rectangle r = ds_card_rect(i, screenWidth);
                    const CardDef *def = card_get((CardType)i);
                    render_draw_card(r.x, r.y, r.width, r.height,
                                     (CardType)i, def ? def->elixir : 0,
                                     true, deckPicked[i]);

                    // 已選：右上角綠色打勾徽章
                    if (deckPicked[i]) {
                        float bx = r.x + r.width - 16, by = r.y + 16;
                        DrawCircle((int)bx, (int)by, 12, (Color){ 80, 180, 80, 255 });
                        DrawLineEx((Vector2){ bx - 5, by }, (Vector2){ bx - 1, by + 5 }, 3, RAYWHITE);
                        DrawLineEx((Vector2){ bx - 1, by + 5 }, (Vector2){ bx + 6, by - 5 }, 3, RAYWHITE);
                    }

                    // 左上角「i」詳情按鈕（開啟全螢幕詳情）
                    float ix = r.x + 16, iy = r.y + 16;
                    bool iHover = CheckCollisionPointCircle(dsm,
                                        (Vector2){ ix, iy }, 14);
                    DrawCircle((int)ix, (int)iy, 12,
                               iHover ? (Color){ 255, 215, 120, 255 }
                                      : (Color){ 70, 50, 35, 220 });
                    DrawCircleLines((int)ix, (int)iy, 12, (Color){ 255, 205, 90, 255 });
                    DrawText("i", (int)ix - 3, (int)iy - 9, 20, RAYWHITE);
                }

                // 右側資訊面板：滑到哪張卡就顯示哪張的描述與數值
                ds_draw_info_panel(hoverCard);

                // M7：難度選擇列（EASY / NORMAL / HARD）
                for (int i = 0; i < DS_DIFF_N; i++) {
                    Rectangle db = ds_diff_rect(i, screenWidth);
                    bool sel = (i == (int)aiDiff);
                    bool dHover = CheckCollisionPointRec(dsm, db);
                    Color dbg = sel ? (Color){ 95, 185, 95, 255 }
                                    : dHover ? (Color){ 255, 235, 200, 255 }
                                             : (Color){ 245, 225, 190, 255 };
                    DrawRectangleRec(db, dbg);
                    DrawRectangleLinesEx(db, sel ? 3 : 2,
                                         sel ? (Color){ 255, 205, 90, 255 }
                                             : (Color){ 170, 130, 90, 255 });
                    const char *dn = lang_difficulty_name(i);
                    lang_draw_text_center(dn, (int)(db.x + db.width / 2),
                                          (int)db.y + 6, 18,
                                          sel ? RAYWHITE : (Color){ 110, 75, 45, 255 });
                }

                // M5c：場景主題選擇列（Candy Meadow / Frosting Glacier）
                for (int i = 0; i < DS_ARENA_N; i++) {
                    Rectangle ab = ds_arena_rect(i, screenWidth);
                    bool sel = (i == (int)arenaTheme);
                    bool aHover = CheckCollisionPointRec(dsm, ab);
                    Color abg = sel ? (Color){ 95, 185, 95, 255 }
                                    : aHover ? (Color){ 255, 235, 200, 255 }
                                             : (Color){ 245, 225, 190, 255 };
                    DrawRectangleRec(ab, abg);
                    DrawRectangleLinesEx(ab, sel ? 3 : 2,
                                         sel ? (Color){ 255, 205, 90, 255 }
                                             : (Color){ 170, 130, 90, 255 });
                    const char *an = lang_arena_name(i);
                    lang_draw_text_center(an, (int)(ab.x + ab.width / 2),
                                          (int)ab.y + 8, 15,
                                          sel ? RAYWHITE : (Color){ 110, 75, 45, 255 });
                }

                // 選取計數（難度列右側、場景列之外）
                const char *cnt = TextFormat(lang_t("Selected: %d / %d", "已選：%d / %d"),
                                             deckPickedCount, DECK_SIZE);
                lang_draw_text(cnt, 1100, 564, 18,
                               deckPickedCount == DECK_SIZE ? (Color){ 80, 160, 80, 255 }
                                                            : (Color){ 140, 95, 60, 255 });

                // RANDOM 按鈕
                Rectangle rb = { (float)(screenWidth / 2 - 250), 600.0f, 210, 54 };
                bool rHover = CheckCollisionPointRec(dsm, rb);
                DrawRectangleRec(rb, rHover ? (Color){ 255, 170, 120, 255 }
                                            : (Color){ 245, 140, 90, 255 });
                DrawRectangleLinesEx(rb, 3, (Color){ 255, 205, 90, 255 });
                const char *rt = lang_t("RANDOM", "隨機");
                lang_draw_text_center(rt, (int)(rb.x + rb.width / 2),
                                      (int)rb.y + 14, 20, RAYWHITE);

                // START 按鈕（未滿 8 張時灰顯）
                Rectangle sb = { (float)(screenWidth / 2 + 40), 600.0f, 210, 54 };
                bool ready = (deckPickedCount == DECK_SIZE);
                bool sHover = ready && CheckCollisionPointRec(dsm, sb);
                DrawRectangleRec(sb, !ready ? (Color){ 180, 160, 140, 255 }
                                  : sHover ? (Color){ 130, 215, 130, 255 }
                                           : (Color){ 95, 185, 95, 255 });
                DrawRectangleLinesEx(sb, 3, (Color){ 255, 205, 90, 255 });
                const char *st = lang_t("START BATTLE", "開始戰鬥");
                lang_draw_text_center(st, (int)(sb.x + sb.width / 2),
                                      (int)sb.y + 14, 20, RAYWHITE);

                const char *hint = lang_t("Press ENTER to start once 8 cards are picked",
                                         "選滿 8 張後按 ENTER 開始");
                lang_draw_text_center(hint, screenWidth / 2, 668, 14, GRAY);

                // 全螢幕卡牌詳情覆層
                if (detailCard >= 0)
                    ds_draw_detail(detailCard, deckPicked[detailCard], screenWidth);
            EndDrawing();
            continue;
        }

        // --- 更新（暫停時凍結所有計時／邏輯）---
        if (!paused)
        {
        float prevEnemyTimer = game.lastEnemyTimer;
        game_update(&game, dt);
        render_update_particles(dt);

        // M8c：成就通知倒計時
        if (g_newAchTimer > 0) g_newAchTimer -= dt;

        // 敵方剛出牌 → 生成對應特效（紅色火花／法術爆炸）
        if (game.lastEnemyTimer > prevEnemyTimer && game.lastEnemyCard != CARD_COUNT) {
            const CardDef *ed = card_get(game.lastEnemyCard);
            if (ed && ed->category == CARD_SPELL) {
                if (game.lastEnemyCard == CARD_FIREBALL)
                    render_spawn_fireball(game.lastEnemyX, game.lastEnemyY, ed->spellRadius);
                else if (game.lastEnemyCard == CARD_ROCKET)
                    render_launch_rocket(
                        E_KING_X + TOWER_W / 2.0f,
                        E_KING_Y + TOWER_H / 2.0f,
                        game.lastEnemyX, game.lastEnemyY, ed->spellRadius);
                else if (game.lastEnemyCard == CARD_ZAP)
                    render_spawn_zap(game.lastEnemyX, game.lastEnemyY, ed->spellRadius);
                else if (game.lastEnemyCard == CARD_GOBLIN_BARREL)
                    render_spawn_deploy(game.lastEnemyX, game.lastEnemyY,
                                        (Color){ 120, 200, 90, 255 });
                else
                    render_spawn_arrows(game.lastEnemyX, game.lastEnemyY, ed->spellRadius);
            } else {
                render_spawn_deploy(game.lastEnemyX, game.lastEnemyY,
                                    (Color){ 255, 80, 80, 255 });
            }
        }

        // M3e：遊戲結束瞬間 → 勝利彩帶（只生成一次）
        if (prevPhase == PHASE_PLAYING && game.phase != PHASE_PLAYING) {
            record_battle_result(&game);   // M8b：統計＋存檔
            if (game.phase == PHASE_WIN) {
                render_spawn_confetti(screenWidth / 2, 100, 70);
                winConfettiTimer = 1.2f;   // 之後每 1.2s 補一批
            }
        }
        prevPhase = game.phase;

        // M3e：勝利畫面持續灑彩帶
        if (game.phase == PHASE_WIN) {
            winConfettiTimer -= dt;
            if (winConfettiTimer <= 0) {
                render_spawn_confetti(screenWidth / 2, 100, 45);
                winConfettiTimer = 1.2f;
            }
        }

        // 更新特效計時
        for (int i = 0; i < MAX_EFFECTS; i++)
        {
            if (effects[i].active)
            {
                effects[i].timer -= dt;
                if (effects[i].timer <= 0) effects[i].active = false;
            }
        }
        }   // end if (!paused)

        // --- 輸入：選牌 + 出牌（遊戲結束後鎖定；暫停時鎖定）---
        if (!paused && game.phase == PHASE_PLAYING && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        {
            Vector2 mouse = GetMousePosition();

            // 1) 點手牌 → 選取/取消
            bool clickedHand = false;
            for (int i = 0; i < HAND_SIZE; i++)
            {
                int cx = HAND_X + i * (CARD_W + CARD_GAP);
                Rectangle cardRect = { (float)cx, (float)HAND_Y, CARD_W, CARD_H };
                if (CheckCollisionPointRec(mouse, cardRect))
                {
                    selectedSlot = (selectedSlot == i) ? -1 : i;
                    clickedHand = true;
                    audio_play_sfx(SFX_UI_CLICK);  // M4b: 選牌音效
                    break;
                }
            }

            // 2) 點可部署區 → 打出選取的牌
            //    法術可丟全場；小兵限自己半場（可擴大）
            if (!clickedHand && selectedSlot >= 0)
            {
                CardType c = game_get_hand_card(&game, selectedSlot);
                const CardDef *def = card_get(c);

                bool canPlace = false;
                if (def && def->category == CARD_SPELL)
                    canPlace = arena_in_bounds(mouse.x, mouse.y);
                else
                    canPlace = game_can_deploy(&game, mouse.x, mouse.y);

                if (canPlace && game_play_card(&game, selectedSlot, mouse.x, mouse.y))
                {
                    // M4a: 出牌音效
                    if (def) {
                        if (def->category == CARD_SPELL) {
                            if (c == CARD_FIREBALL)
                                audio_play_sfx(SFX_FIREBALL);
                            else if (c == CARD_ROCKET)
                                audio_play_sfx(SFX_FIREBALL);   // 火箭沿用爆炸音
                            else if (c == CARD_ZAP)
                                audio_play_sfx(SFX_ZAP);        // M5a 專屬電擊音
                            else if (c == CARD_GOBLIN_BARREL)
                                audio_play_sfx(SFX_CARD_DEPLOY); // 滾桶落地沿用部署音
                            else
                                audio_play_sfx(SFX_ARROWS);
                        } else {
                            audio_play_sfx(SFX_CARD_DEPLOY);
                        }
                    }

                    // M3e：粒子特效（火球爆炸／箭雨／藍色部署火花）
                    if (def) {
                        if (def->category == CARD_SPELL) {
                            if (c == CARD_FIREBALL)
                                render_spawn_fireball(mouse.x, mouse.y, def->spellRadius);
                            else if (c == CARD_ROCKET)
                                render_launch_rocket(
                                    P_KING_X + TOWER_W / 2.0f,
                                    P_KING_Y + TOWER_H / 2.0f,
                                    mouse.x, mouse.y, def->spellRadius);
                            else if (c == CARD_ZAP)
                                render_spawn_zap(mouse.x, mouse.y, def->spellRadius);
                            else if (c == CARD_GOBLIN_BARREL)
                                render_spawn_deploy(mouse.x, mouse.y,
                                                    (Color){ 120, 200, 90, 255 });
                            else
                                render_spawn_arrows(mouse.x, mouse.y, def->spellRadius);
                        } else {
                            render_spawn_deploy(mouse.x, mouse.y,
                                                (Color){ 90, 150, 255, 255 });
                        }
                    }

                    // 成功出牌 → 播放部署特效
                    for (int i = 0; i < MAX_EFFECTS; i++)
                    {
                        if (!effects[i].active)
                        {
                            effects[i].x = mouse.x;
                            effects[i].y = mouse.y;
                            effects[i].timer = 0.6f;
                            effects[i].duration = 0.6f;
                            effects[i].active = true;
                            if (def) {
                                const char *nm = lang_card_name((int)c);
                                for (int k = 0; k < 23 && nm[k]; k++)
                                    effects[i].name[k] = nm[k];
                                effects[i].name[23] = '\0';
                            }
                            break;
                        }
                    }
                    selectedSlot = -1;
                }
            }
        }

        // --- 暫停切換（ESC／空白鍵；僅對戰中、遊戲未結束時有效）---
        if (appState == APP_PLAYING && game.phase == PHASE_PLAYING)
        {
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_SPACE))
            {
                paused = !paused;
                audio_play_sfx(SFX_UI_CLICK);
            }
        }
        else if (paused)
        {
            paused = false;   // 離開對戰／遊戲結束 → 自動解除暫停
        }

        // --- 繪製 ---
        BeginDrawing();
            ClearBackground(RAYWHITE);

            // --- 糖果戰場（C 模組：程序化向量美術；M5c：依主題切換場景）---
            render_draw_arena(arenaTheme);

            // 部署區提示：法術可丟全場；小兵限自己半場（可擴大）
            bool selIsSpell = false;
            if (selectedSlot >= 0) {
                const CardDef *sd = card_get(game_get_hand_card(&game, selectedSlot));
                selIsSpell = (sd && sd->category == CARD_SPELL);
            }

            if (selIsSpell) {
                // 法術：整個戰場都可丟
                DrawRectangleLines(ARENA_X, ARENA_Y, ARENA_W, ARENA_H, GREEN);
            } else {
                // 我方半場（可部署區）
                DrawRectangleLines(ARENA_X, DEPLOY_MIN_Y, ARENA_W, ARENA_H - (DEPLOY_MIN_Y - ARENA_Y), GREEN);

                // 擴大部署區（摧毀敵方公主塔後，該側敵方半場也可放）
                float midX = ARENA_X + ARENA_W / 2.0f;
                if (game.enemy.tower[TOWER_PRINCESS_L].destroyed)
                    DrawRectangleLines(ARENA_X, ARENA_Y, ARENA_W / 2, RIVER_Y - ARENA_Y, (Color){ 0, 150, 0, 120 });
                if (game.enemy.tower[TOWER_PRINCESS_R].destroyed)
                    DrawRectangleLines((int)midX, ARENA_Y, ARENA_W / 2, RIVER_Y - ARENA_Y, (Color){ 0, 150, 0, 120 });

                // 國王塔禁放區：任一公主塔倒下（擴張啟動）時，環繞敵方國王塔畫紅圈提示
                if (game.enemy.tower[TOWER_PRINCESS_L].destroyed ||
                    game.enemy.tower[TOWER_PRINCESS_R].destroyed) {
                    float kcx = E_KING_X + TOWER_W / 2.0f;
                    float kcy = E_KING_Y + TOWER_H / 2.0f;
                    DrawCircleLines((int)kcx, (int)kcy, KING_NO_DEPLOY_RADIUS, (Color){ 220, 40, 40, 160 });
                }
            }

            // 塔（杯子蛋糕＋血條）
            render_draw_tower(P_TOWER_L_X, P_TOWER_Y, &game.player.tower[TOWER_PRINCESS_L], TEAM_PLAYER, false);
            render_draw_tower(P_TOWER_R_X, P_TOWER_Y, &game.player.tower[TOWER_PRINCESS_R], TEAM_PLAYER, false);
            render_draw_tower(P_KING_X,    P_KING_Y,    &game.player.tower[TOWER_KING],     TEAM_PLAYER, true);
            render_draw_tower(E_TOWER_L_X, E_TOWER_Y,   &game.enemy.tower[TOWER_PRINCESS_L], TEAM_ENEMY, false);
            render_draw_tower(E_TOWER_R_X, E_TOWER_Y,   &game.enemy.tower[TOWER_PRINCESS_R], TEAM_ENEMY, false);
            render_draw_tower(E_KING_X,    E_KING_Y,    &game.enemy.tower[TOWER_KING],      TEAM_ENEMY, true);

            // 小兵（糖果角色，C 模組繪製）
            for (int i = 0; i < MAX_UNITS; i++) {
                const Unit *u = &game.units[i];
                render_draw_unit(u);
            }

            // M6c：攻擊 FX（近戰弧光／糖果球／塔反擊；畫在小兵之上、粒子之下）
            if (game.phase == PHASE_PLAYING) render_draw_fx(&game);

            // M3e：粒子（部署火花／法術特效；結束畫面的彩帶另繪於最上層）
            if (game.phase == PHASE_PLAYING) render_draw_particles();

            // 皇冠計數（arena 右側）
            render_draw_crowns(ARENA_X + ARENA_W + 40, 60,  game.enemy.crowns,  lang_t("ENEMY", "敵方"));
            render_draw_crowns(ARENA_X + ARENA_W + 40, 480, game.player.crowns, lang_t("YOU", "你"));

            // 出牌特效（擴散光環 + 名稱）
            for (int i = 0; i < MAX_EFFECTS; i++)
            {
                if (!effects[i].active) continue;
                float t = 1.0f - (effects[i].timer / effects[i].duration);  // 0→1
                float radius = 10 + t * 40;
                int alpha = (int)((1.0f - t) * 200);
                DrawCircleLines((int)effects[i].x, (int)effects[i].y, radius,
                    (Color){ 255, 200, 0, alpha });
                lang_draw_text(effects[i].name,
                    (int)effects[i].x - lang_measure_text(effects[i].name, 14) / 2,
                    (int)effects[i].y - 30 - t * 20, 14,
                    (Color){ 80, 40, 0, alpha });
            }

            // 圣水藥水管（M3d 糖果風）
            render_draw_elixir(ELIXIR_X, ELIXIR_Y, ELIXIR_W, ELIXIR_H,
                               game.elixir, ELIXIR_MAX);

            // 敵方「最近出牌」資訊框（手牌不可見；只顯示剛打出的那張）
            {
                const int LW = 160, LH = 64;
                int lx = 140, ly = 20;
                lang_draw_text(lang_t("ENEMY LAST PLAY", "敵方上一張"), lx, ly - 18, 13, MAROON);
                DrawRectangleRec((Rectangle){ (float)lx, (float)ly, LW, LH },
                    (Color){ 245, 225, 225, 255 });
                DrawRectangleLines(lx, ly, LW, LH, MAROON);
                if (game.lastEnemyCard != CARD_COUNT) {
                    const CardDef *ld = card_get(game.lastEnemyCard);
                    if (ld) {
                        lang_draw_text(lang_card_name(game.lastEnemyCard), lx + 10, ly + 10, 18, MAROON);
                        lang_draw_text(TextFormat(lang_t("%d elixir", "%d 聖水"), ld->elixir),
                                       lx + 10, ly + 38, 13, PURPLE);
                    }
                } else {
                    DrawText("---", lx + 10, ly + 22, 18, GRAY);
                }
            }

            // 敵方出牌特效（紅色擴散光環＋卡牌名稱）
            if (game.lastEnemyTimer > 0.0f && game.lastEnemyCard != CARD_COUNT) {
                const CardDef *ed = card_get(game.lastEnemyCard);
                float t = 1.0f - (game.lastEnemyTimer / 1.2f);   // 0→1
                int alpha = (int)((1.0f - t) * 230);

                // 落點閃光（實心圓，前段明顯）
                if (t < 0.35f) {
                    DrawCircle((int)game.lastEnemyX, (int)game.lastEnemyY, 18,
                        (Color){ 255, 120, 120, (int)((0.35f - t) / 0.35f * 160) });
                }

                // 雙層擴散光環
                DrawCircleLines((int)game.lastEnemyX, (int)game.lastEnemyY, 10 + t * 46,
                    (Color){ 230, 60, 60, alpha });
                DrawCircleLines((int)game.lastEnemyX, (int)game.lastEnemyY, 4 + t * 26,
                    (Color){ 255, 160, 60, alpha });

                // 卡牌名稱（大字、帶白底邊）
                if (ed) {
                    const char *ename = lang_card_name(game.lastEnemyCard);
                    int tw = lang_measure_text(ename, 18);
                    int tx = (int)game.lastEnemyX - tw / 2;
                    int ty = (int)game.lastEnemyY - 36 - (int)(t * 22);
                    DrawRectangle(tx - 4, ty - 2, tw + 8, 22, (Color){ 255, 255, 255, alpha / 2 });
                    lang_draw_text(ename, tx, ty, 18, (Color){ 150, 20, 20, alpha });
                }
            }

            // 計時器
            int mins = (int)game.timeLeft / 60;
            int secs = (int)game.timeLeft % 60;
            DrawText(TextFormat("%02d:%02d", mins, secs), 600, 5, 28, DARKGRAY);
            if (game.overtime)
                lang_draw_text(lang_t("OVERTIME", "加時賽"), 560, 35, 18, (Color){ 255, 120, 0, 255 });
            if (game.elixirMultiplier > 1.0f)
                lang_draw_text(TextFormat(lang_t("x%d ELIXIR", "x%d 聖水"), (int)game.elixirMultiplier),
                               680, 35, 18, RED);

            // 手牌（M3d 糖果卡框）
            for (int i = 0; i < HAND_SIZE; i++)
            {
                int cx = HAND_X + i * (CARD_W + CARD_GAP);
                CardType c = game_get_hand_card(&game, i);
                const CardDef *def = card_get(c);
                bool affordable = def && game.elixir >= def->elixir;
                bool selected = (i == selectedSlot);

                render_draw_card(cx, HAND_Y, CARD_W, CARD_H,
                                 c, def ? def->elixir : 0, affordable, selected);
            }

            // --- 下一張卡牌預覽（手牌右側，較小；M3d 糖果卡框）---
            {
                const int NEXT_W = 72;
                const int NEXT_H = 84;
                int nx = HAND_X + HAND_SIZE * (CARD_W + CARD_GAP) + 10;
                int ny = HAND_Y + (CARD_H - NEXT_H) / 2;
                CardType nextC = game_get_next_card(&game);
                const CardDef *ndef = card_get(nextC);

                // 「NEXT」標籤（名稱由 render_draw_card 畫在卡上方）
                const char *nextLbl = lang_t("NEXT", "下一張");
                lang_draw_text_center(nextLbl, nx + NEXT_W / 2, ny - 36, 12, GRAY);

                render_draw_card(nx, ny, NEXT_W, NEXT_H,
                                 nextC, ndef ? ndef->elixir : 0, true, false);
            }

            // 提示文字（左下角、聖水管下方空地；分兩行避免與手牌重疊）
            DrawFPS(10, 10);
            {
                lang_draw_text(lang_t("Select a card, then click to deploy;", "選一張卡牌，再點擊部署；"), 20, 618, lang_is_zh() ? 15 : 13, GRAY);
                lang_draw_text(lang_t("spells can be thrown anywhere", "法術可丟到任何位置"), 20, 638, lang_is_zh() ? 15 : 13, GRAY);
            }

            // --- 暫停畫面（ESC／空白鍵切換）---
            if (paused)
            {
                DrawRectangle(0, 0, screenWidth, screenHeight, (Color){ 20, 12, 30, 175 });

                const char *title = "PAUSED";
                int twp = MeasureText(title, 60);
                DrawText(title, (screenWidth - twp) / 2, 250, 60, RAYWHITE);

                const char *hint1 = "Press ESC or SPACE to resume";
                DrawText(hint1, (screenWidth - MeasureText(hint1, 20)) / 2, 340, 20,
                         (Color){ 220, 210, 240, 255 });

                const char *hint2 = "M: mute   [ / ]: volume   F12: screenshot";
                DrawText(hint2, (screenWidth - MeasureText(hint2, 15)) / 2, 372, 15, GRAY);
            }

            // 遊戲結束畫面（M3e 糖果包裝：巧克力框＋奶油面板＋彩帶）
            if (game.phase != PHASE_PLAYING)
            {
                DrawRectangle(0, 0, screenWidth, screenHeight, (Color){ 45, 22, 10, 190 });

                // --- 面板：巧克力外框＋奶油內板＋糖屑灑點 ---
                const int PW = 560, PH = 300;
                const int px = (screenWidth - PW) / 2, py = 170;
                DrawRectangle(px - 10, py - 10, PW + 20, PH + 20, (Color){ 95, 58, 32, 255 });
                DrawRectangle(px - 4,  py - 4,  PW + 8,  PH + 8,  (Color){ 255, 210, 120, 255 });
                DrawRectangle(px, py, PW, PH, (Color){ 255, 245, 226, 255 });
                for (int i = 0; i < 28; i++) {   // 糖屑（淡色小條，不搶文字）
                    int sx = px + 18 + ((i * 137) % (PW - 36));
                    int sy = py + 14 + ((i * 89) % (PH - 28));
                    Color sc = (i % 3 == 0) ? (Color){ 255, 150, 170, 110 }
                            : (i % 3 == 1) ? (Color){ 150, 200, 255, 110 }
                                           : (Color){ 170, 230, 140, 110 };
                    DrawRectangle(sx, sy, 7, 3, sc);
                }

                // --- 標題（巧克力描邊大字）---
                const char *msg = lang_t("DRAW!", "平手！");
                Color col = (Color){ 255, 200, 90, 255 };
                if (game.phase == PHASE_WIN)  { msg = lang_t("YOU WIN!", "你贏了！");  col = (Color){ 110, 215, 110, 255 }; }
                if (game.phase == PHASE_LOSE) { msg = lang_t("YOU LOSE!", "你輸了！"); col = (Color){ 255, 110, 110, 255 }; }
                int tw = lang_measure_text(msg, 56);
                int tx = (screenWidth - tw) / 2, ty = py + 34;
                for (int ox = -2; ox <= 2; ox++)
                    for (int oy = -2; oy <= 2; oy++)
                        lang_draw_text(msg, tx + ox, ty + oy, 56, (Color){ 80, 45, 25, 255 });
                lang_draw_text(msg, tx, ty, 56, col);

                // --- 皇冠比分 ---
                const char *score = TextFormat(lang_t("Crowns   YOU %d  -  %d ENEMY",
                    "皇冠  你 %d - %d 敵方"),
                    game.player.crowns, game.enemy.crowns);
                int sw = lang_measure_text(score, 24);
                lang_draw_text(score, (screenWidth - sw) / 2, py + 122, 24,
                         (Color){ 80, 45, 25, 255 });

                // --- 結束原因 ---
                const char *reason = "";
                switch (game.endReason) {
                    case END_KING_TOWER:
                        reason = (game.phase == PHASE_WIN)
                            ? lang_t("Enemy king tower destroyed!", "摧毀敵方國王塔！")
                            : lang_t("Your king tower was destroyed!", "你的國王塔被摧毀！");
                        break;
                    case END_CROWNS: reason = lang_t("Time up - crown advantage.", "時間到－皇冠領先。"); break;
                    case END_TIEBREAKER:
                        reason = (game.phase == PHASE_WIN)
                            ? lang_t("Tiebreaker - enemy tower had lower HP.", "Tiebreaker－敵方塔血量較低。")
                            : lang_t("Tiebreaker - your tower had lower HP.", "Tiebreaker－你的塔血量較低。");
                        break;
                    case END_DRAW:   reason = lang_t("Time up - dead even.", "時間到－平手。"); break;
                    default: break;
                }
                int rw = lang_measure_text(reason, 18);
                lang_draw_text(reason, (screenWidth - rw) / 2, py + 162, 18,
                         (Color){ 140, 95, 60, 255 });

                // --- M8d：生涯統計行 ---
                int achUnlocked = 0;
                for (int i = 0; i < ACH_COUNT; i++) if (g_save.ach[i]) achUnlocked++;
                const char *stats = TextFormat(lang_t(
                    "Career: %d battles  |  %dW - %dL - %dD  |  %d crowns  |  Achievements %d/%d",
                    "生涯：%d 場 | %d勝 - %d負 - %d平 | %d 皇冠 | 成就 %d/%d"),
                    g_save.battles, g_save.wins, g_save.losses, g_save.draws,
                    g_save.crownsEarned, achUnlocked, ACH_COUNT);
                lang_draw_text(stats, (screenWidth - lang_measure_text(stats, 16)) / 2, py + 186, 16,
                         (Color){ 110, 75, 45, 255 });

                // --- M8d：新解鎖成就橫幅（面板下方，最後 1 秒淡出）---
                if (g_newAchCount > 0 && g_newAchTimer > 0) {
                    float alpha = (g_newAchTimer < 1.0f) ? g_newAchTimer : 1.0f;
                    int shown = (g_newAchCount > 2) ? 2 : g_newAchCount;
                    int bw2 = 560, bh2 = 34 + shown * 30;
                    int bx2 = (screenWidth - bw2) / 2, by2 = py + PH + 22;
                    DrawRectangle(bx2, by2, bw2, bh2, Fade((Color){ 255, 205, 90, 255 }, alpha));
                    DrawRectangleLines(bx2, by2, bw2, bh2, Fade((Color){ 120, 75, 30, 255 }, alpha));
                    const char *hdr = lang_t("ACHIEVEMENT UNLOCKED!", "成就解鎖！");
                    lang_draw_text_center(hdr, bx2 + bw2 / 2, by2 + 8, 18,
                             Fade((Color){ 110, 60, 20, 255 }, alpha));
                    for (int i = 0; i < shown; i++) {
                        int ai = g_newAch[i];
                        const char *line = TextFormat("%s - %s",
                            lang_achievement_name(ai), lang_achievement_desc(ai));
                        lang_draw_text_center(line, bx2 + bw2 / 2,
                                 by2 + 32 + i * 26, 14, Fade((Color){ 90, 55, 25, 255 }, alpha));
                    }
                }

                // --- 重新開始按鈕（糖果粉紅＋金邊；點擊或按 R）---
                const char *rb = lang_t("RESTART  (R)", "重新開始  (R)");
                const int bw = 240, bh = 52;
                const int bx = (screenWidth - bw) / 2, by = py + 208;
                Rectangle btn = { (float)bx, (float)by, (float)bw, (float)bh };
                Vector2 mouse = GetMousePosition();
                bool hover = CheckCollisionPointRec(mouse, btn);
                DrawRectangleRec(btn, hover ? (Color){ 255, 130, 160, 255 }
                                            : (Color){ 240, 95, 130, 255 });
                DrawRectangleLinesEx(btn, 3, (Color){ 255, 205, 90, 255 });
                lang_draw_text_center(rb, bx + bw / 2, by + 14, 20, RAYWHITE);

                // --- 勝利彩帶（繪製於面板之上）---
                render_draw_particles();

                if ((hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_R))
                {
                    audio_play_sfx(SFX_UI_CLICK);  // M4b: 重新開始音效
                    // M5a：回到牌組選擇畫面（重設選取狀態）
                    for (int i = 0; i < CARD_COUNT; i++) deckPicked[i] = false;
                    deckPickedCount = 0;
                    appState = APP_DECK_SELECT;
                    game_init(&game);
                    selectedSlot = -1;
                    paused = false;
                    for (int i = 0; i < MAX_EFFECTS; i++) effects[i].active = false;
                    render_clear_particles();
                }
            }
        EndDrawing();
    }

    save_write(&g_save);      // M8b: 退出時寫回存檔
    audio_shutdown();  // M4a: 關閉音訊系統
    CloseWindow();
    return 0;
}
