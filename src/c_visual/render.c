// ============================================================
// render.c — 繪製模組（C 的模組）
// M3a：戰場（糖果地板、巧克力河、威化餅橋、糖粒、邊框）
// ============================================================
#include "render.h"
#include "raylib.h"
#include "arena.h"
#include "cards.h"
#include "units.h"
#include "lang.h"
#include <math.h>

// 視窗尺寸（與 main.c 一致）
#define SCREEN_W 1280
#define SCREEN_H 720

// 確定性雜湊：同一格座標永遠得到同一個 0~1 的值，
// 用於糖粒灑點配置，避免每幀閃爍。
static float candy_hash(int x, int y, int salt)
{
    unsigned int h = (unsigned int)(x * 374761393u + y * 668265263u + salt * 2246822519u);
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xFFFFu) / 65535.0f;
}

// 糖果灑點顏色盤
static const Color SPRINKLE_COLORS[5] = {
    { 255, 105, 140, 255 },   // 草莓粉
    { 255, 190,  60, 255 },   //  Lemon 黃
    { 120, 205, 120, 255 },   //  /apple 綠
    { 130, 160, 255, 255 },   //  藍
    { 255, 140, 200, 255 },   //  桃紅
};

// 前向宣告：調色與柔和陰影工具（橋樑、河流、防御塔共用）
static Color col_lighten(Color c, float amt);
static void draw_soft_shadow(float cx, float cy, float rx, float ry);

// 單座威化餅橋（糖果草原主題）
static void draw_bridge_wafer(float x)
{
    Rectangle r = { x, RIVER_Y, BRIDGE_W, RIVER_H };
    // 橋樑落在河面上的柔和陰影
    DrawRectangle((int)x + 3, (int)RIVER_Y + 4, (int)BRIDGE_W, (int)RIVER_H, (Color){ 0, 0, 0, 46 });
    DrawRectangleRec(r, (Color){ 216, 170, 112, 255 });          // 威化餅底色

    // 威化餅網格紋
    Color grid = { 180, 132, 84, 255 };
    for (int gx = 1; gx < 4; gx++)
        DrawRectangle((int)x + gx * 8, (int)RIVER_Y, 1, (int)RIVER_H, grid);
    for (int gy = 1; gy < 4; gy++)
        DrawRectangle((int)x, (int)RIVER_Y + gy * 8, (int)BRIDGE_W, 1, grid);

    // 橋緣（烤色）
    DrawRectangleLinesEx(r, 2, (Color){ 150, 105, 62, 255 });
    // 橋面頂緣高光
    DrawRectangle((int)x + 2, (int)RIVER_Y + 2, (int)BRIDGE_W - 4, 1, (Color){ 245, 210, 160, 255 });
}

// 單座拐杖糖橋（糖霜冰川主題）：白底＋紅色斜紋
static void draw_bridge_cane(float x)
{
    Rectangle r = { x, RIVER_Y, BRIDGE_W, RIVER_H };
    // 橋樑落在河面上的柔和陰影
    DrawRectangle((int)x + 3, (int)RIVER_Y + 4, (int)BRIDGE_W, (int)RIVER_H, (Color){ 0, 0, 0, 46 });
    DrawRectangleRec(r, (Color){ 248, 248, 252, 255 });          // 白底

    // 紅色斜紋（45 度）——用裁剪視窗限制在橋面內，避免斜線溢出到河流上
    BeginScissorMode((int)x, (int)RIVER_Y, (int)BRIDGE_W, (int)RIVER_H);
    Color stripe = { 225, 70, 80, 255 };
    for (int i = -4; i < 8; i++) {
        float sx = x + i * 10.0f;
        DrawLineEx((Vector2){ sx, RIVER_Y + RIVER_H },
                   (Vector2){ sx + RIVER_H, RIVER_Y }, 5.0f, stripe);
    }
    EndScissorMode();

    // 橋緣（冰藍）
    DrawRectangleLinesEx(r, 2, (Color){ 120, 160, 210, 255 });
}

// 雪花灑點（糖霜冰川主題）：白色小十字＋菱形冰晶
static void draw_snowflake(float px, float py, int variant)
{
    Color c = (Color){ 255, 255, 255, 235 };
    if (variant == 0) {
        // 小十字雪花
        DrawRectangle((int)px - 1, (int)py - 3, 2, 6, c);
        DrawRectangle((int)px - 3, (int)py - 1, 6, 2, c);
    } else if (variant == 1) {
        // 菱形冰晶
        DrawRectangle((int)px - 1, (int)py - 2, 3, 3, c);
        DrawRectangle((int)px - 2, (int)py - 1, 5, 1, c);
    } else {
        // 圓雪點
        DrawCircle((int)px, (int)py, 2, c);
    }
}

void render_draw_arena(ArenaTheme theme)
{
    float t = GetTime();
    bool frost = (theme == ARENA_THEME_FROST);

    // --- 視窗背景 ---
    if (!frost) {
        // 糖果草原：奶油底 + 大顆半透明糖果圓點
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 253, 244, 230, 255 });
        for (int i = 0; i < 14; i++) {
            float bx = candy_hash(i, 7, 5) * SCREEN_W;
            float by = candy_hash(i, 13, 6) * SCREEN_H;
            float br = 18 + candy_hash(i, 17, 7) * 42;
            DrawCircle((int)bx, (int)by, br, (Color){ 255, 210, 225, 36 });
        }
    } else {
        // 糖霜冰川：冰藍底 + 白色雪點
        DrawRectangle(0, 0, SCREEN_W, SCREEN_H, (Color){ 226, 240, 252, 255 });
        for (int i = 0; i < 14; i++) {
            float bx = candy_hash(i, 7, 5) * SCREEN_W;
            float by = candy_hash(i, 13, 6) * SCREEN_H;
            float br = 18 + candy_hash(i, 17, 7) * 42;
            DrawCircle((int)bx, (int)by, br, (Color){ 255, 255, 255, 48 });
        }
    }

    // --- 棋盤格地板 ---
    Color cA, cB;
    if (!frost) {
        cA = (Color){ 255, 228, 236, 255 };   // 粉
        cB = (Color){ 255, 246, 233, 255 };   // 奶油
    } else {
        cA = (Color){ 216, 236, 250, 255 };   // 冰藍
        cB = (Color){ 242, 250, 255, 255 };   // 霜白
    }
    for (int ty = 0; ty < ARENA_H_TILES; ty++) {
        for (int tx = 0; tx < ARENA_W_TILES; tx++) {
            Color c = ((tx + ty) & 1) ? cA : cB;
            DrawRectangle(ARENA_X + tx * (int)TILE_PX,
                          ARENA_Y + ty * (int)TILE_PX,
                          (int)TILE_PX, (int)TILE_PX, c);
        }
    }

    // --- 地板裝飾（跳過河流格）---
    for (int ty = 0; ty < ARENA_H_TILES; ty++) {
        if (ty >= 15 && ty <= 16) continue;   // 河流格不灑
        for (int tx = 0; tx < ARENA_W_TILES; tx++) {
            if (!frost) {
                // 糖果灑點
                if (candy_hash(tx, ty, 1) <= 0.88f) continue;
                float px = ARENA_X + tx * TILE_PX + 3.0f + candy_hash(tx, ty, 2) * (TILE_PX - 6.0f);
                float py = ARENA_Y + ty * TILE_PX + 3.0f + candy_hash(tx, ty, 3) * (TILE_PX - 6.0f);
                Color c = SPRINKLE_COLORS[(int)(candy_hash(tx, ty, 4) * 5.0f) % 5];
                DrawRectangle((int)px, (int)py, 3, 3, c);
            } else {
                // 雪花／冰晶
                if (candy_hash(tx, ty, 1) <= 0.82f) continue;
                float px = ARENA_X + tx * TILE_PX + 3.0f + candy_hash(tx, ty, 2) * (TILE_PX - 6.0f);
                float py = ARENA_Y + ty * TILE_PX + 3.0f + candy_hash(tx, ty, 3) * (TILE_PX - 6.0f);
                int variant = (int)(candy_hash(tx, ty, 4) * 3.0f) % 3;
                draw_snowflake(px, py, variant);
            }
        }
    }

    // --- 河流（底色 + 動態高光波紋）---
    Color riverBase, riverHi, bankCol;
    if (!frost) {
        riverBase = (Color){ 74, 44, 24, 255 };    // 巧克力
        riverHi   = (Color){ 150, 100, 60, 255 };
        bankCol   = (Color){ 52, 30, 16, 255 };
    } else {
        riverBase = (Color){ 38, 72, 128, 255 };   // 藍莓蘇打
        riverHi   = (Color){ 110, 170, 230, 255 };
        bankCol   = (Color){ 24, 48, 92, 255 };
    }
    DrawRectangle((int)ARENA_X, (int)RIVER_Y, ARENA_W, (int)RIVER_H, riverBase);
    for (int i = 0; i < 5; i++) {
        float yy = RIVER_Y + 4.0f + i * (RIVER_H - 8.0f) / 4.0f;
        for (int xx = 0; xx < ARENA_W; xx += 8) {
            float phase = sinf(t * 1.5f + xx * 0.08f + i * 1.7f);
            int alpha = (int)(40 + 30 * phase);
            if (alpha < 0) alpha = 0;
            Color hi = riverHi;
            hi.a = (unsigned char)alpha;
            DrawRectangle((int)ARENA_X + xx, (int)(yy + phase * 2.0f), 5, 2, hi);
        }
    }
    // 河岸
    DrawRectangle((int)ARENA_X, (int)RIVER_Y, ARENA_W, 2, bankCol);
    DrawRectangle((int)ARENA_X, (int)(RIVER_Y + RIVER_H) - 2, ARENA_W, 2, bankCol);
    // 水面頂緣反光＋河床投影
    DrawRectangle((int)ARENA_X, (int)RIVER_Y + 2, ARENA_W, 1, col_lighten(riverBase, 0.22f));
    DrawRectangle((int)ARENA_X, (int)(RIVER_Y + RIVER_H), ARENA_W, 3, (Color){ 0, 0, 0, 22 });

    // --- 橋 ---
    if (!frost) {
        draw_bridge_wafer(BRIDGE_L_X);
        draw_bridge_wafer(BRIDGE_R_X);
    } else {
        draw_bridge_cane(BRIDGE_L_X);
        draw_bridge_cane(BRIDGE_R_X);
    }

    // --- 戰場邊框 ---
    Color borderCol = frost ? (Color){ 60, 90, 140, 255 }    // 冰藍深框
                            : (Color){ 96, 60, 34, 255 };    // 巧克力框
    DrawRectangleLinesEx((Rectangle){ ARENA_X - 4, ARENA_Y - 4,
                                      ARENA_W + 8, ARENA_H + 8 },
                         4, borderCol);
}

