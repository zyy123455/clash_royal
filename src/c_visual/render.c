// ============================================================
// render.c — 繪製模組（C 的模組）
// M3a：戰場（糖果地板、巧克力河、威化餅橋、糖粒、邊框）
// ============================================================
#include "render.h"
#include "raylib.h"
#include "arena.h"
#include "cards.h"
#include "units.h"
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

// 單座威化餅橋（糖果草原主題）
static void draw_bridge_wafer(float x)
{
    Rectangle r = { x, RIVER_Y, BRIDGE_W, RIVER_H };
    DrawRectangleRec(r, (Color){ 216, 170, 112, 255 });          // 威化餅底色

    // 威化餅網格紋
    Color grid = { 180, 132, 84, 255 };
    for (int gx = 1; gx < 4; gx++)
        DrawRectangle((int)x + gx * 8, (int)RIVER_Y, 1, (int)RIVER_H, grid);
    for (int gy = 1; gy < 4; gy++)
        DrawRectangle((int)x, (int)RIVER_Y + gy * 8, (int)BRIDGE_W, 1, grid);

    // 橋緣（烤色）
    DrawRectangleLinesEx(r, 2, (Color){ 150, 105, 62, 255 });
}

// 單座拐杖糖橋（糖霜冰川主題）：白底＋紅色斜紋
static void draw_bridge_cane(float x)
{
    Rectangle r = { x, RIVER_Y, BRIDGE_W, RIVER_H };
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

// 血條（塔正上方）
static void draw_tower_hpbar(float x, float y, const Tower *t)
{
    if (t->destroyed) return;
    float ratio = t->hp / t->maxHp;
    int barW = (int)TOWER_W, barH = 5;
    int bx = (int)x, by = (int)y - barH - 3;
    DrawRectangle(bx, by, barW, barH, (Color){ 60, 40, 30, 220 });
    DrawRectangle(bx, by, (int)(barW * ratio), barH,
        ratio > 0.5f ? (Color){ 110, 220, 110, 255 }
      : ratio > 0.25f ? (Color){ 255, 180, 60, 255 }
                      : (Color){ 240, 80, 80, 255 });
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

    if (t->destroyed) {
        draw_tower_ruins(x, y, wrap);
        return;
    }
    draw_cupcake(x, y, king, wrap, wrapDark, frost, frostDark);
    draw_tower_hpbar(x, y, t);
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

// 軟糖立體身體：底色＋柔和大漸層（左上方受光）＋高光點＋描邊。
// 取代原本「平面圓＋單色圈」，讓角色有 Q 彈糖果的 3D 質感。
static void draw_gummy_body(float cx, float cy, float r, Color base, Color outline)
{
    int ir = (int)r;
    // 底色
    DrawCircle((int)cx, (int)cy, ir, base);
    // 柔和大漸層：兩層略亮的圓往左上方偏移，模擬受光；
    // 右下方未被蓋到的底色自然形成陰影面
    DrawCircle((int)(cx - r * 0.10f), (int)(cy - r * 0.10f), (int)(r * 0.84f),
               col_lighten(base, 0.16f));
    DrawCircle((int)(cx - r * 0.16f), (int)(cy - r * 0.16f), (int)(r * 0.60f),
               col_lighten(base, 0.32f));
    // 高光點（左上方白色鏡面反射）
    DrawCircle((int)(cx - r * 0.32f), (int)(cy - r * 0.34f), (int)(r * 0.20f),
               (Color){ 255, 255, 255, 210 });
    // 描邊
    DrawCircleLines((int)cx, (int)cy, ir, outline);
}

// 眼睛：隨身體縮放、加白眼底與高光，讓角色更有神更可愛
static void draw_eyes(float cx, float cy, float r, float spread, float drop)
{
    Color ink = { 45, 30, 30, 255 };
    float ex = r * spread, ey = cy - r * drop;
    float er = r * 0.17f;                 // 眼徑隨身體大小縮放
    if (er < 1.6f) er = 1.6f;
    // 白眼底（讓眼睛更亮更有神）
    DrawCircle((int)(cx - ex), (int)ey, (int)(er + 1.2f), (Color){ 255, 255, 255, 235 });
    DrawCircle((int)(cx + ex), (int)ey, (int)(er + 1.2f), (Color){ 255, 255, 255, 235 });
    // 瞳孔
    DrawCircle((int)(cx - ex), (int)ey, (int)er, ink);
    DrawCircle((int)(cx + ex), (int)ey, (int)er, ink);
    // 高光點
    DrawCircle((int)(cx - ex) - 1, (int)ey - 1, 1, (Color){ 255, 255, 255, 220 });
    DrawCircle((int)(cx + ex) - 1, (int)ey - 1, 1, (Color){ 255, 255, 255, 220 });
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

void render_draw_unit(const Unit *u)
{
    if (!u->alive) return;
    float t = GetTime();

    // 攻擊擠壓：剛出手（attackTimer 接近滿）時放大一點
    float strike = (u->attackCooldown > 0.0f) ? u->attackTimer / u->attackCooldown : 0.0f;
    float punch = (strike > 0.85f) ? 1.15f : 1.0f;

    float r = u->radius * punch;
    if (u->card == CARD_GIANT) r *= 1.35f;

    // 飛行陰影＋浮空偏移
    float lift = u->flying ? (5.0f + sinf(t * 5.0f + u->x * 0.1f) * 1.5f) : 0.0f;
    if (u->flying)
        DrawCircle((int)u->x, (int)u->y + (int)(0.5f * TILE_PX), (int)r, (Color){ 0, 0, 0, 60 });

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

    switch (u->card) {
    case CARD_SKELETONS: {   // 骨頭棉花糖：白圓＋眼窩＋肋骨線
        Color bone = { 245, 240, 230, 255 };
        draw_gummy_body(cx, cy, r, bone, (Color){ 180, 170, 160, 255 });
        draw_eyes(cx, cy, r, 0.35f, 0.25f);
        DrawRectangle((int)(cx - r * 0.5f), (int)(cy + r * 0.3f), (int)(r), 1, (Color){ 180, 170, 160, 255 });
        DrawRectangle((int)(cx - r * 0.4f), (int)(cy + r * 0.55f), (int)(r * 0.8f), 1, (Color){ 180, 170, 160, 255 });
        break;
    }
    case CARD_KNIGHT: {      // 巧克力騎士：棕身＋鋼盔＋劍
        Color choc = { 138, 90, 51, 255 };
        draw_gummy_body(cx, cy, r, choc, (Color){ 90, 55, 30, 255 });
        // 鋼盔
        DrawRectangle((int)(cx - r * 0.8f), (int)(cy - r * 0.9f), (int)(r * 1.6f), (int)(r * 0.5f), (Color){ 170, 175, 185, 255 });
        DrawRectangleLines((int)(cx - r * 0.8f), (int)(cy - r * 0.9f), (int)(r * 1.6f), (int)(r * 0.5f), (Color){ 110, 115, 125, 255 });
        draw_eyes(cx, cy, r, 0.35f, 0.15f);
        // 劍
        DrawRectangle((int)(cx + r * 0.9f), (int)(cy - r * 0.2f), 2, (int)(r * 1.1f), (Color){ 200, 205, 215, 255 });
        break;
    }
    case CARD_ARCHERS: {     // 薄荷弓箭手：綠身＋兜帽＋弓
        Color mint = { 125, 216, 125, 255 };
        draw_gummy_body(cx, cy, r, mint, (Color){ 70, 160, 80, 255 });
        // 兜帽
        DrawCircleLines((int)cx, (int)(cy - r * 0.2f), (int)(r * 0.9f), (Color){ 50, 130, 60, 255 });
        draw_eyes(cx, cy, r, 0.32f, 0.2f);
        // 弓（右側弧）
        DrawCircleLines((int)(cx + r * 1.1f), (int)cy, (int)(r * 0.8f), (Color){ 140, 90, 40, 255 });
        break;
    }
    case CARD_GOBLINS: {     // 綠色軟糖哥布林：尖耳＋怒眼
        Color gum = { 108, 194, 74, 255 };
        draw_gummy_body(cx, cy, r, gum, (Color){ 60, 140, 45, 255 });
        // 尖耳
        DrawTriangle((Vector2){ cx - r * 0.7f, cy - r * 0.4f }, (Vector2){ cx - r * 1.3f, cy - r * 1.1f }, (Vector2){ cx - r * 0.3f, cy - r * 0.9f }, gum);
        DrawTriangle((Vector2){ cx + r * 0.7f, cy - r * 0.4f }, (Vector2){ cx + r * 1.3f, cy - r * 1.1f }, (Vector2){ cx + r * 0.3f, cy - r * 0.9f }, gum);
        draw_eyes(cx, cy, r, 0.32f, 0.2f);
        break;
    }
    case CARD_CANNON: {      // 加農砲：木底座＋鐵炮管（建築，僅地面）
        // 木底座
        DrawRectangle((int)(cx - r), (int)(cy + r * 0.1f), (int)(r * 2), (int)(r * 0.8f),
                      (Color){ 120, 80, 45, 255 });
        DrawRectangleLines((int)(cx - r), (int)(cy + r * 0.1f), (int)(r * 2), (int)(r * 0.8f),
                           (Color){ 80, 50, 25, 255 });
        // 炮管（朝上）
        DrawRectangle((int)(cx - r * 0.35f), (int)(cy - r * 1.1f), (int)(r * 0.7f), (int)(r * 1.3f),
                      (Color){ 110, 115, 125, 255 });
        DrawRectangleLines((int)(cx - r * 0.35f), (int)(cy - r * 1.1f), (int)(r * 0.7f), (int)(r * 1.3f),
                           (Color){ 70, 75, 85, 255 });
        // 炮口
        DrawCircle((int)cx, (int)(cy - r * 1.1f), (int)(r * 0.4f), (Color){ 60, 65, 75, 255 });
        break;
    }
    case CARD_GIANT: {       // 焦糖巨人：大身＋皮帶＋怒眼
        Color caram = { 217, 139, 58, 255 };
        draw_gummy_body(cx, cy, r, caram, (Color){ 150, 90, 35, 255 });
        // 皮帶
        DrawRectangle((int)(cx - r), (int)(cy + r * 0.4f), (int)(r * 2), (int)(r * 0.3f), (Color){ 90, 55, 30, 255 });
        draw_eyes(cx, cy, r, 0.3f, 0.25f);
        break;
    }
    case CARD_TESLA: {       // 電塔：線圈塔＋頂部電弧（建築，隱藏，對空）
        // 隱藏時整體半透明（ga）
        unsigned char a = (unsigned char)(255.0f * ga);
        // 底座
        DrawRectangle((int)(cx - r), (int)(cy + r * 0.2f), (int)(r * 2), (int)(r * 0.7f),
                      (Color){ 90, 95, 110, a });
        DrawRectangleLines((int)(cx - r), (int)(cy + r * 0.2f), (int)(r * 2), (int)(r * 0.7f),
                           (Color){ 60, 65, 80, a });
        // 線圈柱
        DrawRectangle((int)(cx - r * 0.2f), (int)(cy - r * 1.0f), (int)(r * 0.4f), (int)(r * 1.2f),
                      (Color){ 130, 135, 150, a });
        // 銅線圈（兩環）
        DrawCircleLines((int)cx, (int)(cy - r * 0.35f), (int)(r * 0.5f), (Color){ 200, 140, 60, a });
        DrawCircleLines((int)cx, (int)(cy - r * 0.75f), (int)(r * 0.4f), (Color){ 200, 140, 60, a });
        // 頂部電球＋電弧
        DrawCircle((int)cx, (int)(cy - r * 1.2f), (int)(r * 0.42f), (Color){ 120, 220, 255, a });
        DrawCircleLines((int)cx, (int)(cy - r * 1.2f), (int)(r * 0.42f), (Color){ 60, 160, 220, a });
        DrawLineEx((Vector2){ cx - r * 0.5f, cy - r * 1.5f },
                   (Vector2){ cx + r * 0.5f, cy - r * 1.0f }, 2, (Color){ 180, 240, 255, a });
        break;
    }
    case CARD_BABY_DRAGON: { // 幼龍：青綠身＋拍動翅膀＋小角（飛行濺射）
        Color teal = { 90, 200, 190, 255 };
        float flap = sinf(t * 12.0f + u->x * 0.2f) * 0.4f;
        Color wing = { 235, 250, 245, 220 };
        DrawEllipse((int)(cx - r * 1.3f), (int)(cy - flap * 4), (int)(r * 0.9f), (int)(r * 0.45f), wing);
        DrawEllipse((int)(cx + r * 1.3f), (int)(cy - flap * 4), (int)(r * 0.9f), (int)(r * 0.45f), wing);
        draw_gummy_body(cx, cy, r, teal, (Color){ 45, 140, 130, 255 });
        // 小角
        DrawTriangle((Vector2){ cx - r * 0.5f, cy - r * 0.7f },
                     (Vector2){ cx - r * 0.15f, cy - r * 0.85f },
                     (Vector2){ cx - r * 0.45f, cy - r * 1.3f },
                     (Color){ 240, 240, 230, 255 });
        DrawTriangle((Vector2){ cx + r * 0.5f, cy - r * 0.7f },
                     (Vector2){ cx + r * 0.15f, cy - r * 0.85f },
                     (Vector2){ cx + r * 0.45f, cy - r * 1.3f },
                     (Color){ 240, 240, 230, 255 });
        draw_eyes(cx, cy, r, 0.32f, 0.2f);
        break;
    }
    case CARD_VALKYRIE: {   // 女武神：草莓紅身＋頭盔＋雙斧（360° 濺射）
        Color straw = { 255, 140, 160, 255 };
        draw_gummy_body(cx, cy, r, straw, (Color){ 200, 70, 100, 255 });
        // 頭盔（銀色弧＋紅羽）
        DrawCircleLines((int)cx, (int)(cy - r * 0.3f), (int)(r * 0.85f),
                        (Color){ 190, 195, 205, 255 });
        DrawLineEx((Vector2){ cx, cy - r * 1.1f },
                   (Vector2){ cx, cy - r * 1.6f }, 3, (Color){ 230, 80, 80, 255 });
        draw_eyes(cx, cy, r, 0.32f, 0.2f);
        // 雙斧（兩側）
        DrawRectangle((int)(cx - r * 1.3f), (int)(cy - r * 0.1f), 3, (int)(r * 0.9f),
                      (Color){ 150, 100, 60, 255 });
        DrawRectangle((int)(cx + r * 1.3f - 3), (int)(cy - r * 0.1f), 3, (int)(r * 0.9f),
                      (Color){ 150, 100, 60, 255 });
        DrawCircle((int)(cx - r * 1.3f), (int)(cy - r * 0.2f), (int)(r * 0.3f),
                   (Color){ 200, 205, 215, 255 });
        DrawCircle((int)(cx + r * 1.3f), (int)(cy - r * 0.2f), (int)(r * 0.3f),
                   (Color){ 200, 205, 215, 255 });
        break;
    }
    case CARD_HOG_RIDER: {  // 飛斧騎士：古銅身＋頭巾＋斧頭（只打建築，快速）
        Color bronze = { 220, 150, 90, 255 };
        draw_gummy_body(cx, cy, r, bronze, (Color){ 160, 100, 50, 255 });
        // 頭巾（深紅）
        DrawRectangle((int)(cx - r * 0.9f), (int)(cy - r * 1.0f), (int)(r * 1.8f), (int)(r * 0.4f),
                      (Color){ 180, 50, 50, 255 });
        draw_eyes(cx, cy, r, 0.3f, 0.2f);
        // 斧頭（右側：木柄＋斧刃）
        DrawRectangle((int)(cx + r * 0.9f), (int)(cy - r * 0.6f), 3, (int)(r * 1.4f),
                      (Color){ 130, 85, 45, 255 });
        DrawTriangle((Vector2){ cx + r * 0.9f, cy - r * 0.6f },
                     (Vector2){ cx + r * 1.7f, cy - r * 0.9f },
                     (Vector2){ cx + r * 1.7f, cy - r * 0.1f },
                     (Color){ 190, 195, 205, 255 });
        break;
    }
    case CARD_MINI_PEKKA: { // 迷你皮卡：深藍鐵甲身＋單眼＋大劍（高傷近戰）
        Color steel = { 70, 90, 140, 255 };
        draw_gummy_body(cx, cy, r, steel, (Color){ 40, 55, 95, 255 });
        // 頭盔頂（深藍弧）
        DrawCircleLines((int)cx, (int)(cy - r * 0.25f), (int)(r * 0.9f),
                        (Color){ 45, 60, 105, 255 });
        // 單眼（黃色獨眼）
        DrawCircle((int)cx, (int)(cy - r * 0.15f), (int)(r * 0.28f),
                   (Color){ 255, 220, 80, 255 });
        DrawCircle((int)cx, (int)(cy - r * 0.15f), (int)(r * 0.12f),
                   (Color){ 60, 40, 20, 255 });
        // 大劍（右側：銀刃＋金柄）
        DrawRectangle((int)(cx + r * 0.9f), (int)(cy - r * 1.0f), (int)(r * 0.35f), (int)(r * 1.5f),
                      (Color){ 200, 205, 215, 255 });
        DrawRectangle((int)(cx + r * 0.85f), (int)(cy + r * 0.4f), (int)(r * 0.5f), (int)(r * 0.25f),
                      (Color){ 220, 180, 60, 255 });
        break;
    }
    case CARD_MUSKETEER: { // 火槍手：乳白身＋氈帽＋長槍管（遠程單體）
        Color cream = { 250, 240, 220, 255 };
        draw_gummy_body(cx, cy, r, cream, (Color){ 190, 170, 140, 255 });
        // 氈帽（深藍寬簷＋紅羽毛）
        DrawRectangle((int)(cx - r * 0.9f), (int)(cy - r * 0.95f), (int)(r * 1.8f), (int)(r * 0.3f),
                      (Color){ 70, 80, 140, 255 });
        DrawRectangle((int)(cx - r * 0.5f), (int)(cy - r * 1.45f), (int)(r), (int)(r * 0.55f),
                      (Color){ 70, 80, 140, 255 });
        DrawLineEx((Vector2){ cx + r * 0.4f, cy - r * 1.4f },
                   (Vector2){ cx + r * 0.9f, cy - r * 1.9f }, 2, (Color){ 240, 90, 90, 255 });
        draw_eyes(cx, cy, r, 0.3f, 0.2f);
        // 長槍管（右側）
        DrawRectangle((int)(cx + r * 0.9f), (int)(cy - r * 0.1f), 2, (int)(r * 1.3f),
                      (Color){ 120, 125, 135, 255 });
        break;
    }
    case CARD_BALLOON: {    // 氣球：深紅球體＋吊籃＋炸彈掛鉤（飛行，死亡爆裂）
        Color red = { 220, 70, 70, 255 };
        // 球體（立體軟糖質感）
        draw_gummy_body(cx, cy - r * 0.25f, r * 1.05f, red, (Color){ 150, 40, 40, 255 });
        // 吊籃（棕色小方塊）
        DrawRectangle((int)(cx - r * 0.45f), (int)(cy + r * 0.75f), (int)(r * 0.9f), (int)(r * 0.5f),
                      (Color){ 140, 95, 55, 255 });
        DrawRectangleLines((int)(cx - r * 0.45f), (int)(cy + r * 0.75f), (int)(r * 0.9f), (int)(r * 0.5f),
                           (Color){ 95, 60, 35, 255 });
        // 連接繩
        DrawLineEx((Vector2){ cx - r * 0.3f, cy + r * 0.55f },
                   (Vector2){ cx - r * 0.15f, cy + r * 0.75f }, 2, (Color){ 95, 60, 35, 255 });
        DrawLineEx((Vector2){ cx + r * 0.3f, cy + r * 0.55f },
                   (Vector2){ cx + r * 0.15f, cy + r * 0.75f }, 2, (Color){ 95, 60, 35, 255 });
        // 炸彈掛鉤（下方小黑球）
        DrawCircle((int)cx, (int)(cy + r * 1.35f), (int)(r * 0.22f),
                   (Color){ 45, 45, 50, 255 });
        break;
    }
    default: {               // 未知：中性軟糖
        Color g = { 200, 180, 220, 255 };
        DrawCircle((int)cx, (int)cy, (int)r, g);
        draw_eyes(cx, cy, r, 0.32f, 0.2f);
        break;
    }
    }

    // 陣營輪廓：白底＋粗色環緊貼身體，混戰時一眼分敵我
    Color tc = team_color(u->team);
    DrawCircleLines((int)cx, (int)cy, (int)(r + 3.5f), (Color){ 255, 255, 255, 230 });
    DrawCircleLines((int)cx, (int)cy, (int)(r + 2.5f), tc);
    DrawCircleLines((int)cx, (int)cy, (int)(r + 1.5f), tc);

    // 血條
    float ratio = u->hp / u->maxHp;
    int bw = (int)(r * 2), bh = 3;
    int bx = (int)cx - r, by = (int)(cy - r) - bh - 3;
    DrawRectangle(bx, by, bw, bh, (Color){ 40, 30, 25, 200 });
    DrawRectangleLines(bx - 1, by - 1, bw + 2, bh + 2, tc);
    DrawRectangle(bx, by, (int)(bw * ratio), bh,
        ratio > 0.5f ? (Color){ 110, 220, 110, 255 }
      : ratio > 0.25f ? (Color){ 255, 180, 60, 255 }
                      : (Color){ 240, 80, 80, 255 });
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

// 卡牌圖示（迷你糖果造型，s ≈ 半徑）
void render_draw_card_icon(CardType c, float cx, float cy, float s)
{
    switch (c) {
    case CARD_SKELETONS:
        draw_gummy_body(cx, cy, s, (Color){ 245, 240, 230, 255 }, (Color){ 180, 170, 160, 255 });
        draw_eyes(cx, cy, s, 0.35f, 0.25f);
        break;
    case CARD_KNIGHT:
        draw_gummy_body(cx, cy, s, (Color){ 138, 90, 51, 255 }, (Color){ 90, 55, 30, 255 });
        DrawRectangle((int)(cx - s * 0.8f), (int)(cy - s * 0.9f),
                      (int)(s * 1.6f), (int)(s * 0.5f), (Color){ 170, 175, 185, 255 });
        draw_eyes(cx, cy, s, 0.35f, 0.15f);
        break;
    case CARD_ARCHERS:
        draw_gummy_body(cx, cy, s, (Color){ 125, 216, 125, 255 }, (Color){ 70, 160, 80, 255 });
        DrawCircleLines((int)cx, (int)(cy - s * 0.2f), (int)(s * 0.9f),
                        (Color){ 50, 130, 60, 255 });
        draw_eyes(cx, cy, s, 0.32f, 0.2f);
        break;
    case CARD_GOBLINS:
        DrawTriangle((Vector2){ cx - s * 0.7f, cy - s * 0.4f },
                     (Vector2){ cx - s * 1.3f, cy - s * 1.1f },
                     (Vector2){ cx - s * 0.3f, cy - s * 0.9f },
                     (Color){ 108, 194, 74, 255 });
        DrawTriangle((Vector2){ cx + s * 0.7f, cy - s * 0.4f },
                     (Vector2){ cx + s * 1.3f, cy - s * 1.1f },
                     (Vector2){ cx + s * 0.3f, cy - s * 0.9f },
                     (Color){ 108, 194, 74, 255 });
        draw_gummy_body(cx, cy, s, (Color){ 108, 194, 74, 255 }, (Color){ 60, 140, 45, 255 });
        draw_eyes(cx, cy, s, 0.32f, 0.2f);
        break;
    case CARD_CANNON:
        // 加農砲：木底座＋鐵炮管
        DrawRectangle((int)(cx - s), (int)(cy + s * 0.1f),
                      (int)(s * 2), (int)(s * 0.8f), (Color){ 120, 80, 45, 255 });
        DrawRectangleLines((int)(cx - s), (int)(cy + s * 0.1f),
                           (int)(s * 2), (int)(s * 0.8f), (Color){ 80, 50, 25, 255 });
        DrawRectangle((int)(cx - s * 0.3f), (int)(cy - s * 1.1f),
                      (int)(s * 0.6f), (int)(s * 1.3f), (Color){ 110, 115, 125, 255 });
        DrawCircle((int)cx, (int)(cy - s * 1.1f), (int)(s * 0.35f),
                   (Color){ 60, 65, 75, 255 });
        break;
    case CARD_GIANT:
        draw_gummy_body(cx, cy, s, (Color){ 217, 139, 58, 255 }, (Color){ 150, 90, 35, 255 });
        DrawRectangle((int)(cx - s), (int)(cy + s * 0.4f),
                      (int)(s * 2), (int)(s * 0.3f), (Color){ 90, 55, 30, 255 });
        draw_eyes(cx, cy, s, 0.3f, 0.25f);
        break;
    case CARD_FIREBALL:
        // 火球：橙紅球＋火焰尾
        DrawCircle((int)cx, (int)cy, (int)s, (Color){ 255, 120, 40, 255 });
        DrawCircle((int)cx, (int)cy, (int)(s * 0.6f), (Color){ 255, 200, 80, 255 });
        DrawTriangle((Vector2){ cx - s * 0.5f, cy - s * 0.8f },
                     (Vector2){ cx + s * 0.5f, cy - s * 0.8f },
                     (Vector2){ cx, cy - s * 1.8f }, (Color){ 255, 90, 40, 220 });
        break;
    case CARD_ARROWS:
        // 箭雨：三支斜箭
        for (int i = -1; i <= 1; i++) {
            float ax = cx + i * s * 0.7f;
            DrawRectangle((int)ax, (int)(cy - s), 2, (int)(s * 1.6f),
                          (Color){ 140, 90, 40, 255 });
            DrawTriangle((Vector2){ ax - 3, cy + s * 0.6f },
                         (Vector2){ ax + 5, cy + s * 0.6f },
                         (Vector2){ ax + 1, cy + s * 1.2f },
                         (Color){ 200, 205, 215, 255 });
        }
        break;
    case CARD_TESLA:
        // 電塔：線圈塔＋頂部電球
        DrawRectangle((int)(cx - s), (int)(cy + s * 0.2f),
                      (int)(s * 2), (int)(s * 0.7f), (Color){ 90, 95, 110, 255 });
        DrawRectangle((int)(cx - s * 0.2f), (int)(cy - s * 1.0f),
                      (int)(s * 0.4f), (int)(s * 1.2f), (Color){ 130, 135, 150, 255 });
        DrawCircleLines((int)cx, (int)(cy - s * 0.35f), (int)(s * 0.5f),
                        (Color){ 200, 140, 60, 255 });
        DrawCircle((int)cx, (int)(cy - s * 1.2f), (int)(s * 0.4f),
                   (Color){ 120, 220, 255, 255 });
        DrawCircleLines((int)cx, (int)(cy - s * 1.2f), (int)(s * 0.4f),
                        (Color){ 60, 160, 220, 255 });
        break;
    case CARD_BABY_DRAGON:  // 幼龍：青綠身＋尖翅＋小角＋肚皮
        // 尖翅（兩側上揚）
        DrawTriangle((Vector2){ cx - s * 0.6f, cy + s * 0.2f },
                     (Vector2){ cx - s * 1.6f, cy - s * 0.9f },
                     (Vector2){ cx - s * 0.5f, cy - s * 0.7f },
                     (Color){ 235, 250, 245, 255 });
        DrawTriangle((Vector2){ cx + s * 0.6f, cy + s * 0.2f },
                     (Vector2){ cx + s * 1.6f, cy - s * 0.9f },
                     (Vector2){ cx + s * 0.5f, cy - s * 0.7f },
                     (Color){ 235, 250, 245, 255 });
        draw_gummy_body(cx, cy, s, (Color){ 90, 200, 190, 255 }, (Color){ 40, 140, 130, 255 });
        // 小角
        DrawTriangle((Vector2){ cx - s * 0.45f, cy - s * 0.7f },
                     (Vector2){ cx - s * 0.12f, cy - s * 0.85f },
                     (Vector2){ cx - s * 0.45f, cy - s * 1.5f },
                     (Color){ 240, 240, 230, 255 });
        DrawTriangle((Vector2){ cx + s * 0.45f, cy - s * 0.7f },
                     (Vector2){ cx + s * 0.12f, cy - s * 0.85f },
                     (Vector2){ cx + s * 0.45f, cy - s * 1.5f },
                     (Color){ 240, 240, 230, 255 });
        // 肚皮
        DrawEllipse((int)cx, (int)(cy + s * 0.45f), (int)(s * 0.5f), (int)(s * 0.35f),
                    (Color){ 200, 240, 230, 255 });
        draw_eyes(cx, cy - s * 0.1f, s, 0.32f, 0.2f);
        break;
    case CARD_VALKYRIE: // 女武神：草莓紅身＋頭盔＋雙斧
        draw_gummy_body(cx, cy, s, (Color){ 255, 140, 160, 255 }, (Color){ 210, 80, 110, 255 });
        // 頭盔弧
        DrawCircleLines((int)cx, (int)(cy - s * 0.3f), (int)(s * 0.85f),
                        (Color){ 190, 195, 205, 255 });
        // 頭盔紅羽
        DrawLineEx((Vector2){ cx, cy - s * 1.1f },
                   (Vector2){ cx, cy - s * 1.6f }, 3, (Color){ 230, 80, 80, 255 });
        draw_eyes(cx, cy, s, 0.32f, 0.2f);
        // 雙斧（兩側：木柄＋銀刃）
        DrawRectangle((int)(cx - s * 1.3f), (int)(cy - s * 0.1f), 3, (int)(s * 0.9f),
                      (Color){ 150, 100, 60, 255 });
        DrawRectangle((int)(cx + s * 1.3f - 3), (int)(cy - s * 0.1f), 3, (int)(s * 0.9f),
                      (Color){ 150, 100, 60, 255 });
        DrawCircle((int)(cx - s * 1.3f), (int)(cy - s * 0.2f), (int)(s * 0.3f),
                   (Color){ 200, 205, 215, 255 });
        DrawCircle((int)(cx + s * 1.3f), (int)(cy - s * 0.2f), (int)(s * 0.3f),
                   (Color){ 200, 205, 215, 255 });
        break;
    case CARD_ROCKET:       // 火箭：白糖方塊＋鼻錐＋尾翼＋火焰
        // 尾翼（左右）
        DrawTriangle((Vector2){ cx - s * 0.55f, cy + s * 0.1f },
                     (Vector2){ cx - s * 1.05f, cy + s * 0.75f },
                     (Vector2){ cx - s * 0.55f, cy + s * 0.6f },
                     (Color){ 255, 120, 140, 255 });
        DrawTriangle((Vector2){ cx + s * 0.55f, cy + s * 0.1f },
                     (Vector2){ cx + s * 1.05f, cy + s * 0.75f },
                     (Vector2){ cx + s * 0.55f, cy + s * 0.6f },
                     (Color){ 255, 120, 140, 255 });
        DrawRectangle((int)(cx - s * 0.55f), (int)(cy - s * 0.9f),
                      (int)(s * 1.1f), (int)(s * 1.5f), (Color){ 250, 248, 240, 255 });
        DrawRectangleLines((int)(cx - s * 0.55f), (int)(cy - s * 0.9f),
                           (int)(s * 1.1f), (int)(s * 1.5f), (Color){ 200, 195, 185, 255 });
        // 鼻錐
        DrawTriangle((Vector2){ cx - s * 0.55f, cy - s * 0.9f },
                     (Vector2){ cx + s * 0.55f, cy - s * 0.9f },
                     (Vector2){ cx, cy - s * 1.6f }, (Color){ 255, 120, 140, 255 });
        // 火焰
        DrawTriangle((Vector2){ cx - s * 0.35f, cy + s * 0.6f },
                     (Vector2){ cx + s * 0.35f, cy + s * 0.6f },
                     (Vector2){ cx, cy + s * 1.3f }, (Color){ 255, 170, 60, 230 });
        break;
    case CARD_ZAP: {          // M5a 電擊糖：深底圓＋黃色閃電（深描邊＋火花）
        // 深紫圓底讓閃電跳出來
        DrawCircle((int)cx, (int)cy, (int)(s * 1.25f), (Color){ 90, 70, 140, 255 });
        DrawCircleLines((int)cx, (int)cy, (int)(s * 1.25f), (Color){ 60, 45, 100, 255 });
        Color zap  = { 255, 225, 70, 255 };
        Color edge = { 150, 110, 20, 255 };
        // 深描邊（放大版三角在後）
        DrawTriangle((Vector2){ cx - s * 0.35f, cy - s * 1.25f },
                     (Vector2){ cx + s * 0.68f, cy - s * 1.25f },
                     (Vector2){ cx + s * 0.08f, cy - s * 0.05f }, edge);
        DrawTriangle((Vector2){ cx - s * 0.68f, cy + s * 0.05f },
                     (Vector2){ cx + s * 0.35f, cy + s * 0.05f },
                     (Vector2){ cx - s * 0.08f, cy + s * 1.25f }, edge);
        // 閃電本體
        DrawTriangle((Vector2){ cx - s * 0.25f, cy - s * 1.15f },
                     (Vector2){ cx + s * 0.55f, cy - s * 1.15f },
                     (Vector2){ cx,             cy - s * 0.1f }, zap);
        DrawTriangle((Vector2){ cx - s * 0.55f, cy + s * 0.1f },
                     (Vector2){ cx + s * 0.25f, cy + s * 0.1f },
                     (Vector2){ cx,             cy + s * 1.15f }, zap);
        // 火花
        DrawLineEx((Vector2){ cx - s * 1.0f, cy - s * 0.7f },
                   (Vector2){ cx - s * 0.7f, cy - s * 0.5f }, 2, zap);
        DrawLineEx((Vector2){ cx + s * 1.0f, cy + s * 0.7f },
                   (Vector2){ cx + s * 0.7f, cy + s * 0.5f }, 2, zap);
        break;
    }
    case CARD_HOG_RIDER:     // 飛斧騎士：古銅身＋頭巾＋斧頭
        draw_gummy_body(cx, cy, s, (Color){ 220, 150, 90, 255 }, (Color){ 160, 100, 50, 255 });
        // 頭巾（深紅）
        DrawRectangle((int)(cx - s * 0.9f), (int)(cy - s * 1.0f),
                      (int)(s * 1.8f), (int)(s * 0.4f), (Color){ 180, 50, 50, 255 });
        draw_eyes(cx, cy, s, 0.3f, 0.2f);
        // 斧頭（右側：木柄＋斧刃）
        DrawRectangle((int)(cx + s * 0.9f), (int)(cy - s * 0.6f), 3, (int)(s * 1.4f),
                      (Color){ 130, 85, 45, 255 });
        DrawTriangle((Vector2){ cx + s * 0.9f, cy - s * 0.6f },
                     (Vector2){ cx + s * 1.7f, cy - s * 0.9f },
                     (Vector2){ cx + s * 1.7f, cy - s * 0.1f },
                     (Color){ 190, 195, 205, 255 });
        break;
    case CARD_MINI_PEKKA:    // 迷你皮卡：深藍鐵甲＋單眼＋大劍
        draw_gummy_body(cx, cy, s, (Color){ 70, 90, 140, 255 }, (Color){ 40, 55, 95, 255 });
        // 單眼（黃色獨眼）
        DrawCircle((int)cx, (int)(cy - s * 0.15f), (int)(s * 0.28f),
                   (Color){ 255, 220, 80, 255 });
        DrawCircle((int)cx, (int)(cy - s * 0.15f), (int)(s * 0.12f),
                   (Color){ 60, 40, 20, 255 });
        // 大劍（右側：銀刃＋金柄）
        DrawRectangle((int)(cx + s * 0.9f), (int)(cy - s * 1.0f),
                      (int)(s * 0.35f), (int)(s * 1.5f), (Color){ 200, 205, 215, 255 });
        DrawRectangle((int)(cx + s * 0.85f), (int)(cy + s * 0.4f),
                      (int)(s * 0.5f), (int)(s * 0.25f), (Color){ 220, 180, 60, 255 });
        break;
    case CARD_MUSKETEER: // 火槍手：乳白身＋氈帽＋羽毛＋槍管
        draw_gummy_body(cx, cy, s, (Color){ 250, 240, 220, 255 }, (Color){ 200, 190, 165, 255 });
        // 氈帽
        DrawRectangle((int)(cx - s * 0.9f), (int)(cy - s * 0.95f),
                      (int)(s * 1.8f), (int)(s * 0.3f), (Color){ 70, 80, 140, 255 });
        DrawRectangle((int)(cx - s * 0.5f), (int)(cy - s * 1.45f),
                      (int)(s), (int)(s * 0.55f), (Color){ 70, 80, 140, 255 });
        // 帽上羽毛
        DrawLineEx((Vector2){ cx + s * 0.45f, cy - s * 1.35f },
                   (Vector2){ cx + s * 0.85f, cy - s * 1.75f }, 2,
                   (Color){ 230, 90, 120, 255 });
        draw_eyes(cx, cy, s, 0.3f, 0.2f);
        // 槍管（斜向右下）
        DrawLineEx((Vector2){ cx + s * 0.2f, cy + s * 0.15f },
                   (Vector2){ cx + s * 1.35f, cy + s * 0.75f }, 4,
                   (Color){ 90, 70, 50, 255 });
        DrawCircle((int)(cx + s * 1.35f), (int)(cy + s * 0.75f), (int)(s * 0.12f),
                   (Color){ 60, 45, 30, 255 });
        break;
    case CARD_BALLOON:        // 氣球：深紅球＋吊籃＋火焰
        // 球體（立體軟糖質感）
        draw_gummy_body(cx, cy - s * 0.15f, s * 0.85f, (Color){ 220, 60, 60, 255 }, (Color){ 150, 30, 30, 255 });
        // 吊籃
        DrawRectangle((int)(cx - s * 0.45f), (int)(cy + s * 0.75f),
                      (int)(s * 0.9f), (int)(s * 0.45f), (Color){ 130, 85, 45, 255 });
        DrawRectangleLines((int)(cx - s * 0.45f), (int)(cy + s * 0.75f),
                           (int)(s * 0.9f), (int)(s * 0.45f), (Color){ 85, 55, 25, 255 });
        // 吊繩
        DrawLineEx((Vector2){ cx - s * 0.4f, cy + s * 0.55f },
                   (Vector2){ cx - s * 0.3f, cy + s * 0.75f }, 2,
                   (Color){ 90, 60, 30, 255 });
        DrawLineEx((Vector2){ cx + s * 0.4f, cy + s * 0.55f },
                   (Vector2){ cx + s * 0.3f, cy + s * 0.75f }, 2,
                   (Color){ 90, 60, 30, 255 });
        // 火焰（球頂）
        DrawTriangle((Vector2){ cx - s * 0.2f, cy - s * 0.95f },
                     (Vector2){ cx + s * 0.2f, cy - s * 0.95f },
                     (Vector2){ cx, cy - s * 1.5f }, (Color){ 255, 170, 60, 230 });
        break;
    case CARD_GOBLIN_BARREL:  // 哥布林滾桶：木桶＋箍環＋桶上哥布林頭
        // 木桶
        DrawRectangle((int)(cx - s * 0.85f), (int)(cy - s * 0.7f),
                      (int)(s * 1.7f), (int)(s * 1.5f), (Color){ 150, 100, 55, 255 });
        DrawRectangleLines((int)(cx - s * 0.85f), (int)(cy - s * 0.7f),
                           (int)(s * 1.7f), (int)(s * 1.5f), (Color){ 95, 60, 30, 255 });
        // 箍環（兩道）
        DrawRectangle((int)(cx - s * 0.85f), (int)(cy - s * 0.35f),
                      (int)(s * 1.7f), (int)(s * 0.2f), (Color){ 110, 115, 125, 255 });
        DrawRectangle((int)(cx - s * 0.85f), (int)(cy + s * 0.3f),
                      (int)(s * 1.7f), (int)(s * 0.2f), (Color){ 110, 115, 125, 255 });
        // 桶上哥布林頭（綠色小頭＋尖耳）
        DrawCircle((int)cx, (int)(cy - s * 1.05f), (int)(s * 0.4f),
                   (Color){ 108, 194, 74, 255 });
        DrawTriangle((Vector2){ cx - s * 0.3f, cy - s * 1.2f },
                     (Vector2){ cx - s * 0.55f, cy - s * 1.5f },
                     (Vector2){ cx - s * 0.15f, cy - s * 1.35f },
                     (Color){ 108, 194, 74, 255 });
        DrawTriangle((Vector2){ cx + s * 0.3f, cy - s * 1.2f },
                     (Vector2){ cx + s * 0.55f, cy - s * 1.5f },
                     (Vector2){ cx + s * 0.15f, cy - s * 1.35f },
                     (Color){ 108, 194, 74, 255 });
        draw_eyes(cx, cy - s * 1.05f, s * 0.4f, 0.3f, 0.2f);
        break;
    default:
        DrawCircle((int)cx, (int)cy, (int)s, (Color){ 200, 180, 220, 255 });
        break;
    }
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

    // 名稱（卡上方，深巧克力色；超寬自動縮小，M5b 長卡名）
    if (def) {
        int fs = 14;
        int tw = MeasureText(def->name, fs);
        if (tw > (int)w + 8) {
            fs = 11;
            tw = MeasureText(def->name, fs);
        }
        DrawText(def->name, (int)(x + w * 0.5f - tw * 0.5f), (int)y - 18, fs,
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
    DrawText(label, x, y, 14, (Color){ 80, 45, 25, 255 });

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
}