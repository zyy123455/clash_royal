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
// 火箭發射特效：從發射點飛向目標、抵達後爆炸（發射口有煙環）
void render_launch_rocket(float fromX, float fromY, float toX, float toY, float radius);
// 勝利彩帶（糖果色紙屑，由上方飄落）
void render_spawn_confetti(float x, float y, int n);

#endif // RENDER_H