// ============================================================
// M3b：塔（杯子蛋糕公主塔 / 加皇冠國王塔）
// ============================================================

// 血條（塔正上方）；敵方＝紅色血條，我方＝綠→黃→紅（依剩餘血量）
static void draw_tower_hpbar(float x, float y, const Tower *t, int team)
{
    if (t->destroyed) return;
    float ratio = t->hp / t->maxHp;
    int barW = (int)TOWER_W, barH = 5;
    int bx = (int)x, by = (int)y - barH - 3;
    DrawRectangle(bx, by, barW, barH, (Color){ 60, 40, 30, 220 });
    Color fill;
    if (team == TEAM_ENEMY) {
        // 敵方：紅色（亮紅→暗紅，依剩餘血量）
        fill = ratio > 0.5f  ? (Color){ 255, 80, 80, 255 }
             : ratio > 0.25f ? (Color){ 220, 50, 50, 255 }
                             : (Color){ 170, 30, 30, 255 };
    } else {
        // 我方：綠→黃→紅
        fill = ratio > 0.5f  ? (Color){ 110, 220, 110, 255 }
             : ratio > 0.25f ? (Color){ 255, 180, 60, 255 }
                             : (Color){ 240, 80, 80, 255 };
    }
    DrawRectangle(bx, by, (int)(barW * ratio), barH, fill);
    DrawRectangleLines(bx, by, barW, barH, (Color){ 40, 25, 18, 255 });
}

// 杯子蛋糕主體：糖紙底座（直紋）＋糖霜圓頂＋櫻桃/皇冠
static void draw_cupcake(float x, float y, bool king,
                         Color wrap, Color wrapDark, Color frost, Color frostDark)
{
    float W = TOWER_W, H = TOWER_H;
    float cx = x + W / 2.0f;
    float wrapH = H * 0.45f;             // 糖紙高
    float wrapTop = y + H - wrapH;       // 糖紙上緣
    float domeR = (W - 6.0f) / 2.0f;     // 糖霜半徑
    float domeY = wrapTop + 1.0f;        // 糖霜圓心（下半被糖紙蓋住 → 圓頂）

    // 糖霜圓頂（先畫，下半之後被糖紙遮）
    DrawCircle((int)cx, (int)domeY, (int)domeR, frost);
    // 左上方受光的兩層漸層高光（模擬糖霜圓頂的球體感）
    DrawCircle((int)(cx - domeR * 0.12f), (int)(domeY - domeR * 0.12f), (int)(domeR * 0.82f),
               col_lighten(frost, 0.18f));
    DrawCircle((int)(cx - domeR * 0.20f), (int)(domeY - domeR * 0.20f), (int)(domeR * 0.55f),
               col_lighten(frost, 0.34f));
    DrawCircleLines((int)cx, (int)domeY, (int)domeR, frostDark);
    // 糖霜螺旋紋（兩圈小弧）
    DrawCircleLines((int)cx, (int)domeY, (int)(domeR * 0.62f), frostDark);
    DrawCircleLines((int)cx, (int)domeY, (int)(domeR * 0.3f), frostDark);
    // 高光
    DrawCircle((int)(cx - domeR * 0.4f), (int)(domeY - domeR * 0.45f), 2,
               (Color){ 255, 255, 255, 160 });

    // 糖紙（梯形感：上寬下窄，用兩層矩形模擬）
    DrawRectangle((int)(x + 3), (int)wrapTop, (int)(W - 6), (int)wrapH, wrap);
    DrawRectangle((int)(x + 5), (int)(wrapTop + 2), (int)(W - 10), (int)(wrapH - 2), wrap);
    // 糖紙直紋
    for (int i = 1; i < 5; i++) {
        float sx = x + 3 + i * (W - 6) / 5.0f;
        DrawRectangle((int)sx, (int)wrapTop + 1, 1, (int)wrapH - 1, wrapDark);
    }
    // 糖紙左側受光、右側背光（圓柱體感光）
    DrawRectangle((int)(x + 6), (int)wrapTop + 2, (int)((W - 12) * 0.22f), (int)(wrapH - 4),
                  (Color){ 255, 255, 255, 42 });
    DrawRectangle((int)(x + 3 + (W - 6) * 0.66f), (int)wrapTop + 1,
                  (int)((W - 6) * 0.30f), (int)wrapH - 2, (Color){ 0, 0, 0, 34 });
    DrawRectangleLines((int)(x + 3), (int)wrapTop, (int)(W - 6), (int)wrapH, wrapDark);

    // 頂部裝飾：國王=皇冠，公主=櫻桃
    if (king) {
        // 皇冠：三個金色三角＋底座
        float cy = domeY - domeR - 2;
        Color gold = { 255, 200, 60, 255 };
        Color goldDark = { 200, 140, 20, 255 };
        DrawRectangle((int)(cx - 8), (int)cy - 2, 16, 4, gold);
        DrawRectangleLines((int)(cx - 8), (int)cy - 2, 16, 4, goldDark);
        for (int i = -1; i <= 1; i++) {
            DrawTriangle((Vector2){ cx + i * 6 - 3, cy - 2 },
                         (Vector2){ cx + i * 6 + 3, cy - 2 },
                         (Vector2){ cx + i * 6,     cy - 9 }, gold);
        }
    } else {
        // 櫻桃＋梗
        float cy = domeY - domeR - 1;
        DrawRectangle((int)cx - 1, (int)cy - 6, 2, 6, (Color){ 90, 140, 60, 255 });
        DrawCircle((int)cx, (int)cy, 4, (Color){ 210, 40, 60, 255 });
        DrawCircle((int)(cx - 1), (int)(cy - 1), 1, (Color){ 255, 255, 255, 180 });
    }
}

// 被摧毀：灰色碎塊＋融化糖漿
static void draw_tower_ruins(float x, float y, Color wrap)
{
    float W = TOWER_W, H = TOWER_H;
    Color gray = { 165, 160, 158, 255 };
    Color grayDark = { 120, 116, 114, 255 };
    // 融化糖漿灘
    DrawEllipse((int)(x + W / 2), (int)(y + H - 3), (int)(W * 0.6f), 6,
                (Color){ wrap.r / 3, wrap.g / 3, wrap.b / 3, 140 });
    // 碎塊
    DrawRectangle((int)(x + 4),        (int)(y + H - 10), 10, 10, gray);
    DrawRectangle((int)(x + W - 14),   (int)(y + H - 8),  10, 8,  gray);
    DrawRectangle((int)(x + W / 2 - 5),(int)(y + H - 12), 10, 12, grayDark);
    DrawRectangleLines((int)(x + 4), (int)(y + H - 10), 10, 10, grayDark);
    DrawRectangleLines((int)(x + W / 2 - 5), (int)(y + H - 12), 10, 12, grayDark);
}

void render_draw_tower(float x, float y, const Tower *t, int team, bool king)
{
    // Team 配色：我方=藍莓、敵方=草莓
    Color wrap      = team == TEAM_PLAYER ? (Color){ 80, 120, 230, 255 } : (Color){ 230, 80, 90, 255 };
    Color wrapDark  = team == TEAM_PLAYER ? (Color){ 45, 80, 180, 255 }  : (Color){ 170, 45, 55, 255 };
    Color frost     = team == TEAM_PLAYER ? (Color){ 165, 200, 255, 255 }: (Color){ 255, 180, 185, 255 };
    Color frostDark = team == TEAM_PLAYER ? (Color){ 110, 150, 230, 255 }: (Color){ 230, 120, 130, 255 };

    // 塔底柔和陰影（讓塔「站」在場地上）
    draw_soft_shadow(x + TOWER_W / 2.0f, y + TOWER_H - 2.0f,
                     TOWER_W * 0.58f, TOWER_H * 0.13f);

    if (t->destroyed) {
        draw_tower_ruins(x, y, wrap);
        return;
    }
    draw_cupcake(x, y, king, wrap, wrapDark, frost, frostDark);
    draw_tower_hpbar(x, y, t, team);
}

