// ============================================================
// render.h — 繪製模組（C 的模組）
// 程序化糖果風向量美術：全部用 raylib 幾何圖形繪製，零外部素材。
// 依賴方向：只讀 GameState / 常數，不寫入任何遊戲狀態。
// ============================================================
#ifndef RENDER_H
#define RENDER_H

#include "raylib.h"
#include "towers.h"
#include "units.h"
#include "game.h"   // M6c：render_draw_fx 需要 GameState（單向依賴：只讀）
#include "arena.h"  // M5c：ArenaTheme

// --- 像素字型轉導 ---
// 所有 DrawText/MeasureText 呼叫自動改用內建像素字型＋8 方向黑描邊
// （包裝函式內部使用 DrawTextEx/MeasureTextEx，不會遞迴）。
#define DrawText render_draw_text_pretty
#define MeasureText render_measure_text_pretty

// 像素字型繪製／量測包裝（實作於 render.c）
void render_draw_text_pretty(const char *txt, int x, int y, int fontSize, Color tint);
int render_measure_text_pretty(const char *txt, int fontSize);

// --- 低解析度像素管線轉導 ---
// BeginDrawing/EndDrawing 自動改用「640×360 內建渲染Texture＋FILTER_NEAREST
// 整數 2× 放大」管線，產生復古像素風（所有幾何圖形皆無反鋸齒鋸齒感）。
// 世界座標維持 1:1（滑鼠部署不受影響）；管線內部以 0.5 縮放相機繪製。
#define BeginDrawing render_begin_drawing
#define EndDrawing render_end_drawing

// 低解析度管線包裝（實作於 render.c）
void render_begin_drawing(void);
void render_end_drawing(void);

// 像素圓盤／圓環（硬邊、無反鋸齒；供 main.c 等模組共用）
void render_px_disc(int cx, int cy, int r, Color c);
void render_px_ring(int cx, int cy, int r, Color c);

// 戰場：依主題繪製（糖果草原 / 糖霜冰川）
void render_draw_arena(ArenaTheme theme);

// 塔（杯子蛋糕公主塔 / 加皇冠國王塔）＋血條；team: 0=我方 1=敵方
void render_draw_tower(float x, float y, const Tower *t, int team, bool king);

// 小兵（糖果角色，依卡牌類型造型＋陣營色環）
void render_draw_unit(const Unit *u);

// M6c：攻擊 FX（近戰弧光／遠程糖果球／塔反擊；讀 GameState.fx）
void render_draw_fx(const GameState *g);

// --- M3d：卡牌 / UI ---
// 卡牌圖示（迷你糖果造型）
void render_draw_card_icon(CardType c, float cx, float cy, float s);
// 卡牌框＋圖示＋聖水滴徽章＋名稱（名稱畫在卡上方）
void render_draw_card(float x, float y, float w, float h,
                      CardType c, int elixir, bool affordable, bool selected);
// 聖水藥水管（直向）＋數字
void render_draw_elixir(float x, float y, float w, float h, float elixir, float max);
// 皇冠計數（金色皇冠圖示）
void render_draw_crowns(int x, int y, int crowns, const char *label);

// --- M3e：粒子 / 特效 ---
// 更新與繪製粒子（每幀呼叫）
void render_update_particles(float dt);
void render_draw_particles(void);
void render_clear_particles(void);
// 部署火花（糖果色點＋星＋擴散環）
void render_spawn_deploy(float x, float y, Color c);
// 火球爆炸（大環＋火焰粒子）
void render_spawn_fireball(float x, float y, float radius);
// 箭雨（範圍內自上而下落的箭）
void render_spawn_arrows(float x, float y, float radius);
// M5a：電擊糖（黃色電環＋快速火花）
void render_spawn_zap(float x, float y, float radius);
// M5a：方糖火箭（白色糖粒爆炸＋粉紅環）
void render_spawn_rocket(float x, float y, float radius);
// 勝利彩帶（糖果色紙屑，由上方飄落）
void render_spawn_confetti(float x, float y, int n);

#endif // RENDER_H