// ============================================================
// M3c：小兵（糖果角色）
// 每張卡牌一個原創糖果造型＋陣營色環；飛行加陰影、攻擊有擠壓動畫
// ============================================================

// 眼睛（兩顆深色點＋高光）
// 顏色明暗：朝白色 / 黑色混合，用于做糖果受光面與陰影面
static Color col_lighten(Color c, float amt)
{
    return (Color){
        (unsigned char)(c.r + (255 - c.r) * amt),
        (unsigned char)(c.g + (255 - c.g) * amt),
        (unsigned char)(c.b + (255 - c.b) * amt),
        c.a
    };
}

// 陣營色：我方＝藍莓藍、敵方＝草莓紅
static Color team_color(int team)
{
    return team == TEAM_PLAYER ? (Color){ 40, 110, 255, 255 } : (Color){ 255, 60, 60, 255 };
}

// 陣營色環（腳底橢圓雙線＋實心），讓雙方可一眼辨識
static void draw_team_ring(float cx, float cy, float r, int team)
{
    Color c = team_color(team);
    DrawEllipse((int)cx, (int)(cy + r * 0.9f), (int)(r * 1.25f), (int)(r * 0.5f),
                (Color){ c.r, c.g, c.b, 120 });
    DrawEllipseLines((int)cx, (int)(cy + r * 0.9f), (int)(r * 1.25f), (int)(r * 0.5f), c);
    DrawEllipseLines((int)cx, (int)(cy + r * 0.9f), (int)(r * 1.25f) - 2, (int)(r * 0.5f) - 2, c);
}

// 柔和陰影：三層橢圓由淡到濃堆疊，模擬軟邊投影
static void draw_soft_shadow(float cx, float cy, float rx, float ry)
{
    DrawEllipse((int)cx, (int)cy, (int)(rx * 1.2f), (int)(ry * 1.2f), (Color){ 0, 0, 0, 24 });
    DrawEllipse((int)cx, (int)cy, (int)(rx * 0.9f), (int)(ry * 0.9f), (Color){ 0, 0, 0, 38 });
    DrawEllipse((int)cx, (int)cy, (int)(rx * 0.55f), (int)(ry * 0.55f), (Color){ 0, 0, 0, 52 });
}

// 向前宣告（定義在檔後）
static void draw_star(float x, float y, float s, Color c);
static Color fade(Color c, int a);

// 弧光：以多段線沿弧線繪製（模擬彎刀/新月 Slash）
static void fx_arc(float x, float y, float r, float a0, float a1, float thick, Color c)
{
    const int SEG = 8;
    Vector2 prev = { x + cosf(a0) * r, y + sinf(a0) * r };
    for (int i = 1; i <= SEG; i++) {
        float a = a0 + (a1 - a0) * i / SEG;
        Vector2 cur = { x + cosf(a) * r, y + sinf(a) * r };
        DrawLineEx(prev, cur, thick, c);
        prev = cur;
    }
}

// 放射狀糖粒火花（無狀態：位置/透明度由進度 p 與序號決定，不佔粒子池）
static void fx_sparks(float x, float y, float p, Color c, int count, float dist, int seed)
{
    int alpha = (int)(220.0f * (1.0f - p));
    if (alpha <= 0) return;
    for (int i = 0; i < count; i++) {
        float a = 6.2832f * i / count + candy_hash(i, seed, 199) * 0.8f;
        float d = dist * (0.35f + 0.65f * p) * (0.7f + candy_hash(i, seed, 211) * 0.6f);
        float sx = x + cosf(a) * d;
        float sy = y + sinf(a) * d;
        float ss = (2.0f + candy_hash(i, seed, 223) * 2.5f) * (1.0f - 0.5f * p);
        if (i % 2 == 0) draw_star(sx, sy, ss, fade(c, alpha));
        else DrawCircle((int)sx, (int)sy, ss * 0.6f,
                        fade((Color){ 255, 255, 255, 255 }, alpha));
    }
}

// --- M6c：攻擊 FX（近戰弧光／遠程糖果球／塔反擊／爆炸）---
// 只讀 GameState.fx；事件由 units.c push、game.c 老化。
void render_draw_fx(const GameState *g)
{
    for (int i = 0; i < FX_MAX; i++) {
        const FxEvent *f = &g->fx[i];
        if (!f->active) continue;

        float p = f->t / f->life;                 // 0→1
        if (p > 1.0f) p = 1.0f;
        Color tc = team_color(f->team);
        float ease = 1.0f - (1.0f - p) * (1.0f - p);   // easeOutQuad

        if (f->kind == FX_MELEE) {
            // 近戰命中：核心閃光＋新月弧光＋放射糖粒火花＋擴散環
            int alpha = (int)(235.0f * (1.0f - p));
            // 核心閃光（白熱核心，快速膨脹收斂）
            float coreR = 4.0f + 10.0f * ease;
            DrawCircle((int)f->x1, (int)f->y1, (int)coreR,
                       (Color){ 255, 255, 255, (unsigned char)(alpha * 0.7f) });
            DrawCircle((int)f->x1, (int)f->y1, (int)(coreR * 0.5f),
                       (Color){ 255, 245, 200, (unsigned char)alpha });
            // 新月弧光（兩道反向彎刀，往外掃出並旋轉）
            float arcR = 6.0f + 14.0f * ease;
            float spin = p * 1.4f;
            fx_arc(f->x1, f->y1, arcR, -0.4f + spin, 1.2f + spin, 3.0f,
                   (Color){ 255, 245, 210, (unsigned char)alpha });
            fx_arc(f->x1, f->y1, arcR * 0.7f, 2.6f - spin, 4.0f - spin, 2.5f,
                   (Color){ 255, 255, 255, (unsigned char)(alpha * 0.8f) });
            // 放射狀糖粒火花
            fx_sparks(f->x1, f->y1, p, (Color){ 255, 230, 150, 255 }, 8, 16.0f, i + 1);
            // 擴散命中環
            DrawCircleLines((int)f->x1, (int)f->y1, (int)(3.0f + 12.0f * ease),
                            (Color){ 255, 255, 255, (unsigned char)(alpha * 0.6f) });
        } else if (f->kind == FX_EXPLOSION) {
            // 爆炸（氣球死亡爆裂）：多層擴散環＋核心閃光＋放射火花＋星爆
            int alpha = (int)(245.0f * (1.0f - p));
            // 三層環（橙／黃／白，不同速率向外擴散）
            DrawCircleLines((int)f->x0, (int)f->y0, (int)(6.0f + 34.0f * ease),
                            (Color){ 255, 150, 50, (unsigned char)alpha });
            DrawCircleLines((int)f->x0, (int)f->y0, (int)(4.0f + 24.0f * ease),
                            (Color){ 255, 220, 120, (unsigned char)(alpha * 0.85f) });
            DrawCircleLines((int)f->x0, (int)f->y0, (int)(2.0f + 15.0f * ease),
                            (Color){ 255, 250, 220, (unsigned char)(alpha * 0.7f) });
            // 核心閃光
            float coreR = (1.0f - p) * 16.0f;
            DrawCircle((int)f->x0, (int)f->y0, (int)coreR,
                       (Color){ 255, 235, 160, (unsigned char)alpha });
            DrawCircle((int)f->x0, (int)f->y0, (int)(coreR * 0.5f),
                       (Color){ 255, 255, 255, (unsigned char)alpha });
            // 放射狀暖色火花＋星爆
            fx_sparks(f->x0, f->y0, p, (Color){ 255, 170, 60, 255 }, 12, 30.0f, i + 7);
            draw_star(f->x0, f->y0, 6.0f + 10.0f * ease,
                      (Color){ 255, 255, 255, (unsigned char)(alpha * 0.9f) });
        } else {
            // 投射物／塔反擊：漸層糖果球＋旋轉星光拖尾＋命中爆閃
            float px = f->x0 + (f->x1 - f->x0) * ease;
            float py = f->y0 + (f->y1 - f->y0) * ease;
            float r = (f->kind == FX_TOWER_SHOT) ? 8.0f : 5.5f;

            // 拖尾（身後四個淡色圓＋星光點）
            for (int k = 1; k <= 4; k++) {
                float tp = ease - k * 0.09f;
                if (tp < 0.0f) tp = 0.0f;
                float tx = f->x0 + (f->x1 - f->x0) * tp;
                float ty = f->y0 + (f->y1 - f->y0) * tp;
                int ta = (int)(110.0f / k);
                DrawCircle((int)tx, (int)ty, (int)(r * (1.0f - 0.2f * k)),
                           (Color){ tc.r, tc.g, tc.b, (unsigned char)ta });
                if (k % 2 == 0)
                    draw_star(tx, ty, 2.5f, (Color){ 255, 255, 255, (unsigned char)(ta + 40) });
            }
            // 主體：陣營色漸層糖果球（左下暗→右上亮）＋白邊＋高光
            DrawCircle((int)px, (int)py, (int)r, tc);
            DrawCircle((int)(px + r * 0.25f), (int)(py - r * 0.25f), (int)(r * 0.7f),
                       col_lighten(tc, 0.35f));
            DrawCircleLines((int)px, (int)py, (int)r, (Color){ 255, 255, 255, 220 });
            DrawCircle((int)(px - r * 0.3f), (int)(py - r * 0.35f), (int)(r * 0.32f),
                       (Color){ 255, 255, 255, 235 });
            // 飛行時繞球旋轉的星光
            float sa = GetTime() * 6.0f + i;
            draw_star(px + cosf(sa) * (r + 3.0f), py + sinf(sa) * (r + 3.0f), 2.2f,
                      (Color){ 255, 255, 255, 180 });

            // 抵達時的命中爆閃（最後 18%）：閃光核心＋命中環＋火花
            if (p > 0.82f) {
                float fp = (p - 0.82f) / 0.18f;
                int fa = (int)(220.0f * (1.0f - fp));
                DrawCircle((int)f->x1, (int)f->y1, (int)((1.0f - fp) * 9.0f),
                           (Color){ 255, 255, 255, (unsigned char)fa });
                DrawCircleLines((int)f->x1, (int)f->y1, (int)(3.0f + 11.0f * fp),
                                (Color){ 255, 255, 255, (unsigned char)fa });
                fx_sparks(f->x1, f->y1, fp, tc, 6, 12.0f, i + 3);
            }
        }
    }
}

// 前向宣告：場上單位與卡牌圖示共用像素造型（定義於本檔下方）
static void draw_card_map(CardType c, float cx, float cy, float s, unsigned char alpha);

void render_draw_unit(const Unit *u)
{
    if (!u->alive) return;
    float t = GetTime();

    // 攻擊擠壓：剛出手（attackTimer 接近滿）時放大一點
    float strike = (u->attackCooldown > 0.0f) ? u->attackTimer / u->attackCooldown : 0.0f;
    float punch = (strike > 0.85f) ? 1.15f : 1.0f;

    float r = u->radius * punch;
    if (u->card == CARD_GIANT) r *= 1.35f;

    // 飛行陰影＋浮空偏移（地面單位也有柔和腳影）
    float lift = u->flying ? (5.0f + sinf(t * 5.0f + u->x * 0.1f) * 1.5f) : 0.0f;
    if (!u->hidden) {
        float shY = u->y + (u->flying ? 0.5f * TILE_PX : r * 0.8f);
        float shK = u->flying ? 0.75f : 1.0f;
        draw_soft_shadow(u->x, shY, r * 1.15f * shK, r * 0.40f * shK);
    }

    float cx = u->x, cy = u->y - lift;

    //  idle 浮動
    if (!u->flying) cy += sinf(t * 4.0f + (u->x + u->y) * 0.05f) * 0.8f;

    // 電塔隱藏：半透明幽靈（敵人進入範圍前），只畫極淡腳底環
    float ga = u->hidden ? 0.30f : 1.0f;
    if (u->hidden) {
        Color gc = team_color(u->team);
        DrawEllipseLines((int)cx, (int)(u->y + r * 0.9f), (int)(r * 1.25f), (int)(r * 0.5f),
                         (Color){ gc.r, gc.g, gc.b, 70 });
    } else {
        draw_team_ring(cx, u->y, r, u->team);
    }

    // 陣營輪廓：白底＋粗色環，先畫讓像素角色蓋住環身、只露出外圈
    // （隱藏時不畫，維持潛行效果）
    if (!u->hidden) {
        Color tc = team_color(u->team);
        DrawCircleLines((int)cx, (int)cy, (int)(r + 3.5f), (Color){ 255, 255, 255, 230 });
        DrawCircleLines((int)cx, (int)cy, (int)(r + 2.5f), tc);
        DrawCircleLines((int)cx, (int)cy, (int)(r + 1.5f), tc);
    }

    // 像素風造型：與卡牌圖示共用同一張 16x16 像素圖（含建築）
    unsigned char pa = (unsigned char)(255.0f * ga);
    draw_card_map(u->card, cx, cy, r, pa);

    // 血條（隱藏時不顯示，維持潛行效果）
    if (!u->hidden) {
        Color tc = team_color(u->team);
        float ratio = u->hp / u->maxHp;
        int bw = (int)(r * 2), bh = 3;
        int bx = (int)cx - r, by = (int)(cy - r) - bh - 3;
        DrawRectangle(bx, by, bw, bh, (Color){ 40, 30, 25, 200 });
        DrawRectangleLines(bx - 1, by - 1, bw + 2, bh + 2, tc);
        Color hpFill;
        if (u->team == TEAM_ENEMY) {
            // 敵方：紅色血條（亮紅→暗紅，依剩餘血量）
            hpFill = ratio > 0.5f  ? (Color){ 255, 80, 80, 255 }
                  : ratio > 0.25f ? (Color){ 220, 50, 50, 255 }
                                  : (Color){ 170, 30, 30, 255 };
        } else {
            // 我方：綠→黃→紅
            hpFill = ratio > 0.5f  ? (Color){ 110, 220, 110, 255 }
                  : ratio > 0.25f ? (Color){ 255, 180, 60, 255 }
                                  : (Color){ 240, 80, 80, 255 };
        }
        DrawRectangle(bx, by, (int)(bw * ratio), bh, hpFill);
    }

    // 部署延遲指示：縮小中的光環（越接近可行動越小、越亮），
    // 讓玩家看懂「單位剛放下、還沒開始行動」。
    if (u->deployTimer > 0.0f) {
        float prog = u->deployTimer / DEPLOY_DELAY;   // 1 → 0（交錯生成可能 >1）
        if (prog > 1.0f) prog = 1.0f;
        float ringR = r + 4.0f + prog * 10.0f;
        Color tc = team_color(u->team);
        int alpha = (int)(110 + 110 * (1.0f - prog));
        DrawCircleLines((int)cx, (int)cy, (int)ringR, (Color){ tc.r, tc.g, tc.b, alpha });
        DrawCircleLines((int)cx, (int)cy, (int)(ringR - 2.0f), (Color){ 255, 255, 255, alpha / 2 });
    }
}

// ============================================================
// M3d：卡牌 / UI（糖果風卡框、圖示、聖水藥水管、皇冠計數）
// ============================================================

// 小皇冠圖示（x,y 左上、s 寬）
static void draw_crown_icon(float x, float y, float s, Color c, Color cd)
{
    DrawRectangle((int)x, (int)(y + s * 0.55f), (int)s, (int)(s * 0.4f), c);
    DrawRectangleLines((int)x, (int)(y + s * 0.55f), (int)s, (int)(s * 0.4f), cd);
    for (int i = 0; i < 3; i++) {
        float px = x + s * (0.08f + i * 0.31f);
        DrawTriangle((Vector2){ px,             y + s * 0.6f },
                     (Vector2){ px + s * 0.28f, y + s * 0.6f },
                     (Vector2){ px + s * 0.14f, y }, c);
    }
    DrawCircle((int)(x + s * 0.5f), (int)(y + s * 0.75f), (int)(s * 0.12f), cd);
}

// ============================================================
// 像素圖馬賽克渲染器：16x16 網格＋共用調色盤
// 每個字元對應一種顏色，'.' 與 '\0' 視為透明
// ============================================================
typedef struct { char ch; Color col; } PxKey;

static const Color PIX_OUTLINE = { 24, 20, 28, 255 };

// 共用調色盤：K=黑描邊、W/w/G/g=白灰階、A=銀色刀刃、Y=黃、O=橙、
// F=焰黃、R/r=紅、P/p=粉、B/b=棕、N/n=綠、T/t=青、C/c=藍、
// S/s=膚色、M/m=鋼藍、V/v=紫、E/e=骨白、D=深-navy
static const PxKey PIX_BASE[] = {
    { 'K', PIX_OUTLINE },
    { 'W', { 246, 246, 240, 255 } },
    { 'w', { 200, 206, 216, 255 } },
    { 'G', { 150, 156, 168, 255 } },
    { 'g', {  98, 104, 116, 255 } },
    { 'A', { 206, 211, 221, 255 } },
    { 'Y', { 255, 214,  80, 255 } },
    { 'O', { 255, 140,  50, 255 } },
    { 'F', { 255, 198,  72, 255 } },
    { 'R', { 222,  72,  60, 255 } },
    { 'r', { 150,  42,  40, 255 } },
    { 'P', { 255, 140, 165, 255 } },
    { 'p', { 200,  75, 105, 255 } },
    { 'B', { 148,  96,  52, 255 } },
    { 'b', {  92,  58,  30, 255 } },
    { 'N', { 110, 196,  76, 255 } },
    { 'n', {  62, 142,  46, 255 } },
    { 'T', {  92, 202, 192, 255 } },
    { 't', {  46, 142, 132, 255 } },
    { 'C', { 130, 224, 255, 255 } },
    { 'c', {  60, 160, 220, 255 } },
    { 'S', { 234, 180, 122, 255 } },
    { 's', { 176, 122,  72, 255 } },
    { 'M', {  72,  92, 142, 255 } },
    { 'm', {  42,  56,  96, 255 } },
    { 'V', {  96,  74, 146, 255 } },
    { 'v', {  62,  46, 100, 255 } },
    { 'E', { 240, 235, 220, 255 } },
    { 'e', { 168, 158, 138, 255 } },
    { 'D', {  56,  62,  76, 255 } },
};

// 以 16x16 像素圖在 (cx,cy) 畫出圖示，s 為半徑；alpha 為整體不透明度
static void draw_pixel_map(const char *const *map, float cx, float cy, float s,
                           unsigned char alpha)
{
    float cell = (2.0f * s) / 16.0f;
    float x0 = cx - s, y0 = cy - s;
    for (int row = 0; row < 16; row++) {
        const char *line = map[row];
        for (int col = 0; col < 16; col++) {
            char ch = line[col];
            if (ch == '.' || ch == '\0') continue;
            Color col4 = PIX_OUTLINE;
            bool found = false;
            for (int i = 0; i < (int)(sizeof(PIX_BASE) / sizeof(PIX_BASE[0])); i++) {
                if (PIX_BASE[i].ch == ch) { col4 = PIX_BASE[i].col; found = true; break; }
            }
            if (!found) continue;
            col4.a = (unsigned char)((int)col4.a * alpha / 255);
            DrawRectangle((int)(x0 + col * cell), (int)(y0 + row * cell),
                          (int)(cell + 0.6f), (int)(cell + 0.6f), col4);
        }
    }
}

// 卡牌像素圖繪製（卡牌圖示與場上單位共用）；alpha 為整體不透明度
static void draw_card_map(CardType c, float cx, float cy, float s, unsigned char alpha)
{
    switch (c) {
    case CARD_SKELETONS: {  // 骷髏： Skull + 交叉骨
        static const char *map[] = {
            "................",
            "....KKKKKKKK....",
            "...KEEEEEEEEK...",
            "...KEEEEEEEEK...",
            "...KEKKEEKKEK...",
            "...KEKKEEKKEK...",
            "...KEEEKKEEEK...",
            "....KEKEEKEK....",
            "EE............EE",
            "..EE........EE..",
            "....EE....EE....",
            "......EEEE......",
            "......EEEE......",
            "....EE....EE....",
            "..EE........EE..",
            "EE............EE",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_KNIGHT: {     // 騎士：灰盔＋黃面罩邊＋橙圍巾
        static const char *map[] = {
            "................",
            ".....KKKKKK.....",
            "....KGGGGGGK....",
            "...KGwwwwwwGK...",
            "...KGGGGGGGGK...",
            "...KGYKKKKYGK...",
            "...KGYKKKKYGK...",
            "...KGGGGGGGGK...",
            "....KOOOOOOK....",
            "....KOOOOOOK....",
            "...KGGGGGGGGK...",
            "..KGgGGGGGGgGK..",
            "..KGgGGGGGGgGK..",
            "..KGGGGGGGGGGK..",
            "..KKKKKKKKKKKK..",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_ARCHERS: {    // 弓箭手：綠兜帽＋弓
        static const char *map[] = {
            "................",
            ".....KKKK...B...",
            "....KNNNNK..B...",
            "...KNnnnnNK.B...",
            "...KNKSSKNKB....",
            "...KNKSKKNB.....",
            "...KNSSSSNB.....",
            "....KNNNNK.B....",
            "...KNNNNNNKB....",
            "..KNNNNNNNNB....",
            "..KNNKKKKNNB....",
            "..KNNK..KNNB....",
            "..KNNK..KNNB....",
            "..KKKK..KKKB....",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_GOBLINS: {    // 哥布林：綠臉＋尖耳＋怒眼
        static const char *map[] = {
            "................",
            ".K............K.",
            ".KN..........NK.",
            "..KNN......NNK..",
            "...KNNNNNNNNK...",
            "...KNnNNNNnNK...",
            "...KNKNNNNKNK...",
            "...KNKNNNNKNK...",
            "...KNNKKKKNNK...",
            "...KNnKKKKnNK...",
            "....KNNNNNNK....",
            "....KNKKKNK.....",
            ".....KKKKK......",
            "................",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_CANNON: {     // 加農砲：鐵炮管＋木底座＋輪
        static const char *map[] = {
            "................",
            "................",
            ".......KKKK.....",
            "......KggggK....",
            "......KgGGgK....",
            "......KgGGgK....",
            ".....KKggggKK...",
            "....KbbbbbbbbK..",
            "...KBbBBBBBbBK..",
            "...KBbBBBBBbBK..",
            "...KbbbbbbbbkK..",
            "...KKK....KKK...",
            "..KGGK....KGGK..",
            "..KGgK....KGgK..",
            "..KGGK....KGGK..",
            "...KK......KK...",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_GIANT: {      // 巨人：光頭＋大鬍子＋怒眼
        static const char *map[] = {
            "................",
            ".....KKKKKK.....",
            "....KSSSSSSK....",
            "...KSSSSSSSSK...",
            "...KSKSSSSKSK...",
            "...KSSSSSSSSK...",
            "...KSSbbbbSSK...",
            "...KSbbbbbbSK...",
            "...KSbbbbbbSK...",
            "....KbbbbbbK....",
            "...KSSSSSSSSK...",
            "..KSsSSSSSSsSK..",
            "..KSsSSSSSSsSK..",
            "..KSSSSSSSSSSK..",
            "..KKKKKKKKKKKK..",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_FIREBALL: {   // 火球：橙紅球＋火焰
        static const char *map[] = {
            "................",
            ".......FF.......",
            "......FFFF......",
            ".....FFOOFF.....",
            "....FOOOOOOF....",
            "...FOOORROOOF...",
            "...FOORRRROOF...",
            "...FOORRRROOF...",
            "...FOOORROOOF...",
            "....FOOOOOOF....",
            ".....FOOOOF.....",
            "......FOOF......",
            ".......FF.......",
            "................",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_ARROWS: {     // 箭雨：三支斜箭
        static const char *map[] = {
            "................",
            ".A..........A...",
            ".AA........AA...",
            "..AA......AA....",
            "...AA....AA.....",
            "....AA..AA......",
            ".....AAAA.......",
            "......AA........",
            ".....B..B.......",
            ".....B..B.......",
            ".....B..B.......",
            ".....B..B.......",
            ".....B..B.......",
            "................",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_TESLA: {      // 電塔：線圈塔＋頂部電球
        static const char *map[] = {
            "................",
            ".......CC.......",
            "......CCCC......",
            "......CCCC......",
            ".......CC.......",
            "......KYYK......",
            ".....KYCCYK.....",
            "......KYYK......",
            ".......KK.......",
            "......KGGK......",
            "......KGGK......",
            ".....KGggGK.....",
            ".....KGGGGK.....",
            "....KGGGGGGK....",
            "....KKKKKKKK....",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_BABY_DRAGON: { // 幼龍：青綠身＋翅＋小角
        static const char *map[] = {
            "................",
            ".K............K.",
            ".KK..........KK.",
            "..KTT......TTK..",
            "..KTTT....TTTK..",
            "...KTTTTTTTTK...",
            "...KTKTTTTKTK...",
            "...KTTTTTTTTK...",
            "...KTTKKKKTTK...",
            "....KTTTTTTK....",
            "....KTTTTTTK....",
            ".....KTTTTK.....",
            "......KKKK......",
            "................",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_VALKYRIE: {   // 女武神：紅羽盔＋雙斧
        static const char *map[] = {
            ".......RR.......",
            ".......RR.......",
            ".....KKRRKK.....",
            "....KGwRRwGK....",
            "...KGwwwwwwGK...",
            "...KGGGGGGGGK...",
            "...KGYKKKKYGK...",
            "...KGGGGGGGGK...",
            "....KPPPPPPK....",
            "...KPPPPPPPPK...",
            "..KPPPPPPPPPPK..",
            "..KPPKKKKPPPK...",
            "..KPPK..KPPPK...",
            "..KKKK..KKKKK...",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_ROCKET: {     // 火箭：白糖身＋紅鼻錐＋尾翼＋火焰
        static const char *map[] = {
            ".......RR.......",
            "......KRRK......",
            "......KWWK......",
            "......KWWK......",
            "......KWWK......",
            ".....KKWWKK.....",
            "....KRRWWRRK....",
            "...KRRRWWRRRK...",
            "...KRRWWWWRRK...",
            "...KWWWWWWWWK...",
            "....KWWWWWWK....",
            "....KWWWWWWK....",
            ".....KFFFFK.....",
            "......KFFK......",
            ".......FF.......",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_ZAP: {        // 電擊：紫底＋黃閃電
        static const char *map[] = {
            "................",
            ".....vvvvvv.....",
            "....vVVVVVVv....",
            "...vVVYYYYVVv...",
            "...vVYYYYYYVv...",
            "...vVYYKKYYVv...",
            "...vVYKKYYYVv...",
            "...vVKKYYYYVv...",
            "...vVYYYYKKVv...",
            "...vVYYYYYYVv...",
            "...vVVYYYYVVv...",
            "....vVVVVVVv....",
            ".....vvvvvv.....",
            "................",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_HOG_RIDER: {  // 飛斧騎士：豬＋騎士＋斧
        static const char *map[] = {
            "..........KK....",
            ".........KAAK...",
            ".........KAAK...",
            "....KKKKKAAK....",
            "...KSSSSSK......",
            "...KSKSKSK......",
            "...KSSSSSK......",
            "....KOOOK.......",
            "..KKBBBBBKK.....",
            ".KBBBBBBBBBK....",
            ".KBbBBBBBbBK....",
            ".KBBBBBBBBBK....",
            "..KK.KK.KK.K....",
            ".....KK.KK......",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_MINI_PEKKA: { // 迷你皮卡：深藍甲＋獨眼＋大劍
        static const char *map[] = {
            "............KA..",
            "...........KAAK.",
            "...........KAAK.",
            ".....KKKKK.KAAK.",
            "....KMMMMKK.AAK.",
            "....KMmmMMK.AAK.",
            "....KMYmYMK.AAK.",
            "....KMmmMMK.AAK.",
            "....KMMMMMK.AAK.",
            "...KMMMMMMMKAK..",
            "...KMKKKKKMK....",
            "...KMK...KMK....",
            "...KKK...KKK....",
            "................",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_MUSKETEER: {  // 火槍手：氈帽＋羽毛＋長槍
        static const char *map[] = {
            ".......RP.......",
            "......KMMMK.....",
            ".....KMMMMMK....",
            ".....KMMMPMK....",
            "....KKKKKKKK....",
            "....KSSSSSSK....",
            "....KSKSSKSK....",
            "....KSSSSSSK....",
            ".....KSSSSK.....",
            "....KWWWWWWK....",
            "...KWWWWWWWWK...",
            "...KWWKKKKWWK...",
            "...KWWK..KWWK...",
            "...KKKK..KKKK...",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_BALLOON: {    // 氣球：紅球＋吊籃＋火焰
        static const char *map[] = {
            ".......FF.......",
            "......KRRK......",
            ".....KRRRRK.....",
            "....KRRRRRRK....",
            "...KRRRRRRRRK...",
            "...KRRRRRRRRK...",
            "...KRRRRRRRRK...",
            "....KRRRRRRK....",
            ".....KRRRRK.....",
            "......KRRK......",
            ".......KK.......",
            "......KBbK......",
            "......KBbK......",
            "......KKKK......",
            "................",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    case CARD_GOBLIN_BARREL: { // 哥布林滾桶：木桶＋箍環＋桶上綠頭
        static const char *map[] = {
            "................",
            ".K............K.",
            ".KN..........NK.",
            "..KNN......NNK..",
            "...KNNNNNNNNK...",
            "...KNKNNNNKNK...",
            "...KNNKKKKNNK...",
            "....KNNNNNNK....",
            ".....KKKKKK.....",
            "...KBBBBBBBK....",
            "...KGGGGGGGK....",
            "...KBbBBBbBK....",
            "...KGGGGGGGK....",
            "...KBBBBBBBK....",
            "....KKKKKKK.....",
            "................",
        };
        draw_pixel_map(map, cx, cy, s, alpha);
        break;
    }
    default:
        DrawCircle((int)cx, (int)cy, (int)s, (Color){ 200, 180, 220, 255 });
        break;
    }
}

// 卡牌圖示公開入口（完全不透光）
void render_draw_card_icon(CardType c, float cx, float cy, float s)
{
    draw_card_map(c, cx, cy, s, 255);
}

// 卡牌底色（每張卡一個糖果色）
static Color card_bg_color(CardType c)
{
    switch (c) {
    case CARD_SKELETONS: return (Color){ 235, 230, 220, 255 };  // 棉花糖白
    case CARD_GOBLINS:   return (Color){ 200, 235, 170, 255 };  // 青蘋果
    case CARD_ZAP:       return (Color){ 255, 240, 190, 255 };  // 檸檬黃
    case CARD_KNIGHT:    return (Color){ 200, 170, 140, 255 };  // 牛奶巧克力
    case CARD_ARCHERS:   return (Color){ 190, 235, 200, 255 };  // 薄荷綠
    case CARD_CANNON:    return (Color){ 215, 195, 170, 255 };  // 木頭棕
    case CARD_ARROWS:    return (Color){ 210, 225, 245, 255 };  // 藍莓
    case CARD_GOBLIN_BARREL: return (Color){ 230, 205, 165, 255 }; // 桶木棕
    case CARD_TESLA:     return (Color){ 200, 225, 240, 255 };  // 電光藍
    case CARD_MUSKETEER: return (Color){ 240, 238, 228, 255 };  // 火槍手乳白
    case CARD_VALKYRIE:  return (Color){ 255, 222, 230, 255 };  // 草莓奶
    case CARD_MINI_PEKKA: return (Color){ 200, 210, 235, 255 }; // 鐵灰藍
    case CARD_HOG_RIDER: return (Color){ 245, 220, 190, 255 };  // 古銅
    case CARD_FIREBALL:  return (Color){ 255, 200, 170, 255 };  // 蜜桃橙
    case CARD_BABY_DRAGON: return (Color){ 205, 240, 235, 255 }; // 薄荷青
    case CARD_GIANT:     return (Color){ 245, 215, 170, 255 };  // 焦糖
    case CARD_BALLOON:   return (Color){ 255, 210, 210, 255 };  // 氣球紅
    case CARD_ROCKET:    return (Color){ 246, 243, 233, 255 };  // 方糖白
    default:             return (Color){ 230, 225, 235, 255 };
    }
}

// 聖水滴徽章（紫水滴＋數字）
static void draw_elixir_drop(float cx, float cy, float r, int elixir)
{
    Color purple = { 168, 80, 220, 255 };
    Color dark   = { 110, 40, 160, 255 };
    // 水滴：上半圓＋下三角
    DrawCircle((int)cx, (int)(cy + r * 0.2f), (int)r, purple);
    DrawTriangle((Vector2){ cx - r * 0.95f, cy + r * 0.1f },
                 (Vector2){ cx + r * 0.95f, cy + r * 0.1f },
                 (Vector2){ cx, cy - r * 1.5f }, purple);
    DrawCircleLines((int)cx, (int)(cy + r * 0.2f), (int)r, dark);
    // 高光
    DrawCircle((int)(cx - r * 0.35f), (int)(cy - r * 0.1f), (int)(r * 0.25f),
               (Color){ 230, 190, 255, 200 });
    // 數字
    DrawText(TextFormat("%d", elixir), (int)cx - 4, (int)cy - 7, 16, WHITE);
}

// 單張卡牌：糖果卡框＋圖示＋聖水徽章＋名稱（名稱畫在卡上方）
void render_draw_card(float x, float y, float w, float h,
                      CardType c, int elixir, bool affordable, bool selected)
{
    const CardDef *def = card_get(c);
    Color bg = card_bg_color(c);

    // 選取時卡牌上浮 4px＋金色光暈
    float lift = selected ? 4.0f : 0.0f;
    y -= lift;

    if (selected) {
        DrawRectangle((int)x - 3, (int)y - 3, (int)w + 6, (int)h + 6,
                      (Color){ 255, 215, 80, 90 });
    }

    // 卡底（巧克力外框＋糖果內底）
    DrawRectangle((int)x - 2, (int)y - 2, (int)w + 4, (int)h + 4,
                  (Color){ 90, 55, 30, 255 });
    DrawRectangle((int)x, (int)y, (int)w, (int)h, bg);

    // 內側糖霜高光條
    DrawRectangle((int)x + 3, (int)y + 3, (int)w - 6, 5,
                  (Color){ 255, 255, 255, 110 });

    // 圖示（卡面中央偏上）
    float iconR = w * 0.28f;
    render_draw_card_icon(c, x + w * 0.5f, y + h * 0.42f, iconR);

    // 名稱（卡上方，深巧克力色；超寬自動縮小，M5b 長卡名；在地化）
    if (def) {
        const char *nm = lang_card_name((int)c);
        int fs = lang_is_zh() ? 16 : 14;   // 中文卡名放大以提升可讀性
        int tw = lang_measure_text(nm, fs);
        if (tw > (int)w + 8) {
            fs = lang_is_zh() ? 13 : 11;
            tw = lang_measure_text(nm, fs);
        }
        lang_draw_text(nm, (int)(x + w * 0.5f - tw * 0.5f), (int)y - 18, fs,
                 (Color){ 80, 45, 25, 255 });
    }

    // 聖水滴徽章（右下角）
    draw_elixir_drop(x + w - 14, y + h - 14, 11, elixir);

    // 聖水不足：蓋半透明巧克力＋鎖頭提示
    if (!affordable) {
        DrawRectangle((int)x, (int)y, (int)w, (int)h,
                      (Color){ 60, 35, 20, 130 });
    }

    // 選取框：金色粗邊
    if (selected) {
        DrawRectangleLines((int)x - 3, (int)y - 3, (int)w + 6, (int)h + 6,
                           (Color){ 255, 200, 60, 255 });
        DrawRectangleLines((int)x - 4, (int)y - 4, (int)w + 8, (int)h + 8,
                           (Color){ 255, 230, 140, 160 });
    }
}

// 聖水藥水管（直向）：玻璃管＋紫色藥水＋刻度＋數字
void render_draw_elixir(float x, float y, float w, float h, float elixir, float max)
{
    Color frame = { 90, 55, 30, 255 };     // 巧克力管框
    Color liquid = { 178, 90, 230, 255 };  // 聖水紫
    Color liquidHi = { 220, 160, 255, 200 };

    // 管底（圓角感：上下各加圓）
    DrawRectangle((int)x - 3, (int)y - 3, (int)w + 6, (int)h + 6, frame);
    DrawRectangle((int)x, (int)y, (int)w, (int)h, (Color){ 45, 28, 18, 255 });

    // 藥水填充（由下往上）
    float ratio = max > 0 ? elixir / max : 0;
    if (ratio < 0) ratio = 0;
    if (ratio > 1) ratio = 1;
    float fillH = h * ratio;
    DrawRectangle((int)x + 2, (int)(y + h - fillH), (int)w - 4, (int)fillH, liquid);
    // 液面高光
    if (fillH > 4)
        DrawRectangle((int)x + 3, (int)(y + h - fillH), (int)w - 6, 3, liquidHi);
    // 玻璃反光條
    DrawRectangle((int)x + 3, (int)y + 4, 3, (int)h - 8,
                  (Color){ 255, 255, 255, 40 });

    // 刻度：每 1 聖水一條
    for (int i = 1; i < (int)max; i++) {
        float sy = y + h - h * ((float)i / max);
        DrawRectangle((int)x, (int)sy, (int)w, 1, (Color){ 255, 255, 255, 60 });
    }

    // 數字（管下方）
    DrawText(TextFormat("%.0f", elixir), (int)(x + w * 0.5f) - 8, (int)(y + h + 6),
             20, (Color){ 80, 45, 25, 255 });
    // 標籤（管上方）
    const char *label = "ELIXIR";
    int tw = MeasureText(label, 14);
    DrawText(label, (int)(x + w * 0.5f - tw * 0.5f), (int)y - 20, 14,
             (Color){ 80, 45, 25, 255 });
}

// 皇冠計數：label＋金色皇冠列＋數字
void render_draw_crowns(int x, int y, int crowns, const char *label)
{
    Color gold = { 255, 200, 60, 255 };
    Color goldDark = { 180, 120, 20, 255 };

    // 標籤
    lang_draw_text(label, x, y, 14, (Color){ 80, 45, 25, 255 });

    // 皇冠列（最多畫 3 顆，空位畫灰色）
    float cs = 16;  // 皇冠寬
    for (int i = 0; i < 3; i++) {
        float cx = x + i * (cs + 6);
        float cy = y + 20;
        if (i < crowns) {
            draw_crown_icon(cx, cy, cs, gold, goldDark);
        } else {
            draw_crown_icon(cx, cy, cs, (Color){ 120, 110, 100, 120 },
                            (Color){ 80, 75, 70, 120 });
        }
    }

    // 數字
    DrawText(TextFormat("%d", crowns), x + 3 * (cs + 6) + 6, y + 20, 18,
             (Color){ 80, 45, 25, 255 });
}

// ============================================================
// M3e：粒子系統（部署火花、火球爆炸、箭雨）
// 純視覺狀態，不寫入 GameState。
// ============================================================
#define MAX_PARTICLES 320

typedef struct {
    float x, y, vx, vy;
    float life, maxLife;
    float size;        // 點/星半徑；環=目標半徑
    Color color;
    int   kind;        // 0=圓點 1=星星 2=箭 3=擴散環
    bool  active;
} Particle;

static Particle g_particles[MAX_PARTICLES];

// 火箭飛行彈體：從發射點飛向目標，抵達後爆炸（呼叫 render_spawn_rocket）
#define MAX_ROCKETS 8
typedef struct {
    float fromX, fromY, toX, toY;
    float t, duration, radius;   // t: 0→1 飛行進度
    bool  active;
} RocketShot;

static RocketShot g_rockets[MAX_ROCKETS];

static Particle *particle_alloc(void)
{
    for (int i = 0; i < MAX_PARTICLES; i++)
        if (!g_particles[i].active) return &g_particles[i];
    return NULL;
}

static Color fade(Color c, int a)
{
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    c.a = (unsigned char)a;
    return c;
}

void render_clear_particles(void)
{
    for (int i = 0; i < MAX_PARTICLES; i++) g_particles[i].active = false;
    for (int i = 0; i < MAX_ROCKETS; i++) g_rockets[i].active = false;
}

void render_update_particles(float dt)
{
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &g_particles[i];
        if (!p->active) continue;
        p->life -= dt;
        if (p->life <= 0) { p->active = false; continue; }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        if (p->kind == 0 || p->kind == 1) p->vy += 90 * dt;  // 點/星帶輕重力
    }

    // 火箭彈體：沿直線飛行、尾部灑糖粒尾煙；抵達目標 → 爆炸
    for (int i = 0; i < MAX_ROCKETS; i++) {
        RocketShot *r = &g_rockets[i];
        if (!r->active) continue;
        r->t += dt / r->duration;
        if (r->t >= 1.0f) {
            r->active = false;
            render_spawn_rocket(r->toX, r->toY, r->radius);   // 抵達 → 爆炸特效
            continue;
        }
        float x = r->fromX + (r->toX - r->fromX) * r->t;
        float y = r->fromY + (r->toY - r->fromY) * r->t;
        Particle *p = particle_alloc();   // 尾煙（橙/糖白小圓點）
        if (p) {
            p->x = x; p->y = y;
            p->vx = (candy_hash(i, (int)(r->t * 97), 31) - 0.5f) * 36;
            p->vy = 18 + candy_hash(i, 2, 37) * 34;
            p->maxLife = p->life = 0.22f + candy_hash(i, 3, 41) * 0.16f;
            p->size = 2 + candy_hash(i, 4, 43) * 2.5f;
            p->color = (candy_hash(i, 5, 47) > 0.5f)
                     ? (Color){ 255, 185, 85, 255 }    // 橘色火焰
                     : (Color){ 255, 240, 230, 255 };  // 糖白煙
            p->kind = 0;
            p->active = true;
        }
    }
}

// 部署火花：糖果色圓點＋星星向外彈開＋一個擴散環
void render_spawn_deploy(float x, float y, Color c)
{
    for (int i = 0; i < 14; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float a  = 6.2832f * i / 14.0f + candy_hash(i, (int)x, 7) * 0.6f;
        float sp = 60 + candy_hash(i, (int)y, 13) * 90;
        p->x = x; p->y = y;
        p->vx = cosf(a) * sp;
        p->vy = sinf(a) * sp - 30;
        p->maxLife = p->life = 0.45f + candy_hash(i, 3, 17) * 0.3f;
        p->size = 2 + candy_hash(i, 5, 23) * 3;
        p->color = (i % 3 == 0) ? (Color){ 255, 255, 255, 255 } : c;
        p->kind = (i % 2 == 0) ? 1 : 0;
        p->active = true;
    }
    Particle *p = particle_alloc();   // 擴散環
    if (p) {
        p->x = x; p->y = y; p->vx = p->vy = 0;
        p->maxLife = p->life = 0.4f;
        p->size = 42; p->color = c; p->kind = 3;
        p->active = true;
    }
}

// 火球爆炸：大擴散環＋火焰粒子（橙/黃/紅）
void render_spawn_fireball(float x, float y, float radius)
{
    static const Color FLAME[3] = {
        { 255, 120, 40, 255 }, { 255, 200, 80, 255 }, { 230, 60, 40, 255 }
    };
    for (int i = 0; i < 22; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float a  = 6.2832f * candy_hash(i, (int)x, 29);
        float sp = radius * (1.2f + candy_hash(i, (int)y, 31) * 1.6f);
        p->x = x; p->y = y;
        p->vx = cosf(a) * sp;
        p->vy = sinf(a) * sp;
        p->maxLife = p->life = 0.35f + candy_hash(i, 1, 37) * 0.3f;
        p->size = 3 + candy_hash(i, 2, 41) * 4;
        p->color = FLAME[i % 3];
        p->kind = (i % 4 == 0) ? 1 : 0;
        p->active = true;
    }
    Particle *p = particle_alloc();   // 主環
    if (p) {
        p->x = x; p->y = y; p->vx = p->vy = 0;
        p->maxLife = p->life = 0.4f;
        p->size = radius; p->color = (Color){ 255, 140, 50, 255 };
        p->kind = 3;
        p->active = true;
    }
    Particle *p2 = particle_alloc();  // 內環（白熱）
    if (p2) {
        p2->x = x; p2->y = y; p2->vx = p2->vy = 0;
        p2->maxLife = p2->life = 0.3f;
        p2->size = radius * 0.6f; p2->color = (Color){ 255, 230, 160, 255 };
        p2->kind = 3;
        p2->active = true;
    }
}

// 箭雨：範圍內隨機落點，箭從上方落下
void render_spawn_arrows(float x, float y, float radius)
{
    for (int i = 0; i < 16; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float a = 6.2832f * candy_hash(i, (int)x, 43);
        float r = radius * sqrtf(candy_hash(i, (int)y, 47));
        float vy = 340 + candy_hash(i, 1, 53) * 80;
        p->x = x + cosf(a) * r;
        p->y = y - 100 - candy_hash(i, 2, 59) * 50;
        p->vx = 0; p->vy = vy;
        p->maxLife = p->life = (100 + candy_hash(i, 3, 61) * 40) / vy + 0.15f;
        p->size = 10;
        p->color = (Color){ 140, 90, 40, 255 };
        p->kind = 2;
        p->active = true;
    }
    // 落點塵環
    Particle *p = particle_alloc();
    if (p) {
        p->x = x; p->y = y; p->vx = p->vy = 0;
        p->maxLife = p->life = 0.35f;
        p->size = radius; p->color = (Color){ 200, 205, 215, 255 };
        p->kind = 3;
        p->active = true;
    }
}

// M5a 電擊糖：黃色電環＋快速短命火花（電擊感）
void render_spawn_zap(float x, float y, float radius)
{
    for (int i = 0; i < 12; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float a  = 6.2832f * candy_hash(i, (int)x, 97);
        float sp = radius * (1.5f + candy_hash(i, (int)y, 101) * 2.0f);
        p->x = x; p->y = y;
        p->vx = cosf(a) * sp;
        p->vy = sinf(a) * sp;
        p->maxLife = p->life = 0.18f + candy_hash(i, 1, 103) * 0.12f;  // 短促
        p->size = 2 + candy_hash(i, 2, 107) * 2;
        p->color = (i % 2 == 0) ? (Color){ 255, 235, 120, 255 }
                                : (Color){ 255, 255, 255, 255 };
        p->kind = (i % 3 == 0) ? 1 : 0;
        p->active = true;
    }
    Particle *p = particle_alloc();   // 主電環（黃）
    if (p) {
        p->x = x; p->y = y; p->vx = p->vy = 0;
        p->maxLife = p->life = 0.25f;
        p->size = radius; p->color = (Color){ 255, 220, 60, 255 };
        p->kind = 3;
        p->active = true;
    }
    Particle *p2 = particle_alloc();  // 內環（白熱）
    if (p2) {
        p2->x = x; p2->y = y; p2->vx = p2->vy = 0;
        p2->maxLife = p2->life = 0.18f;
        p2->size = radius * 0.55f; p2->color = (Color){ 255, 255, 220, 255 };
        p2->kind = 3;
        p2->active = true;
    }
}

// 火箭發射：從 (fromX,fromY) 飛向 (toX,toY)，抵達後才爆炸。
// 發射點通常是我方/敵方國王塔頂；飛行時間隨距離增加。
void render_launch_rocket(float fromX, float fromY, float toX, float toY, float radius)
{
    for (int i = 0; i < MAX_ROCKETS; i++) {
        if (g_rockets[i].active) continue;
        RocketShot *r = &g_rockets[i];
        r->fromX = fromX; r->fromY = fromY;
        r->toX = toX;     r->toY = toY;
        float dx = toX - fromX, dy = toY - fromY;
        float dist = sqrtf(dx * dx + dy * dy);
        r->duration = 0.35f + dist / 900.0f;   // 越遠飛越久
        r->t = 0.0f;
        r->radius = radius;
        r->active = true;
        break;
    }
    // 發射口煙環（粉紅擴散環）
    Particle *p = particle_alloc();
    if (p) {
        p->x = fromX; p->y = fromY; p->vx = p->vy = 0;
        p->maxLife = p->life = 0.3f;
        p->size = 16; p->color = (Color){ 255, 200, 210, 255 };
        p->kind = 3;
        p->active = true;
    }
}

// M5a 方糖火箭：白色糖粒爆炸＋粉紅環（與火球區隔）
void render_spawn_rocket(float x, float y, float radius)
{
    static const Color SUGAR[3] = {
        { 250, 248, 240, 255 }, { 255, 210, 220, 255 }, { 255, 255, 255, 255 }
    };
    for (int i = 0; i < 20; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float a  = 6.2832f * candy_hash(i, (int)x, 109);
        float sp = radius * (1.0f + candy_hash(i, (int)y, 113) * 1.4f);
        p->x = x; p->y = y;
        p->vx = cosf(a) * sp;
        p->vy = sinf(a) * sp - 20;
        p->maxLife = p->life = 0.4f + candy_hash(i, 1, 127) * 0.3f;
        p->size = 2 + candy_hash(i, 2, 131) * 4;
        p->color = SUGAR[i % 3];
        p->kind = (i % 4 == 0) ? 1 : 0;
        p->active = true;
    }
    Particle *p = particle_alloc();   // 主環（粉紅）
    if (p) {
        p->x = x; p->y = y; p->vx = p->vy = 0;
        p->maxLife = p->life = 0.4f;
        p->size = radius; p->color = (Color){ 255, 140, 170, 255 };
        p->kind = 3;
        p->active = true;
    }
    Particle *p2 = particle_alloc();  // 內環（糖白）
    if (p2) {
        p2->x = x; p2->y = y; p2->vx = p2->vy = 0;
        p2->maxLife = p2->life = 0.3f;
        p2->size = radius * 0.6f; p2->color = (Color){ 255, 250, 245, 255 };
        p2->kind = 3;
        p2->active = true;
    }
}

// 勝利彩帶：糖果色圓點＋星星，從上方飄落、左右搖曳
void render_spawn_confetti(float x, float y, int n)
{
    static const Color CANDY[6] = {
        { 255, 105, 140, 255 }, { 255, 200, 80, 255 }, { 120, 200, 255, 255 },
        { 150, 230, 120, 255 }, { 200, 140, 255, 255 }, { 255, 255, 255, 255 }
    };
    for (int i = 0; i < n; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        p->x = x + (candy_hash(i, (int)x, 67) - 0.5f) * 420;
        p->y = y - 60 - candy_hash(i, (int)y, 71) * 120;
        p->vx = (candy_hash(i, 1, 73) - 0.5f) * 60;
        p->vy = 60 + candy_hash(i, 2, 79) * 90;
        p->maxLife = p->life = 1.6f + candy_hash(i, 3, 83) * 1.2f;
        p->size = 3 + candy_hash(i, 4, 89) * 4;
        p->color = CANDY[i % 6];
        p->kind = (i % 3 == 0) ? 1 : 0;
        p->active = true;
    }
}

// 四角星
static void draw_star(float x, float y, float s, Color c)
{
    DrawTriangle((Vector2){ x,         y - s },
                 (Vector2){ x - s * 0.3f, y },
                 (Vector2){ x + s * 0.3f, y }, c);
    DrawTriangle((Vector2){ x,         y + s },
                 (Vector2){ x - s * 0.3f, y },
                 (Vector2){ x + s * 0.3f, y }, c);
    DrawTriangle((Vector2){ x - s, y },
                 (Vector2){ x, y - s * 0.3f },
                 (Vector2){ x, y + s * 0.3f }, c);
    DrawTriangle((Vector2){ x + s, y },
                 (Vector2){ x, y - s * 0.3f },
                 (Vector2){ x, y + s * 0.3f }, c);
}

void render_draw_particles(void)
{
    for (int i = 0; i < MAX_PARTICLES; i++) {
        const Particle *p = &g_particles[i];
        if (!p->active) continue;
        float t = 1.0f - p->life / p->maxLife;      // 0→1
        int alpha = (int)((1.0f - t) * 255);
        switch (p->kind) {
        case 0:  // 圓點
            DrawCircle((int)p->x, (int)p->y,
                       p->size * (1.0f - t * 0.5f), fade(p->color, alpha));
            break;
        case 1:  // 星星
            draw_star(p->x, p->y, p->size * (1.0f - t * 0.4f),
                      fade(p->color, alpha));
            break;
        case 2:  // 箭：桿＋箭頭
            DrawLineEx((Vector2){ p->x, p->y - p->size },
                       (Vector2){ p->x, p->y }, 2, fade(p->color, alpha));
            DrawTriangle((Vector2){ p->x - 3, p->y },
                         (Vector2){ p->x + 3, p->y },
                         (Vector2){ p->x,     p->y + 5 },
                         fade((Color){ 200, 205, 215, 255 }, alpha));
            break;
        case 3:  // 擴散環
            DrawCircleLines((int)p->x, (int)p->y,
                            4 + t * p->size, fade(p->color, alpha));
            break;
        }
    }

    // 火箭彈體（糖果火箭：粉身＋白條＋白鼻錐＋閃爍尾焰）
    for (int i = 0; i < MAX_ROCKETS; i++) {
        const RocketShot *r = &g_rockets[i];
        if (!r->active) continue;
        float x = r->fromX + (r->toX - r->fromX) * r->t;
        float y = r->fromY + (r->toY - r->fromY) * r->t;
        float dx = r->toX - r->fromX, dy = r->toY - r->fromY;
        float len = sqrtf(dx * dx + dy * dy);
        if (len < 1.0f) len = 1.0f;
        dx /= len; dy /= len;
        float ang = atan2f(dy, dx) * RAD2DEG;

        // 機身（粉紅糖果）＋白色條紋
        DrawRectanglePro((Rectangle){ x, y, 20, 9 }, (Vector2){ 10, 4.5f },
                         ang, (Color){ 255, 110, 140, 255 });
        DrawRectanglePro((Rectangle){ x, y, 20, 3 }, (Vector2){ 10, 1.5f },
                         ang, (Color){ 255, 245, 240, 255 });
        // 鼻錐（白色三角形，順飛行方向）
        Vector2 nose = { x + dx * 15.0f, y + dy * 15.0f };
        Vector2 b1   = { x + dx * 8.0f - dy * 5.0f, y + dy * 8.0f + dx * 5.0f };
        Vector2 b2   = { x + dx * 8.0f + dy * 5.0f, y + dy * 8.0f - dx * 5.0f };
        DrawTriangle(nose, b1, b2, (Color){ 255, 245, 240, 255 });
        // 尾焰（閃爍：外橘內黃）
        float fl = 4.0f + 2.5f * sinf(GetTime() * 45.0f + (float)i);
        DrawCircle((int)(x - dx * 13.0f), (int)(y - dy * 13.0f),
                   (int)fl, (Color){ 255, 185, 80, 230 });
        DrawCircle((int)(x - dx * 11.0f), (int)(y - dy * 11.0f),
                   (int)(fl * 0.6f), (Color){ 255, 240, 180, 255 });
    }
}
