// ============================================================
// render.c — 繪製模組（C 的模組）
// 《元氣騎士》風 16-bit 復古像素美術：暗黑糖果地牢主題。
// 純 2D 繪製：邏輯座標＝螢幕座標 1:1（滑鼠部署不受影響）。
// 依賴方向：只讀 GameState / 常數，不寫入任何遊戲狀態。
// ============================================================
#include "render.h"
#include "raylib.h"
#include "arena.h"
#include "cards.h"
#include "units.h"
#include "save.h"   // 牌組選擇大廳：生涯統計（唯讀鏡像）
#include "ai.h"    // 牌組選擇大廳：難度列
#include "deck.h"  // 牌組選擇大廳：DECK_SIZE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

// 視窗尺寸（與 main.c 一致）
#define SCREEN_W 1280
#define SCREEN_H 720

// render.h 將 BeginDrawing/EndDrawing 導向低解析度管線包裝；
// 本檔內部需呼叫「真正的」raylib 函式，故先解除巨集。
#undef BeginDrawing
#undef EndDrawing

// ============================================================
// 低解析度像素管線（整數 2× 放大）
// 原理：所有繪製先畫進 640×360 的 RenderTexture（以 0.5 縮放相機，
// 世界座標 1280×720 → 640×360），再以 FILTER_NEAREST 整數放大回螢幕。
// 效果：所有幾何圖形呈現復古像素顆粒感；世界／輸入座標維持 1:1。
// ============================================================
#define LOWRES_W (SCREEN_W / 2)
#define LOWRES_H (SCREEN_H / 2)

static RenderTexture2D g_lowres_rt = { 0 };
static bool g_lowres_ready = false;   // 已嘗試初始化
static bool g_lowres_ok = false;      // 管線可用（false → 退回直接繪製）
static bool g_lowres_active = false;  // 目前幀是否處於低解析度管線（字型包裝用）

// ============================================================
// 牌組選擇大廳（Supercell 風格覆蓋層）狀態
// render_draw_card 偵測到牌組選擇版面（w>=100 且 y<550）時點亮；
// render_end_drawing 在管線內加畫一層皇室戰爭風大廳。
// ============================================================
static bool g_dsActive = false;          // 本幀偵測到牌組選擇畫面
static bool g_dsSelected[CARD_COUNT];    // 選取狀態鏡像（來自 render_draw_card 的 selected 參數）
static int  g_dsDiff = AI_DIFF_NORMAL;   // 難度鏡像（滑鼠點擊同幀鏡像）
static int  g_dsArena = 0;               // 場景鏡像
static bool g_dsPrevFrame = false;       // 上一幀是否為牌組選擇畫面（偵測進出）
static SaveData g_dsSave;                // 存檔鏡像（統計列用）

// 牌組選擇版面偵測：戰鬥手牌為 90×100 @ y=600、NEXT 預覽 60×70 @ y≈625，
// 皆不滿足 w>=100 && y<550，故不會誤判。
static bool ds_is_deck_layout(float w, float y)
{
    return (w >= 100.0f && y < 550.0f);
}

// 牌組選擇大廳覆蓋層（實作於本檔下方）
static void draw_deck_select_overlay(void);

// 聖水水滴圖示（實作於本檔下方；render_draw_card 卡框升級使用）
static void ds_elixir_drop(int cx, int cy, int r, Color body, Color hi);

// 像素輪廓黑（Soul Knight 高對比：所有元素粗黑邊）
#define OUTLINE (Color){ 12, 8, 20, 255 }

// ============================================================
// CJK（繁體中文）字型支援
// - 內建像素字型只涵蓋 ASCII 32–126；含非 ASCII 位元組的字串改走系統字型。
// - 延遲載入：依序嘗試 STXIHEI → STSONG → kaiu（.ttc 檔 LoadFontEx 會
//   無聲失敗，故不列入）。LoadFontEx 只點陣化傳入的碼位，故碼位表＝
//   ASCII 32–126 ＋ 遊戲字串用到的全部唯一中文字（160 個）。
// - 低解析度管線中：中文繪製先記入佇列，2× 放大後以全解析度補繪
//   （世界座標與螢幕座標 1:1），避免半解析度下中文糊成一片。
// - 最小有效字級 16（量測與繪製一致），確保小字級中文可讀。
// - 字型全部載入失敗：退回 GetFontDefault() 盡力繪製（版面維持、可能缺字）。
// ============================================================
#define CJK_MIN_FONT_SIZE 16
#define CJK_QUEUE_MAX    1024
#define CJK_TEXT_MAX     96

static Font g_cjk_font = { 0 };
static bool g_cjk_ready = false;

// 遊戲字串用到的全部唯一中文／全角字元（由原始碼字串常數萃取）
static const int CJK_CODEPOINTS[] = {
    0xFF01, 0xFF0C, 0xFF1A, 0xFF1B, 0x4E00, 0x4E86, 0x4EBA, 0x4E09, 0x4E0B, 0x58EB,
    0x5927, 0x5973, 0x5C0F, 0x5DF2, 0x5F13, 0x4E0D, 0x4E2D, 0x5207, 0x624B, 0x65B9,
    0x6C34, 0x706B, 0x738B, 0x4E14, 0x4EE5, 0x51FA, 0x52A0, 0x5361, 0x53EF, 0x5931,
    0x5DE8, 0x5E03, 0x5E73, 0x5E7C, 0x6253, 0x672A, 0x751F, 0x76AE, 0x4E1F, 0x4EFB,
    0x5148, 0x5171, 0x51B0, 0x5728, 0x6210, 0x6536, 0x8001, 0x884C, 0x4F4D, 0x4F55,
    0x4F60, 0x5175, 0x56F0, 0x5747, 0x5B8C, 0x6211, 0x5230, 0x548C, 0x59CB, 0x6797,
    0x679C, 0x6B66, 0x6CB3, 0x6CD5, 0x7267, 0x7684, 0x77E5, 0x8FD1, 0x96E8, 0x51A0,
    0x5F8C, 0x6309, 0x7687, 0x7F8E, 0x82F1, 0x8CA0, 0x91CD, 0x9996, 0x500B, 0x54E5,
    0x5BB6, 0x5E2B, 0x5EA7, 0x6642, 0x6C23, 0x7832, 0x7834, 0x795E, 0x7F3A, 0x8FF7,
    0x9B25, 0x570B, 0x5F35, 0x5F97, 0x5F9E, 0x6557, 0x6876, 0x6BBA, 0x6DAF, 0x7403,
    0x7B2C, 0x7D44, 0x8853, 0x88AB, 0x901A, 0x90E8, 0x91CE, 0x52DD, 0x55AE, 0x5834,
    0x5C31, 0x63DB, 0x666E, 0x6700, 0x7121, 0x724C, 0x9032, 0x958B, 0x9593, 0x96C4,
    0x5854, 0x65B0, 0x6BC0, 0x7F6E, 0x7F72, 0x8056, 0x89E3, 0x8FB2, 0x96FB, 0x6467,
    0x69CD, 0x6EFE, 0x6EFF, 0x78C1, 0x9818, 0x6575, 0x7BAD, 0x8C6C, 0x9AB7, 0x6230,
    0x64C7, 0x6A5F, 0x7CD6, 0x8F38, 0x9078, 0x96A8, 0x9F8D, 0x64CA, 0x7372, 0x7E3D,
    0x8CFD, 0x971C, 0x9EDE, 0x7C21, 0x85CF, 0x9396, 0x9A0E, 0x96E3, 0x8D0F, 0x9ACF,
};

static void cjk_font_init(void)
{
    if (g_cjk_ready) return;
    g_cjk_ready = true;

    // 碼位表：ASCII 32–126（95 個）＋ 中文字（160 個）
    int cps[95 + 160];
    int n = 0;
    for (int cp = 32; cp <= 126; cp++) cps[n++] = cp;
    for (int i = 0; i < (int)(sizeof(CJK_CODEPOINTS) / sizeof(CJK_CODEPOINTS[0])); i++)
        cps[n++] = CJK_CODEPOINTS[i];

    static const char *candidates[] = {
        "C:/Windows/Fonts/STXIHEI.TTF",   // 細黑體：筆畫清晰，首選
        "C:/Windows/Fonts/STSONG.TTF",    // 宋體備援
        "C:/Windows/Fonts/kaiu.ttf",      // 楷體備援
    };
    for (int i = 0; i < 3; i++) {
        g_cjk_font = LoadFontEx(candidates[i], 64, cps, n);
        if (g_cjk_font.texture.id != 0) break;
    }
    // 全部失敗：g_cjk_font 保持空 → 呼叫端退回 GetFontDefault()
}

// 字串是否含非 ASCII 位元組（UTF-8 中文等）
static bool str_has_cjk(const char *txt)
{
    for (const unsigned char *p = (const unsigned char *)txt; *p; p++)
        if (*p >= 0x80) return true;
    return false;
}

// 中文有效字級（最小 16，確保可讀；量測與繪製共用）
static int cjk_eff_size(int fontSize)
{
    return fontSize < CJK_MIN_FONT_SIZE ? CJK_MIN_FONT_SIZE : fontSize;
}

// 中文繪製佇列項目（低解析度管線期間記錄，放大後全解析度補繪）
typedef struct {
    char txt[CJK_TEXT_MAX];
    int x, y, fontSize;
    Color tint;
} CjkDrawItem;
static CjkDrawItem g_cjkQueue[CJK_QUEUE_MAX];
static int g_cjkQueueN = 0;

// 繪製單一段中文（8 方向黑描邊，偏移隨字級縮放）
static void cjk_draw_one(const char *txt, int x, int y, int fontSize, Color tint)
{
    Font f = (g_cjk_font.texture.id != 0) ? g_cjk_font : GetFontDefault();
    float fs = (float)cjk_eff_size(fontSize);
    int off = (int)(fs / 8.0f);
    if (off < 1) off = 1;
    Color oc = OUTLINE;
    oc.a = tint.a;
    for (int ox = -1; ox <= 1; ox++)
        for (int oy = -1; oy <= 1; oy++)
            if (ox != 0 || oy != 0)
                DrawTextEx(f, txt,
                           (Vector2){ (float)x + ox * off, (float)y + oy * off },
                           fs, 0, oc);
    DrawTextEx(f, txt, (Vector2){ (float)x, (float)y }, fs, 0, tint);
}

// 記錄中文繪製（管線啟用時入佇列，否則直接繪製）
static void cjk_draw(const char *txt, int x, int y, int fontSize, Color tint)
{
    cjk_font_init();
    if (g_lowres_active && g_cjkQueueN < CJK_QUEUE_MAX) {
        CjkDrawItem *it = &g_cjkQueue[g_cjkQueueN++];
        int len = 0;
        while (txt[len] && len < CJK_TEXT_MAX - 1) len++;
        for (int i = 0; i < len; i++) it->txt[i] = txt[i];
        it->txt[len] = '\0';
        it->x = x; it->y = y; it->fontSize = fontSize; it->tint = tint;
    } else {
        cjk_draw_one(txt, x, y, fontSize, tint);
    }
}

void render_begin_drawing(void)
{
    // 每幀重置牌組選擇偵測（由 render_draw_card 重新點亮）
    g_dsActive = false;
    g_cjkQueueN = 0;   // 清空中文繪製佇列

    if (!g_lowres_ready) {
        g_lowres_rt = LoadRenderTexture(LOWRES_W, LOWRES_H);
        if (g_lowres_rt.texture.id != 0) {
            SetTextureFilter(g_lowres_rt.texture, TEXTURE_FILTER_POINT);
            g_lowres_ok = true;
        }
        g_lowres_ready = true;
    }

    if (!g_lowres_ok) {
        // 初始化失敗：退回直接繪製（無低解析度效果）
        g_lowres_active = false;
        BeginDrawing();
        return;
    }

    g_lowres_active = true;
    BeginTextureMode(g_lowres_rt);

    // 0.5 縮放相機：世界座標（1280×720）線性映射到低解析度緩衝（640×360）
    Camera2D cam = { 0 };
    cam.offset = (Vector2){ 0.0f, 0.0f };
    cam.target = (Vector2){ 0.0f, 0.0f };
    cam.rotation = 0.0f;
    cam.zoom = 0.5f;
    BeginMode2D(cam);
}

void render_end_drawing(void)
{
    if (!g_lowres_ok) {
        g_lowres_active = false;
        EndDrawing();
        return;
    }

    // 牌組選擇大廳：在管線內、EndMode2D 前加畫 Supercell 風格覆蓋層
    // （世界座標 1280×720，由 0.5 縮放相機映射進低解析度緩衝）。
    if (g_dsActive) {
        // 首次進入大廳：載入存檔鏡像，初始化難度／場景選取
        // （main.c 啟動時已從存檔還原 aiDiff／arenaTheme，兩邊一致）
        if (!g_dsPrevFrame) {
            if (!save_load(&g_dsSave)) save_default(&g_dsSave);
            if (g_dsSave.difficulty >= 0 && g_dsSave.difficulty < AI_DIFF_COUNT)
                g_dsDiff = g_dsSave.difficulty;
            if (g_dsSave.arenaTheme >= 0 && g_dsSave.arenaTheme < ARENA_THEME_COUNT)
                g_dsArena = g_dsSave.arenaTheme;
        }
        draw_deck_select_overlay();
    }
    g_dsPrevFrame = g_dsActive;

    EndMode2D();
    EndTextureMode();

    // 整數 2× 放大到低解析度影像到螢幕（FILTER_NEAREST，無模糊）
    BeginDrawing();
    ClearBackground(BLANK);
    // RenderTexture 內容上下相反，以負高度來源矩形翻正
    Rectangle src = { 0.0f, 0.0f,
                      (float)g_lowres_rt.texture.width,
                      -(float)g_lowres_rt.texture.height };
    DrawTexturePro(g_lowres_rt.texture, src,
                   (Rectangle){ 0.0f, 0.0f, (float)SCREEN_W, (float)SCREEN_H },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);

    // 中文文字全解析度補繪（佇列於管線期間記錄；世界座標＝螢幕座標 1:1）
    for (int i = 0; i < g_cjkQueueN; i++)
        cjk_draw_one(g_cjkQueue[i].txt, g_cjkQueue[i].x, g_cjkQueue[i].y,
                     g_cjkQueue[i].fontSize, g_cjkQueue[i].tint);

    EndDrawing();

    g_lowres_active = false;
}

// Q 版角色視覺放大倍率：只影響繪製大小，邏輯判定（碰撞／攻擊距離）不變
#define UNIT_VIS_SCALE 1.4f

// 糖果灑點顏色盤（彩帶／粒子用）
static const Color SPRINKLE_COLORS[5] = {
    { 255, 105, 140, 255 },   // 草莓粉
    { 255, 190,  60, 255 },   // 檸檬黃
    { 120, 205, 120, 255 },   // 蘋果綠
    { 130, 160, 255, 255 },   // 藍
    { 255, 140, 200, 255 },   // 桃紅
};

// 確定性雜湊：同一格座標永遠得到同一個 0~1 的值，
// 用於地板紋理／裝飾配置，避免每幀閃爍。
static float candy_hash(int x, int y, int salt)
{
    unsigned int h = (unsigned int)(x * 374761393u + y * 668265263u + salt * 2246822519u);
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xFFFFu) / 65535.0f;
}

static Color fade(Color c, int a)
{
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    c.a = (unsigned char)a;
    return c;
}

// 朝白色混合（受光面）
static Color col_lighten(Color c, float amt)
{
    return (Color){
        (unsigned char)(c.r + (255 - c.r) * amt),
        (unsigned char)(c.g + (255 - c.g) * amt),
        (unsigned char)(c.b + (255 - c.b) * amt),
        c.a
    };
}

// 朝黑色混合（陰影面）
static Color col_darken(Color c, float amt)
{
    return (Color){
        (unsigned char)(c.r * (1.0f - amt)),
        (unsigned char)(c.g * (1.0f - amt)),
        (unsigned char)(c.b * (1.0f - amt)),
        c.a
    };
}

// 像素矩形（無反鋸齒的方塊，像素風基礎）
static void px(int x, int y, int w, int h, Color c)
{
    DrawRectangle(x, y, w, h, c);
}

// 像素圓盤（硬邊圓、無反鋸齒）：逐列組裝，半寬 = floor(sqrt(r²-dy²))
void render_px_disc(int cx, int cy, int r, Color c)
{
    if (r < 0) return;
    for (int dy = -r; dy <= r; dy++) {
        int w = (int)sqrtf((float)(r * r - dy * dy));
        DrawRectangle(cx - w, cy + dy, 2 * w + 1, 1, c);
    }
}

// 像素圓環（硬邊圓形輪廓，中點圓演算法、8 向對稱）
void render_px_ring(int cx, int cy, int r, Color c)
{
    if (r < 1) return;
    int x = r, y = 0, err = 1 - r;
    while (x >= y) {
        DrawRectangle(cx + x, cy + y, 1, 1, c);
        DrawRectangle(cx - x, cy + y, 1, 1, c);
        DrawRectangle(cx + x, cy - y, 1, 1, c);
        DrawRectangle(cx - x, cy - y, 1, 1, c);
        DrawRectangle(cx + y, cy + x, 1, 1, c);
        DrawRectangle(cx - y, cy + x, 1, 1, c);
        DrawRectangle(cx + y, cy - x, 1, 1, c);
        DrawRectangle(cx - y, cy - x, 1, 1, c);
        y++;
        if (err < 0) err += 2 * y + 1;
        else { x--; err += 2 * (y - x) + 1; }
    }
}

// ============================================================
// 程序化像素字型（5×7 字形、6×8 儲存格；ASCII 32–126）
// 每個字形為 7 列 × 5 字元的字串（'#' 實心、'.' 空白），列以空格分隔。
// 分三段存放，font_glyph() 依 codepoint 取用。
// ============================================================
static const char *FONT_ART_1[32] = {
    "..... ..... ..... ..... ..... ..... .....","..#.. ..#.. ..#.. ..#.. ..#.. ..... ..#..",
    ".#.#. .#.#. ..... ..... ..... ..... .....",".#.#. .#.#. ##### .#.#. ##### .#.#. .#.#.",
    "..#.. .#### #.#.. .###. ..#.# ####. ..#..","##..# ##.#. ...#. ..#.. .#... .#.## #..##",
    ".##.. #..#. #.#.. .#... #.#.# #..#. .##.#","..#.. ..#.. ..... ..... ..... ..... .....",
    "..#.. .#... .#... .#... .#... .#... ..#..","..#.. ...#. ...#. ...#. ...#. ...#. ..#..",
    "..... ..#.. #.#.# .###. #.#.# ..#.. .....","..... ..#.. ..#.. ##### ..#.. ..#.. .....",
    "..... ..... ..... ..... ..##. ..#.. .#...","..... ..... ..... .###. ..... ..... .....",
    "..... ..... ..... ..... ..... .##.. .##..","....# ...#. ...#. ..#.. .#... .#... #....",
    ".###. #...# #..## #.#.# ##..# #...# .###.","..#.. .##.. ..#.. ..#.. ..#.. ..#.. .###.",
    ".###. #...# ....# ...#. ..#.. .#... #####",".###. #...# ....# ..##. ....# #...# .###.",
    "...#. ..##. .#.#. #..#. ##### ...#. ...#.","##### #.... ####. ....# ....# #...# .###.",
    "..##. .#... #.... ####. #...# #...# .###.","##### ....# ...#. ..#.. .#... .#... .#...",
    ".###. #...# #...# .###. #...# #...# .###.",".###. #...# #...# .#### ....# ...#. .##..",
    "..... ..#.. ..#.. ..... ..#.. ..#.. .....","..... ..#.. ..#.. ..... ..#.. ..#.. .#...",
    "....# ...#. ..#.. .#... ..#.. ...#. ....#","..... ..... ##### ..... ##### ..... .....",
    "#.... .#... ..#.. ...#. ..#.. .#... #....",".###. #...# ....# ...#. ..#.. ..... ..#..",
};

static const char *FONT_ART_2[32] = {
    ".###. #...# #.### #.#.# #.### #.... .###.","..#.. .#.#. #...# #...# ##### #...# #...#",
    "####. #...# #...# ####. #...# #...# ####.",".###. #...# #.... #.... #.... #...# .###.",
    "####. #...# #...# #...# #...# #...# ####.","##### #.... #.... ####. #.... #.... #####",
    "##### #.... #.... ####. #.... #.... #....",".###. #...# #.... #.### #...# #...# .###.",
    "#...# #...# #...# ##### #...# #...# #...#",".###. ..#.. ..#.. ..#.. ..#.. ..#.. .###.",
    "..### ....# ....# ....# ....# #...# .###.","#...# #..#. #.#.. ##... #.#.. #..#. #...#",
    "#.... #.... #.... #.... #.... #.... #####","#...# ##.## #.#.# #.#.# #...# #...# #...#",
    "#...# ##..# #.#.# #..## #...# #...# #...#",".###. #...# #...# #...# #...# #...# .###.",
    "####. #...# #...# ####. #.... #.... #....",".###. #...# #...# #...# #.#.# #..#. .##.#",
    "####. #...# #...# ####. #.#.. #..#. #...#",".###. #...# #.... .###. ....# #...# .###.",
    "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#..","#...# #...# #...# #...# #...# #...# .###.",
    "#...# #...# #...# #...# #...# .#.#. ..#..","#...# #...# #...# #.#.# #.#.# ##.## #...#",
    "#...# #...# .#.#. ..#.. .#.#. #...# #...#","#...# #...# .#.#. ..#.. ..#.. ..#.. ..#..",
    "##### ....# ...#. ..#.. .#... #.... #####",".###. .#... .#... .#... .#... .#... .###.",
    "#.... #.... .#... .#... ..#.. ...#. ....#",".###. ...#. ...#. ...#. ...#. ...#. .###.",
    "..#.. .#.#. #...# ..... ..... ..... .....","..... ..... ..... ..... ..... ..... #####",
};

static const char *FONT_ART_3[31] = {
    ".#... .#... ..... ..... ..... ..... .....","..... ..... .###. ....# .#### #...# .####",
    "#.... #.... ####. #...# #...# #...# ####.","..... ..... .###. #.... #.... #.... .###.",
    "....# ....# .#### #...# #...# #...# .####","..... ..... .###. #...# ##### #.... .###.",
    "..##. .#..# .#... ####. .#... .#... .#...","..... .###. #...# #...# .#### ....# .###.",
    "#.... #.... ####. #...# #...# #...# #...#","..#.. ..... ..#.. ..#.. ..#.. ..#.. ..#..",
    "....# ..... ....# ....# ....# #...# .###.","#.... #.... #..#. #.#.. ##... #.#.. #..#.",
    ".##.. ..#.. ..#.. ..#.. ..#.. ..#.. .###.","..... ..... ##.## #.#.# #.#.# #.#.# #.#.#",
    "..... ..... #.##. ##..# #...# #...# #...#","..... ..... .###. #...# #...# #...# .###.",
    "..... ####. #...# #...# ####. #.... #....","..... .#### #...# #...# .#### ....# ....#",
    "..... ..... #.##. ##... #.... #.... #....","..... ..... .#### #.... .###. ....# ####.",
    "..... .#... ###.. .#... .#... .#... ..##.","..... ..... #...# #...# #...# #...# .###.",
    "..... ..... #...# #...# #...# .#.#. ..#..","..... ..... #...# #...# #.#.# ##.## #...#",
    "..... ..... #...# .#.#. ..#.. .#.#. #...#","..... #...# #...# #...# .#### ....# .###.",
    "..... ..... ##### ...#. ..#.. .#... #####","..##. ..#.. ..#.. .#... ..#.. ..#.. ..##.",
    "..#.. ..#.. ..#.. ..#.. ..#.. ..#.. ..#..",".##.. ..#.. ..#.. ...#. ..#.. ..#.. .##..",
    "..... .#..# #.#.# #..#. ..... ..... .....",
};

// 依 codepoint（ASCII 32–126）取字形字串；超出範圍回傳 NULL。
static const char *font_glyph(int cp)
{
    int i = cp - 32;
    if (i < 0 || i > 94) return NULL;
    if (i < 32) return FONT_ART_1[i];
    if (i < 64) return FONT_ART_2[i - 32];
    return FONT_ART_3[i - 64];
}

// ============================================================
// 像素字型建構與繪製包裝（render.h 將 DrawText/MeasureText 導向此处）
// - 延遲初始化：首次呼叫時用 FONT_ART 建 95 字形 570×8 點陣圖
// - fontSize 無條件捨入為 8 的倍數（scale = fontSize/8，最小 1）
// - 內建 8 方向黑描邊（偏移 ±scale），描邊透明度跟隨文字 alpha
// - 建構失敗時退回 raylib 預設字型（內部一律用 DrawTextEx，避免遞迴）
// ============================================================
static Font g_pixel_font = { 0 };
static bool g_font_ready = false;

static void pixel_font_init(void)
{
    if (g_font_ready) return;
    g_font_ready = true;

    // 95 個字形（ASCII 32–126）排成 570×8 點陣圖，每字形 6×8 儲存格
    Image img = GenImageColor(95 * 6, 8, BLANK);
    if (img.data == NULL) return;

    for (int i = 0; i < 95; i++) {
        const char *art = font_glyph(32 + i);
        if (art == NULL) continue;
        int row = 0, col = 0;
        for (const char *p = art; *p != '\0'; p++) {
            if (*p == ' ') continue;              // 列分隔符
            if (*p == '#' && row < 8)
                ImageDrawPixel(&img, i * 6 + col, row, WHITE);
            col++;
            if (col == 5) { col = 0; row++; }
        }
    }

    g_pixel_font.texture = LoadTextureFromImage(img);
    UnloadImage(img);
    if (g_pixel_font.texture.id == 0) return;
    SetTextureFilter(g_pixel_font.texture, TEXTURE_FILTER_POINT);

    g_pixel_font.baseSize = 8;
    g_pixel_font.glyphCount = 95;
    g_pixel_font.glyphPadding = 0;
    g_pixel_font.glyphs = calloc(95, sizeof(GlyphInfo));
    g_pixel_font.recs = calloc(95, sizeof(Rectangle));
    if (g_pixel_font.glyphs == NULL || g_pixel_font.recs == NULL) {
        UnloadTexture(g_pixel_font.texture);
        g_pixel_font = (Font){ 0 };
        return;
    }
    for (int i = 0; i < 95; i++) {
        g_pixel_font.glyphs[i].value = 32 + i;
        g_pixel_font.glyphs[i].offsetX = 0;
        g_pixel_font.glyphs[i].offsetY = 0;
        g_pixel_font.glyphs[i].advanceX = 0;      // 0 → 以 recs 寬度（6px）當 advance
        g_pixel_font.recs[i] = (Rectangle){ (float)(i * 6), 0, 6, 8 };
    }
}

// 像素字型文字繪製（內建 8 方向黑描邊）；描邊 alpha 跟隨 tint.a
// scale 計算：低解析度管線啟用時，最小 scale 設為 2，確保每個字形紋素
// 至少對應 1 個低解析度像素（否則 0.5 縮放會丟棄一半紋素、字形破碎）。
static int pixel_font_scale(int fontSize)
{
    int scale = fontSize / 8;
    if (scale < 1) scale = 1;
    if (g_lowres_active && scale < 2) scale = 2;
    return scale;
}

void render_draw_text_pretty(const char *txt, int x, int y, int fontSize, Color tint)
{
    // 含中文／非 ASCII：改走 CJK 字型路徑（管線期間入佇列，全解析度補繪）
    if (str_has_cjk(txt)) {
        cjk_draw(txt, x, y, fontSize, tint);
        return;
    }
    pixel_font_init();
    if (g_pixel_font.texture.id == 0) {
        // 建構失敗：退回預設字型（無描邊）
        DrawTextEx(GetFontDefault(), txt, (Vector2){ (float)x, (float)y },
                   (float)fontSize, 0, tint);
        return;
    }
    int scale = pixel_font_scale(fontSize);
    float fs = (float)(scale * 8);

    // 8 方向黑描邊（偏移 ±scale，alpha 與內文一致）
    Color oc = OUTLINE;
    oc.a = tint.a;
    for (int ox = -1; ox <= 1; ox++)
        for (int oy = -1; oy <= 1; oy++)
            if (ox != 0 || oy != 0)
                DrawTextEx(g_pixel_font, txt,
                           (Vector2){ (float)x + ox * scale, (float)y + oy * scale },
                           fs, 0, oc);
    DrawTextEx(g_pixel_font, txt, (Vector2){ (float)x, (float)y }, fs, 0, tint);
}

// 像素字型文字寬度量測（與 render_draw_text_pretty 的尺寸對應一致）
int render_measure_text_pretty(const char *txt, int fontSize)
{
    // 中文：以 CJK 字型在有效字級下量測（與繪製一致）
    if (str_has_cjk(txt)) {
        cjk_font_init();
        Font f = (g_cjk_font.texture.id != 0) ? g_cjk_font : GetFontDefault();
        return (int)MeasureTextEx(f, txt, (float)cjk_eff_size(fontSize), 0).x;
    }
    pixel_font_init();
    if (g_pixel_font.texture.id == 0)
        return (int)MeasureTextEx(GetFontDefault(), txt, (float)fontSize, 0).x;
    int scale = pixel_font_scale(fontSize);
    return (int)MeasureTextEx(g_pixel_font, txt, (float)(scale * 8), 0).x;
}

// 帶黑描邊的文字（淺/深底都清晰可讀）——委派給像素字型包裝（內建黑描邊）
static void draw_text_outline(const char *txt, int x, int y, int fontSize,
                              Color fill, Color outline)
{
    (void)outline;   // 像素字型包裝內建固定黑描邊
    render_draw_text_pretty(txt, x, y, fontSize, fill);
}

// 像素風文字（含 8 方向黑描邊），必要時「水平壓縮」以塞進 maxWidth。
// 卡名過長時逐字縮小前進距（advance），讓名稱留在自己的版面槽內，
// 避免與相鄰卡牌的名稱重疊。低解析度管線最小字級為 scale 2，無法再縮小
// 字形，故以壓縮間距取代縮字級；名稱仍完整、可讀。
// 中文版本：以 CJK 字型量測；壓縮時逐字解碼 UTF-8 後走 CJK 繪製路徑。
static void draw_text_outline_fit(const char *txt, int x, int y, int fontSize,
                                  int maxWidth, Color fill)
{
    // --- 中文路徑 ---
    if (str_has_cjk(txt)) {
        cjk_font_init();
        Font f = (g_cjk_font.texture.id != 0) ? g_cjk_font : GetFontDefault();
        float fs = (float)cjk_eff_size(fontSize);
        int natural = (int)MeasureTextEx(f, txt, fs, 0).x;
        if (natural <= maxWidth) {
            draw_text_outline(txt, x, y, fontSize, fill, OUTLINE);
            return;
        }
        // 壓縮：逐字（UTF-8 解碼）繪製，前進距 = maxWidth / 字數
        int chars = 0;
        {
            const unsigned char *p = (const unsigned char *)txt;
            while (*p) {
                int blen = 1;
                if ((*p & 0xE0) == 0xC0) blen = 2;
                else if ((*p & 0xF0) == 0xE0) blen = 3;
                else if ((*p & 0xF8) == 0xF0) blen = 4;
                p += blen;
                chars++;
            }
        }
        if (chars <= 1) {
            draw_text_outline(txt, x, y, fontSize, fill, OUTLINE);
            return;
        }
        float step = (float)maxWidth / (float)chars;
        if (step < 8.0f) step = 8.0f;
        float cx = (float)x;
        const unsigned char *p = (const unsigned char *)txt;
        for (int i = 0; i < chars && *p; i++) {
            int blen = 1;
            if ((*p & 0xE0) == 0xC0) blen = 2;
            else if ((*p & 0xF0) == 0xE0) blen = 3;
            else if ((*p & 0xF8) == 0xF0) blen = 4;
            char ch[5];
            for (int k = 0; k < blen; k++) ch[k] = (char)p[k];
            ch[blen] = '\0';
            if (p[0] != ' ')
                cjk_draw(ch, (int)cx, y, fontSize, fill);
            cx += step;
            p += blen;
        }
        return;
    }

    // --- ASCII 像素字型路徑 ---
    pixel_font_init();
    if (g_pixel_font.texture.id == 0) {
        draw_text_outline(txt, x, y, fontSize, fill, OUTLINE);
        return;
    }
    int scale = pixel_font_scale(fontSize);
    float fs = (float)(scale * 8);
    int natural = (int)MeasureTextEx(g_pixel_font, txt, fs, 0).x;

    // 不需壓縮：走一般整串繪製（含內建描邊，效率較佳）
    int len = 0;
    while (txt[len]) len++;
    if (natural <= maxWidth || len <= 1) {
        draw_text_outline(txt, x, y, fontSize, fill, OUTLINE);
        return;
    }

    // 壓縮：逐字繪製，前進距 = maxWidth / 字數（下限 6，避免字形完全重疊）
    float step = (float)maxWidth / (float)len;
    if (step < 6.0f) step = 6.0f;

    Color oc = OUTLINE;
    oc.a = fill.a;
    float cx = (float)x;
    for (int i = 0; i < len; i++) {
        char ch[2] = { txt[i], '\0' };
        if (ch[0] != ' ') {
            for (int ox = -1; ox <= 1; ox++)
                for (int oy = -1; oy <= 1; oy++)
                    if (ox != 0 || oy != 0)
                        DrawTextEx(g_pixel_font, ch,
                                   (Vector2){ cx + ox * scale, (float)y + oy * scale },
                                   fs, 0, oc);
            DrawTextEx(g_pixel_font, ch, (Vector2){ cx, (float)y }, fs, 0, fill);
        }
        cx += step;
    }
}

// 像素火炬：木杖＋閃爍火焰（黃/橘/白核心）＋光暈。
// (x, y)＝火焰底部中心；t＝GetTime()；seed 讓多支火炬錯開閃爍。
static void draw_torch(float x, float y, float t, int seed)
{
    float flick = 0.55f + 0.45f * sinf(t * 11.0f + seed * 2.7f)
                        + 0.20f * sinf(t * 23.0f + seed * 1.1f);
    if (flick < 0.0f) flick = 0.0f;

    // 光暈（兩層半透明橘圓）
    DrawCircle((int)x, (int)(y - 3), (int)(9 + flick * 4), (Color){ 255, 150, 50, 30 });
    DrawCircle((int)x, (int)(y - 3), (int)(5 + flick * 2), (Color){ 255, 200, 90, 55 });

    // 木杖（深棕＋黑邊）
    px((int)x - 2, (int)y, 5, 9, OUTLINE);
    px((int)x - 1, (int)y + 1, 3, 7, (Color){ 74, 50, 34, 255 });

    // 火焰（像素堆疊：橘外層→黃中層→白核心，高度隨閃爍變化）
    int fh = 4 + (int)(flick * 4);
    px((int)x - 3, (int)y - fh, 7, fh, (Color){ 255, 120, 40, 255 });
    px((int)x - 2, (int)y - fh + 1, 5, fh - 1, (Color){ 255, 190, 60, 255 });
    px((int)x - 1, (int)y - fh + 2, 3, fh - 2, (Color){ 255, 240, 160, 255 });
    // 火星（隨機飄散的小像素）
    float spark = sinf(t * 7.0f + seed * 3.1f);
    if (spark > 0.3f)
        px((int)x + (int)(spark * 4), (int)y - fh - 3, 2, 2, (Color){ 255, 210, 120, 200 });
}

// 像素糖果水晶叢：主尖柱＋兩側小柱，脈動光暈。
// (x, y)＝底部中心；s＝主柱高度。
static void draw_crystal_cluster(float x, float y, float s, Color c, float t, int seed)
{
    float pulse = 0.55f + 0.45f * sinf(t * 2.2f + seed * 1.3f);
    // 光暈
    DrawCircle((int)x, (int)(y - s * 0.5f), (int)(s * 1.5f), fade(c, (int)(26 * pulse)));
    DrawCircle((int)x, (int)(y - s * 0.5f), (int)(s * 0.8f), fade(c, (int)(40 * pulse)));

    Color dark = col_darken(c, 0.55f);
    Color lite = col_lighten(c, 0.45f);

    // 主柱（黑邊＋柱身＋尖端＋高光）
    px((int)x - 3, (int)(y - s), 7, (int)s + 2, OUTLINE);
    px((int)x - 2, (int)(y - s + 1), 5, (int)s, dark);
    px((int)x - 1, (int)(y - s + 1), 3, (int)s - 1, c);
    DrawTriangle((Vector2){ x - 2, y - s + 1 }, (Vector2){ x + 2, y - s + 1 },
                 (Vector2){ x,     y - s - 4 }, c);
    px((int)x - 1, (int)(y - s + 2), 1, (int)s - 3, lite);

    // 左小柱
    px((int)x - 7, (int)(y - s * 0.55f), 5, (int)(s * 0.55f) + 2, OUTLINE);
    px((int)x - 6, (int)(y - s * 0.55f + 1), 3, (int)(s * 0.55f), dark);
    px((int)x - 6, (int)(y - s * 0.55f + 1), 1, (int)(s * 0.55f) - 1, c);
    // 右小柱
    px((int)x + 3, (int)(y - s * 0.45f), 5, (int)(s * 0.45f) + 2, OUTLINE);
    px((int)x + 4, (int)(y - s * 0.45f + 1), 3, (int)(s * 0.45f), dark);
    px((int)x + 4, (int)(y - s * 0.45f + 1), 1, (int)(s * 0.45f) - 1, c);
}

// 像素皇冠圖示（x,y 左上、s 寬）：底座＋三尖＋寶石
static void draw_crown_icon(float x, float y, float s, Color c, Color cd)
{
    int ix = (int)x, iy = (int)y, is = (int)s;
    // 三尖（黑色底＋金色尖）
    for (int i = 0; i < 3; i++) {
        float px0 = x + s * (0.06f + i * 0.32f);
        DrawTriangle((Vector2){ px0,          y + s * 0.62f },
                     (Vector2){ px0 + s*0.30f, y + s * 0.62f },
                     (Vector2){ px0 + s*0.15f, y }, OUTLINE);
        DrawTriangle((Vector2){ px0 + s*0.05f, y + s * 0.60f },
                     (Vector2){ px0 + s*0.25f, y + s * 0.60f },
                     (Vector2){ px0 + s*0.15f, y + s * 0.10f }, c);
    }
    // 底座
    px(ix, iy + (int)(s * 0.55f), is, (int)(s * 0.42f), OUTLINE);
    px(ix + 1, iy + (int)(s * 0.55f) + 1, is - 2, (int)(s * 0.42f) - 2, c);
    px(ix + 1, iy + (int)(s * 0.55f) + 1, is - 2, 1, col_lighten(c, 0.4f));
    // 寶石
    px(ix + is / 2 - 1, iy + (int)(s * 0.62f), 3, 3, cd);
}

// 地牢側面板：MC 石磚地板＋星塵閃光＋水晶＋火炬＋廢棄物堆。
// (x0,y0,w,h)＝區域；seed 決定配置；frost 保留參數（兩主題統一石灰色）。
static void draw_dungeon_side(float x0, float y0, float w, float h, int seed, bool frost)
{
    (void)frost;   // 側面板兩主題統一為中性石灰
    Color base  = (Color){ 40, 40, 44, 255 };
    Color slabA = (Color){ 72, 72, 76, 255 };
    Color slabB = (Color){ 62, 62, 66, 255 };
    Color slabC = (Color){ 82, 82, 86, 255 };

    px((int)x0, (int)y0, (int)w, (int)h, base);

    // 石塊地板（64×48 大石磚，雜湊決定深淺＋裂縫）
    const int SW = 64, SH = 48;
    for (int sy = 0; sy * SH < h; sy++) {
        for (int sx = 0; sx * SW < w; sx++) {
            float bx = x0 + sx * SW, by = y0 + sy * SH;
            int bw = (int)((sx * SW + SW <= w) ? SW : w - sx * SW);
            int bh = (int)((sy * SH + SH <= h) ? SH : h - sy * SH);
            if (bw < 8 || bh < 8) continue;
            float hv = candy_hash(sx + seed * 31, sy + seed * 57, 3);
            Color sc = (hv < 0.33f) ? slabA : (hv < 0.66f) ? slabB : slabC;
            px((int)bx + 2, (int)by + 2, bw - 4, bh - 4, sc);
            // 石塊上緣高光／下緣陰影（像素立體感）
            px((int)bx + 2, (int)by + 2, bw - 4, 2, col_lighten(sc, 0.12f));
            px((int)bx + 2, (int)by + bh - 4, bw - 4, 2, col_darken(sc, 0.35f));
            // 裂縫（部分石塊）
            if (hv > 0.72f) {
                int cxp = (int)(bx + 10 + candy_hash(sx, sy, 11) * (bw - 24));
                int cyp = (int)(by + 8 + candy_hash(sx, sy, 13) * (bh - 16));
                px(cxp, cyp, 2, 8, col_darken(sc, 0.6f));
                px(cxp + 2, cyp + 6, 2, 6, col_darken(sc, 0.6f));
            }
        }
    }

    // 星塵閃光（地下星塵：小亮點隨時間呼吸）
    float t = GetTime();
    for (int i = 0; i < 26; i++) {
        float sxp = x0 + candy_hash(i, seed, 21) * w;
        float syp = y0 + candy_hash(i, seed + 9, 23) * h;
        float tw = 0.5f + 0.5f * sinf(t * 1.7f + i * 1.9f);
        Color sc = (Color){ 205, 205, 210, 255 };
        px((int)sxp, (int)syp, 2, 2, fade(sc, (int)(60 + tw * 120)));
    }

    // 發光水晶叢（地牢點綴；中性灰水晶）
    Color crys = (Color){ 155, 155, 162, 255 };
    for (int i = 0; i < 4; i++) {
        float cxp = x0 + 30 + candy_hash(i, seed + 3, 29) * (w - 60);
        float cyp = y0 + 40 + candy_hash(i, seed + 5, 31) * (h - 80);
        draw_crystal_cluster(cxp, cyp, 10 + candy_hash(i, seed, 37) * 8, crys, t, i + seed);
    }

    // 壁掛火炬（上下兩區）
    for (int i = 0; i < 3; i++) {
        float txp = x0 + 40 + candy_hash(i, seed + 7, 41) * (w - 80);
        float typ = y0 + 50 + candy_hash(i, seed + 11, 43) * (h - 100);
        draw_torch(txp, typ, t, i + seed * 3);
    }

    // 廢棄物堆（碎brick＋骨頭＋糖果紙：像素雜物）
    for (int i = 0; i < 5; i++) {
        float jx = x0 + 20 + candy_hash(i, seed + 13, 47) * (w - 40);
        float jy = y0 + 30 + candy_hash(i, seed + 17, 53) * (h - 60);
        Color junk = (Color){ 96, 96, 100, 255 };
        px((int)jx, (int)jy, 6, 4, junk);
        px((int)jx + 5, (int)jy + 2, 4, 3, col_darken(junk, 0.3f));
        px((int)jx + 2, (int)jy - 3, 3, 3, col_lighten(junk, 0.25f));
        if (candy_hash(i, seed, 59) > 0.5f) {
            // 碎石小包（亮灰）
            px((int)jx - 4, (int)jy + 1, 4, 3,
               (i % 2) ? (Color){ 168, 168, 174, 255 } : (Color){ 128, 128, 134, 255 });
        }
    }
}
// ============================================================
// Part 1.5：粒子系統（前置定義，供 combat fx／hit feedback 使用）
// ============================================================
typedef struct {
    float x, y, vx, vy;
    float life, maxLife;
    float size;
    Color color;
    int kind;      // 0=dot 1=star 2=arrow 3=ring
    bool active;
} Particle;

#define PARTICLE_MAX 512
static Particle particles[PARTICLE_MAX];

static Particle *particle_alloc(void)
{
    for (int i = 0; i < PARTICLE_MAX; i++)
        if (!particles[i].active) return &particles[i];
    // 已滿：覆寫最老的
    Particle *oldest = &particles[0];
    float minLife = oldest->life;
    for (int i = 1; i < PARTICLE_MAX; i++)
        if (particles[i].life < minLife) { minLife = particles[i].life; oldest = &particles[i]; }
    return oldest;
}

// 部署預覽旗標：render_draw_card 記錄 selected 狀態，render_draw_arena 讀取後
// 在滑鼠位置畫像素虛線／能量預覽圈（僅視覺，不影響邏輯座標）。
static bool g_deployPreviewActive = false;

// ============================================================
// Part 2：戰場地板／熔岩河／橋／邊界牆／側面板
// ============================================================

// 地牢石磚地板（16px 棋盤格＋雜湊裂縫＋糖果結晶點）
// (x0,y0,w,h)＝區域；seed 決定紋理；frost 切換冷色調。
static void draw_floor_tiles(float x0, float y0, float w, float h, int seed, bool frost)
{
    // 高對比棋盤格：紫灰／深藍交錯，讓小兵剪影在暗地牢中清晰浮現
    Color base  = frost ? (Color){ 42, 50, 78, 255 } : (Color){ 58, 50, 84, 255 };
    Color tileA = frost ? (Color){ 92, 108, 150, 255 } : (Color){ 100, 86, 132, 255 };  // 紫灰（亮格）
    Color tileB = frost ? (Color){ 64, 78, 118, 255 } : (Color){ 68, 74, 118, 255 };    // 深藍（暗格）

    px((int)x0, (int)y0, (int)w, (int)h, base);

    const int T = (int)TILE_PX;
    for (int ty = 0; ty * T < h; ty++) {
        for (int tx = 0; tx * T < w; tx++) {
            float bx = x0 + tx * T, by = y0 + ty * T;
            int bw = (int)((tx * T + T <= w) ? T : w - tx * T);
            int bh = (int)((ty * T + T <= h) ? T : h - ty * T);
            if (bw < 4 || bh < 4) continue;
            float hv = candy_hash(tx + seed * 17, ty + seed * 29, 5);
            Color tc = ((tx + ty) & 1) ? tileA : tileB;
            // 棋盤格深淺再疊加雜湊微調
            px((int)bx, (int)by, bw, bh, tc);
            // 石磚上緣高光／下緣陰影（像素立體感）
            px((int)bx, (int)by, bw, 1, col_lighten(tc, 0.10f));
            px((int)bx, (int)by + bh - 1, bw, 1, col_darken(tc, 0.40f));
            // 裂縫（部分磚）
            if (hv > 0.78f) {
                int cxp = (int)(bx + 3 + candy_hash(tx, ty, 11) * (bw - 8));
                int cyp = (int)(by + 3 + candy_hash(tx, ty, 13) * (bh - 8));
                px(cxp, cyp, 1, 5, col_darken(tc, 0.6f));
                px(cxp + 1, cyp + 4, 1, 4, col_darken(tc, 0.6f));
            }
            // 糖果結晶點（稀疏灑在地板上）
            if (hv > 0.90f) {
                Color cc = frost ? (Color){ 130, 210, 255, 255 } : (Color){ 255, 120, 190, 255 };
                px((int)bx + 5, (int)by + 5, 2, 2, cc);
                px((int)bx + 6, (int)by + 4, 1, 1, col_lighten(cc, 0.5f));
            }
        }
    }
}

// 冰河：深藍冰底＋流動冰藍高光＋氣泡像素（兩種主題共用）。
// (x,y,w,h)＝河道；t＝GetTime()。
static void draw_syrup_river(float x, float y, float w, float h, float t)
{
    // 深底（深冰藍）
    px((int)x, (int)y, (int)w, (int)h, (Color){ 22, 46, 92, 255 });
    // 上下緣黑邊（厚像素框）
    px((int)x, (int)y, (int)w, 2, OUTLINE);
    px((int)x, (int)y + h - 2, (int)w, 2, OUTLINE);

    // 流動冰藍高光（水平冰紋，隨時間向右流動）
    float flow = t * 26.0f;
    for (int i = 0; i < 5; i++) {
        float ly = y + 4 + i * (h - 8) / 4.0f;
        float phase = flow + i * 17.0f;
        for (int sx = 0; sx < w; sx += 8) {
            float wave = sinf((sx + phase) * 0.12f) * 2.0f;
            float hv = candy_hash((int)((sx + phase) / 8), i, 31);
            if (hv > 0.55f) {
                Color nc = (i & 1) ? (Color){ 150, 210, 255, 200 } : (Color){ 90, 160, 235, 200 };
                px((int)(x + sx), (int)(ly + wave), 5, 2, nc);
            }
        }
    }
    // 氣泡像素（上浮＋閃滅）
    for (int i = 0; i < 10; i++) {
        float bx = x + candy_hash(i, 3, 41) * w;
        float bt = fmodf(t * (0.4f + candy_hash(i, 7, 43) * 0.5f) + candy_hash(i, 11, 47), 1.0f);
        float by = y + h - bt * h;
        int ba = (int)((1.0f - bt) * 180);
        px((int)bx, (int)by, 2, 2, (Color){ 215, 240, 255, ba });
    }
    // 表面高光線
    px((int)x, (int)(y + 2), (int)w, 1, (Color){ 180, 225, 255, 120 });
}

// 像素橋：石/木棧板＋厚黑邊＋橋頭火炬座。
// (x,y,w,h)＝橋範圍。
static void draw_bridge(float x, float y, float w, float h)
{
    // 橋面底色（深木棕）
    px((int)x, (int)y, (int)w, (int)h, (Color){ 60, 40, 28, 255 });
    // 木板橫紋
    for (int py = 0; py < h; py += 6) {
        px((int)x, (int)(y + py), (int)w, 1, (Color){ 40, 26, 18, 255 });
        px((int)x, (int)(y + py + 1), (int)w, 1, (Color){ 78, 54, 36, 255 });
    }
    // 厚黑邊（上下）
    px((int)x, (int)y, (int)w, 2, OUTLINE);
    px((int)x, (int)y + h - 2, (int)w, 2, OUTLINE);
    // 側邊黑邊
    px((int)x, (int)y, 2, (int)h, OUTLINE);
    px((int)x + w - 2, (int)y, 2, (int)h, OUTLINE);
    // 石墩（橋兩端加STONE）
    px((int)x - 2, (int)y, 4, (int)h, (Color){ 70, 60, 80, 255 });
    px((int)x + w - 2, (int)y, 4, (int)h, (Color){ 70, 60, 80, 255 });
    px((int)x - 2, (int)y, 4, 2, OUTLINE);
    px((int)x + w - 2, (int)y, 4, 2, OUTLINE);
    px((int)x - 2, (int)y + h - 2, 4, 2, OUTLINE);
    px((int)x + w - 2, (int)y + h - 2, 4, 2, OUTLINE);
}

// 邊界牆：厚像素 3D 石磚牆（黑外框＋上/左亮斜面＋下/右暗斜面）＋鐵刺＋糖果水晶柱。
// (x,y,w,h)＝牆範圍；frost 切換色調。
static void draw_boundary_wall(float x, float y, float w, float h, bool frost, float t)
{
    Color wall  = frost ? (Color){ 62, 74, 106, 255 } : (Color){ 70, 48, 96, 255 };
    Color wallD = col_darken(wall, 0.45f);
    Color wallL = col_lighten(wall, 0.28f);

    // 外圈厚黑邊（3D 立體框）
    px((int)x - 1, (int)y - 1, (int)w + 2, (int)h + 2, OUTLINE);
    px((int)x, (int)y, (int)w, (int)h, wall);
    // 上緣／左緣高光斜面，下緣／右緣陰影斜面
    px((int)x, (int)y, (int)w, 2, wallL);
    px((int)x, (int)y, 2, (int)h, col_lighten(wall, 0.14f));
    px((int)x, (int)y + h - 2, (int)w, 2, col_darken(wall, 0.55f));
    px((int)x + w - 2, (int)y, 2, (int)h, col_darken(wall, 0.40f));

    // 磚紋（錯縫砌法：橫縫＋直縫＋每塊磚上亮下暗）
    for (int by = 0; by < h; by += 7) {
        px((int)x, (int)(y + by), (int)w, 1, wallD);
        int off = ((by / 7) & 1) ? 8 : 0;
        for (int bx = off; bx < w; bx += 16) {
            px((int)(x + bx), (int)(y + by), 1, 7, wallD);
            if (bx + 1 < w) {
                px((int)(x + bx) + 1, (int)(y + by) + 1,
                    (bx + 16 <= w) ? 14 : w - bx - 2, 1, col_lighten(wall, 0.10f));
            }
        }
    }
    // 鐵刺（頂緣）
    for (int sx = 4; sx < w - 4; sx += 12) {
        DrawTriangle((Vector2){ x + sx, y }, (Vector2){ x + sx + 6, y },
                     (Vector2){ x + sx + 3, y - 6 }, (Color){ 130, 130, 150, 255 });
        DrawTriangle((Vector2){ x + sx + 1, y }, (Vector2){ x + sx + 4, y },
                     (Vector2){ x + sx + 3, y - 4 }, (Color){ 190, 190, 210, 255 });
    }
    // 糖果水晶柱（角落）
    draw_crystal_cluster(x + 8, y + h - 4, 10,
                         frost ? (Color){ 120, 200, 255, 255 } : (Color){ 255, 105, 180, 255 },
                         t, (int)(x + y));
    draw_crystal_cluster(x + w - 8, y + h - 4, 10,
                         frost ? (Color){ 120, 200, 255, 255 } : (Color){ 255, 105, 180, 255 },
                         t, (int)(x + y) + 5);
}

// 主戰場繪製入口
void render_draw_arena(ArenaTheme theme)
{
    bool frost = (theme == ARENA_THEME_FROST);
    float t = GetTime();

    // 全視窗中性暗灰地牢底（main.c 先 ClearBackground(RAYWHITE)，這裡蓋掉）
    px(0, 0, SCREEN_W, SCREEN_H, (Color){ 30, 30, 34, 255 });

    // --- 側面板（戰場左右兩塊暗色地牢區）---
    float sideW = ARENA_X;                       // 左側寬 = 496
    draw_dungeon_side(0, 0, sideW, SCREEN_H, 1, frost);
    draw_dungeon_side(ARENA_X + ARENA_W, 0, SCREEN_W - (ARENA_X + ARENA_W), SCREEN_H, 2, frost);

    // --- 戰場地板 ---
    draw_floor_tiles(ARENA_X, ARENA_Y, ARENA_W, ARENA_H, 7, frost);

    // --- 熔岩河（橫貫戰場）---
    draw_syrup_river(ARENA_X, RIVER_Y, ARENA_W, RIVER_H, t);

    // --- 橋（對齊公主塔 x）---
    draw_bridge(BRIDGE_L_X, RIVER_Y, BRIDGE_W, RIVER_H);
    draw_bridge(BRIDGE_R_X, RIVER_Y, BRIDGE_W, RIVER_H);
    // 橋頭火炬（四支，閃爍）
    draw_torch(BRIDGE_L_X + BRIDGE_W / 2.0f, RIVER_Y - 2, t, 11);
    draw_torch(BRIDGE_L_X + BRIDGE_W / 2.0f, RIVER_Y + RIVER_H + 8, t, 12);
    draw_torch(BRIDGE_R_X + BRIDGE_W / 2.0f, RIVER_Y - 2, t, 13);
    draw_torch(BRIDGE_R_X + BRIDGE_W / 2.0f, RIVER_Y + RIVER_H + 8, t, 14);

    // --- 邊界牆（戰場外框：上/下/左/右；加厚成 3D 石磚長城）---
    float wallT = 14;
    draw_boundary_wall(ARENA_X - wallT, ARENA_Y - wallT, ARENA_W + wallT * 2, wallT, frost, t);          // 上
    draw_boundary_wall(ARENA_X - wallT, ARENA_Y + ARENA_H, ARENA_W + wallT * 2, wallT, frost, t);        // 下
    draw_boundary_wall(ARENA_X - wallT, ARENA_Y, wallT, ARENA_H, frost, t);                              // 左
    draw_boundary_wall(ARENA_X + ARENA_W, ARENA_Y, wallT, ARENA_H, frost, t);                            // 右

    // --- 左右牆壁掛火炬＋糖果水晶柱（緊貼戰場邊界，點亮地牢長城）---
    {
        Color wallCrys = frost ? (Color){ 120, 200, 255, 255 } : (Color){ 255, 105, 180, 255 };
        for (int i = 0; i < 3; i++) {
            float wy = ARENA_Y + 70 + i * (ARENA_H - 140) / 2.0f;
            draw_torch(ARENA_X - wallT / 2.0f, wy, t, 21 + i);            // 左牆火炬
            draw_torch(ARENA_X + ARENA_W + wallT / 2.0f, wy, t, 24 + i);  // 右牆火炬
        }
        // 牆身中段水晶柱（與火炬錯開）
        draw_crystal_cluster(ARENA_X - wallT / 2.0f, ARENA_Y + ARENA_H * 0.30f, 11, wallCrys, t, 41);
        draw_crystal_cluster(ARENA_X - wallT / 2.0f, ARENA_Y + ARENA_H * 0.72f, 11, wallCrys, t, 42);
        draw_crystal_cluster(ARENA_X + ARENA_W + wallT / 2.0f, ARENA_Y + ARENA_H * 0.30f, 11, wallCrys, t, 43);
        draw_crystal_cluster(ARENA_X + ARENA_W + wallT / 2.0f, ARENA_Y + ARENA_H * 0.72f, 11, wallCrys, t, 44);
    }

    // --- 桶裝糖果裝飾（橋旁／塔旁）---
    float decoSeed = frost ? 3 : 4;
    for (int i = 0; i < 6; i++) {
        float dx = ARENA_X + 20 + candy_hash(i, decoSeed, 51) * (ARENA_W - 40);
        float dy = ARENA_Y + 30 + candy_hash(i, decoSeed + 3, 53) * (ARENA_H - 60);
        // 避開河道與橋
        if (dy > RIVER_Y - 10 && dy < RIVER_Y + RIVER_H + 10) continue;
        // 木桶（深棕圓柱＋黑邊＋糖果）
        px((int)dx - 5, (int)dy - 6, 10, 12, OUTLINE);
        px((int)dx - 4, (int)dy - 5, 8, 10, (Color){ 84, 56, 34, 255 });
        px((int)dx - 4, (int)dy - 5, 8, 2, (Color){ 110, 76, 48, 255 });
        px((int)dx - 4, (int)dy + 3, 8, 2, (Color){ 60, 40, 24, 255 });
        // 桶口糖果
        px((int)dx - 2, (int)dy - 8, 4, 3,
           (i & 1) ? (Color){ 255, 120, 170, 255 } : (Color){ 140, 220, 255, 255 });
    }

    // --- 頂部計時器石底座（main.c 的計時器/OVERTIME/ELIXIR 文字畫在此之上；
    //     深色石框＋淺色內面板，確保 DARKGRAY 文字高對比可讀）---
    {
        int tx0 = 500, ty0 = 0, tw = 280, th = 62;   // 置中於戰場中心 x=640

        // 雙層黑邊＋深色石框（上亮下暗斜面；中性灰石）
        px(tx0 - 3, ty0 - 3, tw + 6, th + 6, OUTLINE);
        Color stone = (Color){ 70, 70, 74, 255 };
        px(tx0, ty0, tw, th, stone);
        px(tx0, ty0, tw, 3, col_lighten(stone, 0.30f));
        px(tx0, ty0 + th - 3, tw, 3, col_darken(stone, 0.45f));
        px(tx0, ty0, 3, th, col_lighten(stone, 0.15f));
        px(tx0 + tw - 3, ty0, 3, th, col_darken(stone, 0.30f));
        // 四角鉚釘
        px(tx0 + 6, ty0 + 6, 4, 4, (Color){ 122, 122, 128, 255 });
        px(tx0 + tw - 10, ty0 + 6, 4, 4, (Color){ 122, 122, 128, 255 });
        px(tx0 + 6, ty0 + th - 10, 4, 4, (Color){ 38, 38, 42, 255 });
        px(tx0 + tw - 10, ty0 + th - 10, 4, 4, (Color){ 38, 38, 42, 255 });

        // 淺色內面板（直向漸層：上亮下微暗，像素色帶；中性灰）
        int sx0 = tx0 + 14, sy0 = ty0 + 4, sw = tw - 28, sh = th - 10;
        px(sx0 - 2, sy0 - 2, sw + 4, sh + 4, OUTLINE);
        for (int b = 0; b < 8; b++) {
            float tt = (float)b / 7.0f;
            Color bc = {
                (unsigned char)(208 - 52 * tt),
                (unsigned char)(208 - 52 * tt),
                (unsigned char)(212 - 52 * tt),
                255
            };
            int byy = sy0 + sh * b / 8;
            int bh = sh / 8 + 1;
            if (byy + bh > sy0 + sh) bh = sy0 + sh - byy;
            px(sx0, byy, sw, bh, bc);
        }
        // 面板頂緣高光線＋四角像素斜角
        px(sx0, sy0, sw, 2, (Color){ 236, 236, 240, 255 });
        px(sx0, sy0, 4, 4, (Color){ 122, 122, 128, 255 });
        px(sx0 + sw - 4, sy0, 4, 4, (Color){ 122, 122, 128, 255 });
        px(sx0, sy0 + sh - 4, 4, 4, (Color){ 98, 98, 104, 255 });
        px(sx0 + sw - 4, sy0 + sh - 4, 4, 4, (Color){ 98, 98, 104, 255 });
    }

    // --- 部署預覽圈（像素虛線＋能量光暈；僅在選取卡牌＋滑鼠於部署區時顯示）---
    if (g_deployPreviewActive) {
        Vector2 m = GetMousePosition();
        // 只在部署區內顯示（DEPLOY_MIN_Y ~ DEPLOY_MAX_Y，戰場 x 範圍）
        if (m.y >= DEPLOY_MIN_Y && m.y <= DEPLOY_MAX_Y &&
            m.x >= ARENA_X && m.x <= ARENA_X + ARENA_W) {
            float pulse = 0.6f + 0.4f * sinf(t * 5.0f);
            int pr = 14;   // 預覽圈半徑
            // 能量光暈（兩層，呼吸動畫）
            DrawCircle((int)m.x, (int)m.y, pr + 4,
                       (Color){ 120, 200, 255, (unsigned char)(30 + 25 * pulse) });
            DrawCircle((int)m.x, (int)m.y, pr + 2,
                       (Color){ 180, 230, 255, (unsigned char)(50 + 35 * pulse) });
            // 像素虛線圓（8 段弧，間隔缺口）
            for (int seg = 0; seg < 8; seg++) {
                float a0 = 6.2832f * seg / 8.0f;
                float a1 = a0 + 0.55f;   // 每段弧長（小於 45°，留下缺口）
                Vector2 p0 = { m.x + cosf(a0) * pr, m.y + sinf(a0) * pr };
                Vector2 p1 = { m.x + cosf(a1) * pr, m.y + sinf(a1) * pr };
                DrawLineEx(p0, p1, 2, (Color){ 220, 245, 255, (unsigned char)(160 + 60 * pulse) });
            }
            // 中心十字標記
            px((int)m.x - 1, (int)m.y - 4, 2, 8, (Color){ 255, 255, 255, (unsigned char)(120 + 80 * pulse) });
            px((int)m.x - 4, (int)m.y - 1, 8, 2, (Color){ 255, 255, 255, (unsigned char)(120 + 80 * pulse) });
        }
    }
}
// ============================================================
// Part 3：塔／小兵／血條
// ============================================================

// --- 元氣騎士風戰鬥回饋：內部追蹤狀態（唯讀 GameState，不寫入）---
// 以指標為鍵追蹤每個單位／塔的上一幀狀態，偵測：
//   受擊（HP 下降）→ 白閃 0.08s＋向後彈跳＋像素星火花＋傷害數字
//   移動中 → 像素上下浮動＋腳後塵埃
//   死亡 → 碎片爆散＋淡出煙環＋殘留痕跡
#define MAX_TRACK 64

typedef struct {
    const void *key;      // 指標（Unit* / Tower*）
    float px, py;         // 上一幀位置（偵測移動）
    float prevHp;         // 上一幀 HP（偵測受擊）
    bool prevAlive;       // 上一幀存活
    bool seen;            // 本幀是否被拜訪（偵測槽位重用）
    float seenFrame;      // 最近被拜訪的 GetTime()（淘汰用）
    float flash;          // 白閃剩餘時間（0.08s）
    float shake;          // 彈跳震動剩餘時間
    float death;          // 死亡特效剩餘時間
    float bobPhase;       // 移動浮動相位
} TrackEnt;

static TrackEnt unitTrack[MAX_TRACK];
static TrackEnt towerTrack[MAX_TRACK];

// 取得（或初始化）追蹤槽；以指標比對，槽滿則重用最早未見者。
static TrackEnt *track_get(TrackEnt *tab, const void *key)
{
    int freeSlot = -1, oldestSlot = -1;
    float oldestSeen = 1e9f;
    for (int i = 0; i < MAX_TRACK; i++) {
        if (tab[i].key == key) return &tab[i];
        if (!tab[i].seen && freeSlot < 0) freeSlot = i;
        if (tab[i].seen && tab[i].key && tab[i].seenFrame < oldestSeen) {
            oldestSeen = tab[i].seenFrame; oldestSlot = i;
        }
    }
    int slot = (freeSlot >= 0) ? freeSlot : oldestSlot;
    if (slot < 0) slot = 0;
    TrackEnt *e = &tab[slot];
    e->key = key;
    e->px = e->py = 0; e->prevHp = 0; e->prevAlive = false;
    e->flash = e->shake = e->death = 0; e->bobPhase = 0;
    e->seen = false;
    e->seenFrame = 0;
    return e;
}

// --- 傷害數字（黃/紅像素數字，黑邊＋上浮＋輕微縮放＋彈跳曲線）---
typedef struct {
    float x, y;        // 世界座標
    float t, life;     // 已存活／總生命
    int dmg;           // 傷害值
    bool crit;         // 是否大數字（紅）
    bool active;       // 是否使用中
} DmgText;

#define DMG_MAX 32
static DmgText dmgTexts[DMG_MAX];

static void dmg_spawn(float x, float y, int dmg, bool crit)
{
    int best = -1;
    float bestT = 1e9f;
    for (int i = 0; i < DMG_MAX; i++) {
        if (!dmgTexts[i].active) { best = i; break; }
        if (dmgTexts[i].t < bestT) { bestT = dmgTexts[i].t; best = i; }
    }
    if (best < 0) return;
    DmgText *d = &dmgTexts[best];
    d->active = true;
    d->x = x; d->y = y;
    d->t = 0; d->life = 0.8f;
    d->dmg = dmg; d->crit = crit;
}

static void dmg_update(float dt)
{
    for (int i = 0; i < DMG_MAX; i++) {
        if (!dmgTexts[i].active) continue;
        dmgTexts[i].t += dt;
        if (dmgTexts[i].t >= dmgTexts[i].life) dmgTexts[i].active = false;
    }
}

static void dmg_draw(void)
{
    for (int i = 0; i < DMG_MAX; i++) {
        const DmgText *d = &dmgTexts[i];
        if (!d->active) continue;
        float p = d->t / d->life;             // 0→1
        // 彈跳曲線：先快速上衝再減速上浮
        float rise = 34.0f * (1.0f - (1.0f - p) * (1.0f - p));
        // 輕微縮放：開場放大再回復
        float scale = 1.0f + 0.5f * (1.0f - p) * (p < 0.2f ? p / 0.2f : 1.0f);
        int alpha = (int)(255 * (1.0f - p * p));
        if (alpha < 0) alpha = 0;
        Color fill = d->crit ? (Color){ 255, 70, 60, (unsigned char)alpha }
                             : (Color){ 255, 220, 60, (unsigned char)alpha };
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", d->dmg);
        int fs = (int)(16 * scale);
        if (fs < 10) fs = 10;
        int tw = MeasureText(buf, fs);
        int tx = (int)(d->x - tw / 2.0f);
        int ty = (int)(d->y - rise);
        // 像素字型包裝已內建 8 方向黑描邊（alpha 與內文一致），不再手動描邊
        DrawText(buf, tx, ty, fs, fill);
    }
}

// --- 命中火花（像素星爆散＋碎片）---
static void hit_sparks(float x, float y, Color base)
{
    for (int i = 0; i < 8; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float a = 6.2832f * i / 8.0f + candy_hash(i, (int)x, 101) * 0.8f;
        float sp = 70 + candy_hash(i, (int)y, 103) * 90;
        p->x = x; p->y = y;
        p->vx = cosf(a) * sp;
        p->vy = sinf(a) * sp - 20;
        p->maxLife = p->life = 0.25f + candy_hash(i, 3, 107) * 0.2f;
        p->size = 2 + candy_hash(i, 5, 109) * 2;
        p->color = (i % 2 == 0) ? (Color){ 255, 255, 255, 255 } : base;
        p->kind = (i % 2 == 0) ? 1 : 0;   // 星／點
        p->active = true;
    }
}

// --- 死亡特效（碎片爆散＋淡出煙環＋殘留痕跡）---
static void death_burst(float x, float y, Color base)
{
    // 碎片（帶重力四散）
    for (int i = 0; i < 12; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float a = 6.2832f * i / 12.0f + candy_hash(i, (int)x, 113) * 0.6f;
        float sp = 50 + candy_hash(i, (int)y, 127) * 110;
        p->x = x; p->y = y;
        p->vx = cosf(a) * sp;
        p->vy = sinf(a) * sp - 60;
        p->maxLife = p->life = 0.5f + candy_hash(i, 3, 131) * 0.4f;
        p->size = 2 + candy_hash(i, 5, 137) * 3;
        p->color = (i % 3 == 0) ? (Color){ 255, 255, 255, 255 } : base;
        p->kind = 0;
        p->active = true;
    }
    // 淡出煙環
    Particle *p = particle_alloc();
    if (p) {
        p->x = x; p->y = y; p->vx = p->vy = 0;
        p->maxLife = p->life = 0.6f;
        p->size = 34; p->color = (Color){ 150, 140, 160, 255 }; p->kind = 3;
        p->active = true;
    }
    // 殘留痕跡（地面灰煙，緩慢上浮淡出）
    for (int i = 0; i < 4; i++) {
        Particle *q = particle_alloc();
        if (!q) break;
        q->x = x + (candy_hash(i, (int)x, 139) - 0.5f) * 16;
        q->y = y + (candy_hash(i, (int)y, 149) - 0.5f) * 10;
        q->vx = (candy_hash(i, 3, 151) - 0.5f) * 12;
        q->vy = -18 - candy_hash(i, 5, 157) * 14;
        q->maxLife = q->life = 0.7f + candy_hash(i, 7, 163) * 0.3f;
        q->size = 3 + candy_hash(i, 11, 167) * 3;
        q->color = (Color){ 120, 112, 130, 255 };
        q->kind = 0;
        q->active = true;
    }
}

// 2D 血條（帶黑邊＋隊色填充）
static void draw_hp_bar(float cx, float y, float w, float hp, float maxHp, int team)
{
    if (maxHp <= 0) return;
    float ratio = hp / maxHp;
    if (ratio < 0) ratio = 0;
    if (ratio > 1) ratio = 1;
    int bx = (int)(cx - w / 2.0f), by = (int)y;
    int bw = (int)w, bh = 4;
    // 黑底框
    px(bx - 1, by - 1, bw + 2, bh + 2, OUTLINE);
    // 空槽
    px(bx, by, bw, bh, (Color){ 40, 30, 50, 255 });
    // 填充（隊色：我方藍綠／敵方紅）
    Color fill = (team == TEAM_PLAYER) ? (Color){ 80, 220, 140, 255 }
                                       : (Color){ 240, 80, 80, 255 };
    px(bx, by, (int)(bw * ratio), bh, fill);
    // 高光
    px(bx, by, (int)(bw * ratio), 1, col_lighten(fill, 0.4f));
}

// 像素公主塔／國王塔（糖果防禦塔：石基＋水晶核心＋機件＋頂部結晶）
// (x,y)＝左上；king=true 為國王塔（加皇冠）。
void render_draw_tower(float x, float y, const Tower *t, int team, bool king)
{
    float tw = TOWER_W, th = TOWER_H;
    int ix = (int)x, iy = (int)y, iw = (int)tw, ih = (int)th;
    float ttime = GetTime();

    // 陣營色
    Color teamC = (team == TEAM_PLAYER) ? (Color){ 80, 160, 240, 255 }
                                        : (Color){ 240, 90, 90, 255 };
    Color stone = (Color){ 70, 62, 88, 255 };
    Color stoneD = col_darken(stone, 0.4f);
    Color stoneL = col_lighten(stone, 0.15f);

    // --- 追蹤狀態（受擊白閃＋彈跳＋傷害數字；摧毀爆炸）---
    TrackEnt *tr = track_get(towerTrack, t);
    bool firstSeen = !tr->seen;
    bool hpDropped = (t->hp < tr->prevHp - 0.001f);
    int dmg = (int)(tr->prevHp - t->hp);
    bool justDestroyed = (tr->prevAlive && t->destroyed);

    if (tr->flash > 0) tr->flash -= GetFrameTime();
    if (tr->shake > 0) tr->shake -= GetFrameTime();

    if (hpDropped && !firstSeen && !t->destroyed) {
        tr->flash = 0.08f;
        tr->shake = 0.12f;
        hit_sparks(x + tw / 2.0f, y + th / 2.0f, teamC);
        dmg_spawn(x + tw / 2.0f, y - 4, dmg, dmg >= 30);
    }
    if (justDestroyed) {
        // 摧毀：大爆炸碎片＋煙環
        death_burst(x + tw / 2.0f, y + th / 2.0f, teamC);
        for (int i = 0; i < 10; i++) {
            Particle *p = particle_alloc();
            if (!p) break;
            float a = 6.2832f * i / 10.0f;
            float sp = 60 + candy_hash(i, (int)x, 199) * 120;
            p->x = x + tw / 2.0f; p->y = y + th / 2.0f;
            p->vx = cosf(a) * sp;
            p->vy = sinf(a) * sp - 40;
            p->maxLife = p->life = 0.6f + candy_hash(i, 3, 211) * 0.4f;
            p->size = 3 + candy_hash(i, 5, 223) * 4;
            p->color = (i % 2) ? stone : teamC;
            p->kind = 0;
            p->active = true;
        }
    }

    tr->prevHp = t->hp;
    tr->prevAlive = !t->destroyed;
    tr->seen = true;
    tr->seenFrame = ttime;

    // 受擊彈跳偏移
    int shakeX = 0, shakeY = 0;
    if (tr->shake > 0) {
        float sp = tr->shake / 0.12f;
        shakeX = (int)(cosf(ttime * 55.0f) * 2.0f * sp);
        shakeY = (int)(sinf(ttime * 43.0f) * 1.5f * sp);
    }
    ix += shakeX; iy += shakeY;

    if (t->destroyed) {
        //  destroyed：瓦礫堆（碎brick＋灰煙）
        px(ix + 4, iy + ih - 10, iw - 8, 10, (Color){ 50, 44, 60, 255 });
        px(ix + 6, iy + ih - 12, 8, 6, stoneD);
        px(ix + iw - 16, iy + ih - 11, 7, 5, stoneD);
        px(ix + iw / 2 - 3, iy + ih - 14, 6, 4, col_darken(stone, 0.5f));
        // 殘煙
        float sm = 0.5f + 0.5f * sinf(ttime * 2.0f);
        px(ix + iw / 2 - 1, iy + ih - 20 - (int)(sm * 4), 3, 3,
           (Color){ 120, 110, 130, (int)(60 + sm * 60) });
        return;
    }

    // 白閃：受擊瞬間塔身閃純白
    bool flashWhite = (tr->flash > 0);
    if (flashWhite) {
        stone = (Color){ 255, 255, 255, 255 };
        stoneD = col_darken(stone, 0.4f);
        stoneL = col_lighten(stone, 0.15f);
    }

    // --- 精緻像素城堡塔：磚塔身＋雉堞＋隊旗＋水晶_gem ---
    int gcx = ix + iw / 2;
    Color bodyC = (Color){ 100, 90, 125, 255 };
    Color bodyD = col_darken(bodyC, 0.35f);
    Color bodyL = col_lighten(bodyC, 0.20f);
    if (flashWhite) {
        bodyC = (Color){ 255, 255, 255, 255 };
        bodyD = col_darken(bodyC, 0.35f);
        bodyL = col_lighten(bodyC, 0.20f);
    }

    // 基座：兩層階梯＋錯開磚縫
    int baseY = iy + ih - 8;
    px(ix - 2, baseY + 2, iw + 4, 8, OUTLINE);
    px(ix, baseY + 3, iw, 6, stone);
    px(ix, baseY + 3, iw, 1, stoneL);
    for (int bx = 0; bx < iw; bx += 8)
        px(ix + bx + ((bx / 8) % 2 ? 4 : 0), baseY + 4, 1, 5, stoneD);
    px(ix + 2, baseY - 3, iw - 4, 7, OUTLINE);
    px(ix + 3, baseY - 2, iw - 6, 5, stone);
    px(ix + 3, baseY - 2, iw - 6, 1, stoneL);

    // 塔身：左高光／右陰影＋錯開磚紋
    int bw2 = iw - 10, bx0 = ix + 5;
    int bodyTop = iy + (king ? 8 : 10);
    int bodyBot = baseY - 3;
    int bodyH = bodyBot - bodyTop;
    px(bx0 - 1, bodyTop - 1, bw2 + 2, bodyH + 1, OUTLINE);
    px(bx0, bodyTop, bw2, bodyH, bodyC);
    px(bx0, bodyTop, 2, bodyH, bodyL);
    px(bx0 + bw2 - 2, bodyTop, 2, bodyH, bodyD);
    for (int row = 0; row + 3 < bodyH; row += 4) {
        px(bx0 + 2, bodyTop + row, bw2 - 4, 1, bodyD);
        int off = ((row / 4) % 2) ? 5 : 9;
        for (int vx = off; vx < bw2 - 3; vx += 8)
            px(bx0 + vx, bodyTop + row + 1, 1, 3, bodyD);
    }

    // 雉堞（城垛）
    for (int mx = 0; mx + 4 <= bw2; mx += 6) {
        px(bx0 + mx - 1, bodyTop - 5, 6, 6, OUTLINE);
        px(bx0 + mx, bodyTop - 4, 4, 4, bodyC);
        px(bx0 + mx, bodyTop - 4, 4, 1, bodyL);
    }

    // 箭窗（隊色發光）
    int slitY = bodyTop + 3;
    for (int s = -1; s <= 1; s += 2) {
        int sx = gcx + s * 7 - 1;
        px(sx - 1, slitY - 1, 4, 8, OUTLINE);
        px(sx, slitY, 2, 6, teamC);
        px(sx, slitY, 1, 2, col_lighten(teamC, 0.45f));
    }

    // 隊旗（金色菱形徽章＋燕尾下擺）
    int banW = 12, banH = bodyH - 8;
    if (banH > 12) banH = 12;
    if (banH < 8) banH = 8;
    int banX = gcx - banW / 2, banY = bodyTop + 5;
    if (banY + banH > bodyBot - 1) banY = bodyBot - 1 - banH;
    px(banX - 1, banY - 1, banW + 2, banH + 2, OUTLINE);
    px(banX, banY, banW, banH, teamC);
    px(banX, banY, banW, 1, col_lighten(teamC, 0.35f));
    px(gcx - 1, banY + banH - 2, 2, 2, OUTLINE);            // 燕尾缺口
    Color gold = (Color){ 255, 205, 80, 255 };
    px(gcx - 1, banY + 2, 2, 2, gold);
    px(gcx - 2, banY + 4, 4, 2, gold);
    px(gcx - 1, banY + 6, 2, 2, gold);

    // 基座水晶_gem（脈動光暈）
    float pulse = 0.6f + 0.4f * sinf(ttime * 3.0f);
    Color core = teamC;
    DrawCircle(gcx, baseY + 5, (int)(5 + pulse * 2), fade(core, (int)(45 * pulse)));
    px(gcx - 3, baseY + 2, 6, 6, OUTLINE);
    px(gcx - 2, baseY + 3, 4, 4, core);
    px(gcx - 2, baseY + 3, 2, 2, col_lighten(core, 0.5f));

    // --- 頂部結晶／櫻桃機件 ---
    int topY = bodyTop;
    if (king) {
        // 國王塔：大結晶＋皇冠
        draw_crystal_cluster(gcx, topY + 2, 14, core, ttime, team + 1);
        draw_crown_icon(gcx - 8, topY - 16, 16, gold,
                        (Color){ 200, 60, 60, 255 });
    } else {
        // 公主塔：櫻桃機件（梗＋葉＋雙果＋高光）
        px(gcx - 1, topY - 8, 2, 6, (Color){ 90, 140, 70, 255 });   // 梗
        px(gcx + 1, topY - 8, 3, 2, (Color){ 110, 170, 80, 255 });  // 葉
        render_px_disc(gcx - 3, topY - 2, 4, (Color){ 230, 60, 80, 255 });
        render_px_disc(gcx + 3, topY - 2, 4, (Color){ 230, 60, 80, 255 });
        px(gcx - 4, topY - 4, 2, 2, (Color){ 255, 150, 160, 255 });  // 高光
        render_px_ring(gcx - 3, topY - 2, 4, OUTLINE);
        render_px_ring(gcx + 3, topY - 2, 4, OUTLINE);
    }

    // --- activated 指示（國王塔啟用：頂部光環）---
    if (king && t->activated) {
        float ap = 0.5f + 0.5f * sinf(ttime * 5.0f);
        DrawCircleLines(gcx, topY - 4, (int)(10 + ap * 3),
                        (Color){ 255, 220, 100, (int)(120 + ap * 100) });
    }

    // --- 血條 ---
    draw_hp_bar(x + tw / 2.0f, y - 8, tw * 0.9f, t->hp, t->maxHp, team);
}

// 小兵像素造型：依卡牌類型＋陣營色環。
// --- 像素 Q 版角色模板（卡牌圖示與戰場單位共用）---
typedef struct {
    Color helmet, helmetHi, trim, face, eye, mouth, band, torso, buckle;
    int variant;   // 1 哥布林尖耳  2 翅膀  3 豬鼻  4 鬍子
} Chibi;
static void icon_chibi(int x, int y, int r, const Chibi *cb);
static void chibi_colors(CardType c, Chibi *cb);

void render_draw_unit(const Unit *u)
{
    float t = GetTime();
    int r = (int)(u->radius * UNIT_VIS_SCALE);   // 視覺放大（邏輯判定不變）
    bool player = (u->team == TEAM_PLAYER);
    // 朝向：我方朝上(−y)、敵方朝下(＋y)
    int faceDir = player ? -1 : 1;

    Color teamRing = player ? (Color){ 80, 200, 255, 255 } : (Color){ 255, 90, 90, 255 };

    // --- 追蹤狀態（偵測受擊／移動／死亡）---
    TrackEnt *tr = track_get(unitTrack, u);
    bool firstSeen = !tr->seen;
    float moved = sqrtf((u->x - tr->px) * (u->x - tr->px) + (u->y - tr->py) * (u->y - tr->py));
    bool hpDropped = (u->hp < tr->prevHp - 0.001f);
    int dmg = (int)(tr->prevHp - u->hp);
    bool justDied = (tr->prevAlive && !u->alive);

    // 更新計時器
    if (tr->flash > 0) tr->flash -= GetFrameTime();
    if (tr->shake > 0) tr->shake -= GetFrameTime();
    if (tr->death > 0) tr->death -= GetFrameTime();

    // 死亡特效：碎片爆散＋煙環＋殘留（只在死亡瞬間觸發一次）
    if (justDied && tr->death <= 0) {
        Color base = player ? (Color){ 80, 200, 255, 255 } : (Color){ 255, 90, 90, 255 };
        death_burst(u->x, u->y, base);
        tr->death = 0.5f;
    }

    // 受擊：白閃＋彈跳＋火花＋傷害數字
    if (hpDropped && !firstSeen && u->alive) {
        tr->flash = 0.08f;
        tr->shake = 0.12f;
        hit_sparks(u->x, u->y - r * 0.5f, teamRing);
        dmg_spawn(u->x, u->y - r - 6, dmg, dmg >= 30);
    }

    // 更新追蹤狀態
    tr->px = u->x; tr->py = u->y;
    tr->prevHp = u->hp;
    tr->prevAlive = u->alive;
    tr->seen = true;
    tr->seenFrame = t;

    // 死亡後：只畫殘留痕跡（不畫本體）
    if (!u->alive) {
        if (tr->death > 0) {
            // 殘留淡出煙（由 death_burst 的粒子呈現，這裡補地面殘煙）
            float dp = tr->death / 0.5f;
            DrawEllipse((int)u->x, (int)u->y + r - 2, r, (int)(r * 0.4f),
                        (Color){ 30, 24, 40, (int)(90 * dp) });
        }
        return;
    }

    // --- 移動偵測：浮動相位＋塵埃 ---
    bool moving = (moved > 0.5f) && !u->isBuilding;
    if (moving) tr->bobPhase += GetFrameTime() * 10.0f;

    // 塵埃：移動中腳後飄出像素塵（間隔性生成）
    if (moving && !u->flying) {
        float dustSeed = candy_hash((int)u->x, (int)u->y, 173);
        if (dustSeed > 0.72f) {   // 約 28% 幀生成塵埃
            Particle *p = particle_alloc();
            if (p) {
                p->x = u->x + (candy_hash((int)u->y, 3, 179) - 0.5f) * r;
                p->y = u->y + r - 2;
                p->vx = (candy_hash((int)u->x, 5, 181) - 0.5f) * 20;
                p->vy = -8 - candy_hash((int)u->y, 7, 191) * 12;
                p->maxLife = p->life = 0.3f + candy_hash((int)u->x, 11, 193) * 0.2f;
                p->size = 1 + candy_hash((int)u->y, 13, 197) * 2;
                p->color = (Color){ 150, 140, 130, 200 };
                p->kind = 0;
                p->active = true;
            }
        }
    }

    int cx = (int)u->x, cy = (int)u->y;

    // --- 受擊彈跳／震動偏移 ---
    int shakeX = 0, shakeY = 0;
    if (tr->shake > 0) {
        float sp = tr->shake / 0.12f;
        shakeX = (int)(cosf(t * 60.0f) * 2.0f * sp);
        shakeY = (int)(sinf(t * 47.0f) * 1.5f * sp);
    }
    cx += shakeX; cy += shakeY;

    // --- 陰影（地面橢圓，半透明深黑；飛行單位影子偏移）---
    int shadowY = cy + r - 2;
    if (u->flying) shadowY = cy + r + 4;   // 飛行：影子離地更遠
    DrawEllipse(cx, shadowY, r, (int)(r * 0.4f), (Color){ 0, 0, 0, 90 });

    // --- 飛行單位：翅膀拍動 ---
    int drawY = cy;
    if (u->flying) {
        drawY = cy - 6 - (int)(sinf(t * 8.0f) * 2);
        if (u->card == CARD_BALLOON) {   // 氣球：半透明翅膀拍動
            float flap = sinf(t * 12.0f) * 4;
            DrawTriangle((Vector2){ cx - r, drawY }, (Vector2){ cx - r - 6, drawY - 4 - flap },
                         (Vector2){ cx - r + 2, drawY + 3 }, (Color){ 200, 200, 220, 220 });
            DrawTriangle((Vector2){ cx + r, drawY }, (Vector2){ cx + r + 6, drawY - 4 - flap },
                         (Vector2){ cx + r - 2, drawY + 3 }, (Color){ 200, 200, 220, 220 });
        }
    } else if (moving) {
        // 移動中：像素上下浮動（bobbing）
        drawY += (int)(sinf(tr->bobPhase) * 1.5f);
    }

    // 陣營色環（腳底光環）
    DrawCircleLines(cx, drawY + r - 2, r + 2, teamRing);

    // --- 身體（依卡牌類型）---
    CardType c = u->card;

    // 白閃：受擊瞬間整個單位閃純白（0.08s）
    bool flashWhite = (tr->flash > 0);
    bool isObj = (c == CARD_BALLOON || c == CARD_CANNON || c == CARD_TESLA);

    if (!isObj) {
        // 角色卡：Q 版 chibi 模板（與卡牌圖示相同）
        Chibi cb;
        chibi_colors(c, &cb);
        if (flashWhite) {
            Color w = { 255, 255, 255, 255 };
            cb.helmet = cb.helmetHi = cb.trim = cb.face = cb.eye =
                cb.mouth = cb.band = cb.torso = cb.buckle = w;
        }
        icon_chibi(cx, drawY, r, &cb);
    }

    if (isObj) {
        // 非角色單位（氣球／建築）：物件風格
        Color body, head;
        switch (c) {
            case CARD_BALLOON:      body = (Color){ 200, 70, 70, 255 };   head = (Color){ 230, 100, 100, 255 }; break;
            case CARD_CANNON:       body = (Color){ 90, 90, 100, 255 };   head = (Color){ 60, 60, 70, 255 };   break;
            default:                body = (Color){ 80, 120, 160, 255 };  head = (Color){ 120, 200, 255, 255 }; break;
        }
        if (flashWhite) { body = (Color){ 255, 255, 255, 255 }; head = (Color){ 255, 255, 255, 255 }; }
        int bw = r * 2, bh = r * 2;
        px(cx - r - 1, drawY - r - 1, bw + 2, bh + 2, OUTLINE);
        px(cx - r, drawY - r, bw, bh, body);
        px(cx - r, drawY - r, bw, 2, col_lighten(body, 0.25f));
        px(cx - r, drawY + r - 2, bw, 2, col_darken(body, 0.35f));
        int hr = (int)(r * 0.7f);
        px(cx - hr - 1, drawY - r - 1 - hr, hr * 2 + 2, hr * 2 + 2, OUTLINE);
        px(cx - hr, drawY - r - hr, hr * 2, hr * 2, head);
        int eyeY = drawY - r + (faceDir * 2);
        px(cx - 3, eyeY, 2, 2, OUTLINE);
        px(cx + 2, eyeY, 2, 2, OUTLINE);

        // 物件配件（受擊白閃時一併變白）
        if (c == CARD_BALLOON) {
            render_px_disc(cx, drawY + r + 5, 3, flashWhite ? (Color){ 255, 255, 255, 255 } : (Color){ 40, 40, 50, 255 });
            px(cx + 1, drawY + r + 1, 1, 2, (Color){ 255, 200, 90, 255 });
            px(cx, drawY + r, 1, 6, (Color){ 120, 90, 60, 255 });   // 繩子
        } else if (c == CARD_CANNON) {
            px(cx - 2, drawY - r - 5, 5, 6, (Color){ 60, 60, 72, 255 });
            px(cx - 1, drawY - r - 5, 3, 2, (Color){ 100, 100, 118, 255 });
        } else if (c == CARD_TESLA) {
            int headTop = drawY - r - hr - 4;
            px(cx - 1, headTop, 2, 3, (Color){ 170, 230, 255, 255 });
            px(cx - 3, headTop + 2, 2, 1, (Color){ 170, 230, 255, 255 });
            px(cx + 2, headTop + 1, 2, 1, (Color){ 170, 230, 255, 255 });
        }
        px(cx - r - 2, drawY + r - 2, bw + 4, 4, (Color){ 60, 55, 70, 255 });  // 建築底座
    }

    // 特殊標記
    if (c == CARD_SKELETONS) {
        // 骷髏：肋骨紋
        px(cx - 3, drawY + 1, 6, 1, (Color){ 150, 145, 135, 255 });
        px(cx - 3, drawY + 4, 6, 1, (Color){ 150, 145, 135, 255 });
    } else if (c == CARD_GIANT) {
        // 巨人：大隻（外圈放大）
        DrawCircleLines(cx, drawY, r + 3, (Color){ 140, 100, 60, 255 });
    }

    // 索敵鎖定指示器（頭頂準星：被敵方單位鎖定中）
    if (u->locked) {
        float la = t * 4.0f;
        int lr = r + 5;
        Color lc = (u->team == TEAM_PLAYER)
                 ? (Color){ 255, 210, 90, (int)(160 + 60 * sinf(la)) }   // 玩家方：金色準星
                 : (Color){ 255, 120, 90, (int)(160 + 60 * sinf(la)) };  // 敵方：紅色準星
        // 四角準星（隨時間緩慢旋轉的像素十字）
        for (int k = 0; k < 4; k++) {
            float a = la + k * 1.5708f;
            int ox = (int)(cosf(a) * lr), oy = (int)(sinf(a) * lr * 0.6f);
            px(cx + ox - 1, drawY - r - 6 + oy - 1, 3, 3, lc);
        }
    }

    // 眩暈標記（暈眩星星）
    if (u->stunTimer > 0) {
        float sa = t * 6.0f;
        for (int i = 0; i < 3; i++) {
            float a = sa + i * 2.09f;
            px(cx + (int)(cosf(a) * 8) - 1, drawY - r - 6 + (int)(sinf(a) * 3), 2, 2,
               (Color){ 255, 230, 100, 255 });
        }
    }

    // 血條（頭頂）
    draw_hp_bar(cx, drawY - r - (int)(r * 0.7f) - 8, r * 2.4f, u->hp, u->maxHp, u->team);
}
// ============================================================
// Part 4：攻擊 FX／粒子系統
// ============================================================

// 攻擊 FX（讀 GameState.fx；純 2D 繪製）
void render_draw_fx(const GameState *g)
{
    for (int i = 0; i < FX_MAX; i++) {
        const FxEvent *e = &g->fx[i];
        if (!e->active) continue;
        float prog = (e->life > 0) ? (e->t / e->life) : 1.0f;
        if (prog < 0) prog = 0;
        if (prog > 1) prog = 1;
        float fadeA = 1.0f - prog;
        Color teamC = (e->team == TEAM_PLAYER) ? (Color){ 120, 220, 255, 255 }
                                               : (Color){ 255, 120, 120, 255 };

        switch (e->kind) {
            case FX_MELEE: {
                // 近戰弧光：朝目標方向的揮擊弧＋閃光
                float dx = e->x1 - e->x0, dy = e->y1 - e->y0;
                float ang = atan2f(dy, dx);
                int ax = (int)e->x1, ay = (int)e->y1;
                int arcR = 10;
                // 弧光（三段扇形）
                for (int k = -1; k <= 1; k++) {
                    float a0 = ang + k * 0.5f - 0.25f;
                    float a1 = ang + k * 0.5f + 0.25f;
                    Vector2 p0 = { ax + cosf(a0) * arcR, ay + sinf(a0) * arcR };
                    Vector2 p1 = { ax + cosf(a1) * arcR, ay + sinf(a1) * arcR };
                    DrawLineEx(p0, p1, 3, fade(teamC, (int)(220 * fadeA)));
                }
                // 命中閃光
                DrawCircle(ax, ay, (int)(4 + prog * 6), fade((Color){ 255, 255, 255, 255 }, (int)(160 * fadeA)));
                break;
            }
            case FX_PROJECTILE:
            case FX_TOWER_SHOT: {
                // 遠程糖果球：從 x0,y0 飛向 x1,y1
                float px0 = e->x0 + (e->x1 - e->x0) * prog;
                float py0 = e->y0 + (e->y1 - e->y0) * prog;
                int ballR = (e->kind == FX_TOWER_SHOT) ? 6 : 4;
                // 拖尾
                for (int k = 1; k <= 3; k++) {
                    float tp = prog - k * 0.08f;
                    if (tp < 0) tp = 0;
                    float tx = e->x0 + (e->x1 - e->x0) * tp;
                    float ty = e->y0 + (e->y1 - e->y0) * tp;
                    DrawCircle((int)tx, (int)ty, ballR - k, fade(teamC, (int)(80 * fadeA / k)));
                }
                // 球體（黑邊＋核心＋高光）
                render_px_disc((int)px0, (int)py0, ballR + 1, OUTLINE);
                render_px_disc((int)px0, (int)py0, ballR, teamC);
                px((int)px0 - 1, (int)py0 - 2, 2, 2, (Color){ 255, 255, 255, (int)(200 * fadeA) });
                break;
            }
            case FX_EXPLOSION: {
                // 爆炸：擴散圓環＋中心閃光
                int maxR = 24;
                int cr = (int)(maxR * prog);
                DrawCircleLines((int)e->x1, (int)e->y1, cr, fade((Color){ 255, 180, 80, 255 }, (int)(220 * fadeA)));
                DrawCircleLines((int)e->x1, (int)e->y1, cr - 3, fade((Color){ 255, 100, 60, 255 }, (int)(160 * fadeA)));
                DrawCircle((int)e->x1, (int)e->y1, (int)((1.0f - prog) * 10),
                           fade((Color){ 255, 240, 180, 255 }, (int)(200 * fadeA)));
                break;
            }
        }
    }

    // 傷害數字（上浮＋彈跳＋縮放）
    dmg_update(GetFrameTime());
    dmg_draw();
}

// --- 粒子系統：更新／繪製／清除／生成（型別與配置見 Part 1.5）---

void render_update_particles(float dt)
{
    for (int i = 0; i < PARTICLE_MAX; i++) {
        Particle *p = &particles[i];
        if (!p->active) continue;
        p->life -= dt;
        if (p->life <= 0) { p->active = false; continue; }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        if (p->kind == 0 || p->kind == 1) p->vy += 90 * dt;  // 點/星帶輕重力
    }
}

void render_draw_particles(void)
{
    for (int i = 0; i < PARTICLE_MAX; i++) {
        const Particle *p = &particles[i];
        if (!p->active) continue;
        float a = (p->maxLife > 0) ? (p->life / p->maxLife) : 0;
        if (a < 0) a = 0;
        if (a > 1) a = 1;
        int alpha = (int)(a * 255);
        switch (p->kind) {
            case 0: // dot
                DrawCircle((int)p->x, (int)p->y, (int)p->size, fade(p->color, alpha));
                break;
            case 1: { // star（十字＋斜十字）
                Color c = fade(p->color, alpha);
                int s = (int)p->size;
                px((int)p->x - s, (int)p->y, s * 2, 1, c);
                px((int)p->x, (int)p->y - s, 1, s * 2, c);
                px((int)p->x - s / 2, (int)p->y - s / 2, 1, 1, c);
                px((int)p->x + s / 2, (int)p->y + s / 2, 1, 1, c);
                break;
            }
            case 2: { // arrow（下落箭）
                Color c = fade(p->color, alpha);
                DrawLineEx((Vector2){ p->x, p->y - p->size },
                           (Vector2){ p->x, p->y + p->size }, 2, c);
                DrawTriangle((Vector2){ p->x - 2, p->y + p->size },
                             (Vector2){ p->x + 2, p->y + p->size },
                             (Vector2){ p->x, p->y + p->size + 3 }, c);
                break;
            }
            case 3: { // ring（擴散環）
                float prog = 1.0f - a;
                int r = (int)(p->size * prog);
                DrawCircleLines((int)p->x, (int)p->y, r, fade(p->color, alpha));
                break;
            }
        }
    }
}

void render_clear_particles(void)
{
    for (int i = 0; i < PARTICLE_MAX; i++) particles[i].active = false;
}

// 部署火花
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

// 火球爆炸
// 火球：滾動火球像素＋紅黃煙霧拖尾＋十字爆炸火花
void render_spawn_fireball(float x, float y, float radius)
{
    // 十字爆炸火花（四方向＋對角，像素星爆）
    for (int i = 0; i < 12; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float a = 6.2832f * i / 12.0f;
        // 十字優先：0/90/180/270 度方向速度更大
        float crossBoost = (i % 3 == 0) ? 1.6f : 1.0f;
        float sp = (50 + candy_hash(i, (int)x, 19) * 100) * crossBoost;
        p->x = x; p->y = y;
        p->vx = cosf(a) * sp;
        p->vy = sinf(a) * sp;
        p->maxLife = p->life = 0.4f + candy_hash(i, 7, 29) * 0.25f;
        p->size = 2 + candy_hash(i, 11, 31) * 3;
        // 紅黃交替（十字方向更亮黃）
        p->color = (i % 3 == 0) ? (Color){ 255, 230, 100, 255 }
                                : (Color){ 255, 100, 50, 255 };
        p->kind = (i % 2 == 0) ? 1 : 0;   // 星／點
        p->active = true;
    }
    // 紅黃煙霧拖尾（緩慢上浮淡出，模擬滾動火球殘影）
    for (int i = 0; i < 8; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float ox = (candy_hash(i, (int)x, 61) - 0.5f) * radius;
        float oy = (candy_hash(i, (int)y, 67) - 0.5f) * radius;
        p->x = x + ox; p->y = y + oy;
        p->vx = (candy_hash(i, 3, 71) - 0.5f) * 30;
        p->vy = -20 - candy_hash(i, 5, 73) * 25;
        p->maxLife = p->life = 0.5f + candy_hash(i, 7, 79) * 0.3f;
        p->size = 3 + candy_hash(i, 11, 83) * 4;
        // 紅→黃漸層煙霧
        p->color = (i % 2) ? (Color){ 255, 80, 40, 220 }
                           : (Color){ 255, 180, 60, 220 };
        p->kind = 0;
        p->active = true;
    }
    // 中心閃光環
    Particle *p = particle_alloc();
    if (p) {
        p->x = x; p->y = y; p->vx = p->vy = 0;
        p->maxLife = p->life = 0.4f;
        p->size = radius; p->color = (Color){ 255, 200, 80, 255 }; p->kind = 3;
        p->active = true;
    }
}

// 箭雨
void render_spawn_arrows(float x, float y, float radius)
{
    for (int i = 0; i < 16; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float ox = (candy_hash(i, (int)x, 37) - 0.5f) * radius * 2;
        float oy = (candy_hash(i, (int)y, 41) - 0.5f) * radius * 2;
        p->x = x + ox; p->y = y + oy - 40;
        p->vx = 0; p->vy = 180 + candy_hash(i, 3, 43) * 60;
        p->maxLife = p->life = 0.4f;
        p->size = 6;
        p->color = (Color){ 220, 200, 160, 255 };
        p->kind = 2;
        p->active = true;
    }
}

// 電擊糖：鋸齒狀藍白霓虹閃電＋電弧 crackle
void render_spawn_zap(float x, float y, float radius)
{
    // 藍白霓虹閃電：多條鋸齒閃電從中心向外輻射
    for (int bolt = 0; bolt < 5; bolt++) {
        float baseA = 6.2832f * bolt / 5.0f + candy_hash(bolt, (int)x, 89) * 0.8f;
        float len = radius * (0.7f + candy_hash(bolt, (int)y, 97) * 0.6f);
        // 鋸齒路徑：5 段折線，每段隨機偏移
        float prevX = x, prevY = y;
        for (int seg = 1; seg <= 5; seg++) {
            float frac = (float)seg / 5.0f;
            float jitter = (candy_hash(bolt * 5 + seg, (int)x, 101) - 0.5f) * 12.0f;
            float nx = x + cosf(baseA) * len * frac + cosf(baseA + 1.5708f) * jitter;
            float ny = y + sinf(baseA) * len * frac + sinf(baseA + 1.5708f) * jitter;
            // 閃電線段（藍白漸層：內圈白、外圈藍）
            Color boltC = (seg <= 2) ? (Color){ 220, 240, 255, 255 }   // 內圈藍白
                                     : (Color){ 100, 160, 255, 255 };  // 外圈藍
            DrawLineEx((Vector2){ prevX, prevY }, (Vector2){ nx, ny }, 2, boltC);
            prevX = nx; prevY = ny;
        }
    }
    // 電弧粒子（藍白碎閃，快速消散）
    for (int i = 0; i < 14; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float a = 6.2832f * i / 14.0f + candy_hash(i, (int)x, 103) * 0.5f;
        float sp = 60 + candy_hash(i, (int)y, 107) * 80;
        p->x = x; p->y = y;
        p->vx = cosf(a) * sp;
        p->vy = sinf(a) * sp;
        p->maxLife = p->life = 0.2f + candy_hash(i, 3, 109) * 0.15f;
        p->size = 1 + candy_hash(i, 5, 113) * 2;
        // 藍白交替
        p->color = (i % 2) ? (Color){ 200, 230, 255, 255 }
                           : (Color){ 120, 180, 255, 255 };
        p->kind = (i % 3 == 0) ? 1 : 0;   // 星／點
        p->active = true;
    }
    // 中心電弧環（藍白脈動）
    Particle *p = particle_alloc();
    if (p) {
        p->x = x; p->y = y; p->vx = p->vy = 0;
        p->maxLife = p->life = 0.3f;
        p->size = radius; p->color = (Color){ 160, 210, 255, 255 }; p->kind = 3;
        p->active = true;
    }
}

// 方糖火箭
void render_spawn_rocket(float x, float y, float radius)
{
    for (int i = 0; i < 22; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        float a = 6.2832f * i / 22.0f;
        float sp = 50 + candy_hash(i, (int)x, 57) * 130;
        p->x = x; p->y = y;
        p->vx = cosf(a) * sp;
        p->vy = sinf(a) * sp - 20;
        p->maxLife = p->life = 0.55f + candy_hash(i, 3, 59) * 0.3f;
        p->size = 2 + candy_hash(i, 5, 61) * 4;
        p->color = (i % 3 == 0) ? (Color){ 255, 255, 255, 255 }
                                : (Color){ 255, 150, 200, 255 };
        p->kind = (i % 2 == 0) ? 1 : 0;
        p->active = true;
    }
    Particle *p = particle_alloc();
    if (p) {
        p->x = x; p->y = y; p->vx = p->vy = 0;
        p->maxLife = p->life = 0.5f;
        p->size = radius; p->color = (Color){ 255, 140, 190, 255 }; p->kind = 3;
        p->active = true;
    }
}

// 勝利彩帶
void render_spawn_confetti(float x, float y, int n)
{
    for (int i = 0; i < n; i++) {
        Particle *p = particle_alloc();
        if (!p) break;
        p->x = x + (candy_hash(i, (int)x, 67) - 0.5f) * 300;
        p->y = y - candy_hash(i, (int)y, 71) * 60;
        p->vx = (candy_hash(i, 3, 73) - 0.5f) * 60;
        p->vy = 40 + candy_hash(i, 5, 79) * 80;
        p->maxLife = p->life = 2.0f + candy_hash(i, 7, 83) * 1.5f;
        p->size = 3 + candy_hash(i, 11, 89) * 3;
        int ci = (int)(candy_hash(i, 13, 97) * 5);
        p->color = SPRINKLE_COLORS[ci % 5];
        p->kind = (i % 2 == 0) ? 0 : 1;
        p->active = true;
    }
}
// ============================================================
// Part 5：卡牌圖示／卡牌框／聖水管／皇冠計數
// ============================================================

// 卡牌圖示（迷你像素造型；cx,cy＝中心；s＝尺寸）
// 需同時在淺色（選牌畫面）與深色（手牌）背景下可讀，故帶黑邊。
// --- 卡牌圖示邊緣優化：三角形／圓形／線形圖形的黑描邊 ---
// 三角形頂點沿形心向外擴 pad 像素（作為黑描邊底）
static void tri_expand(const Vector2 in[3], Vector2 out[3], float pad)
{
    Vector2 cen = (Vector2){ (in[0].x + in[1].x + in[2].x) / 3.0f,
                             (in[0].y + in[1].y + in[2].y) / 3.0f };
    for (int i = 0; i < 3; i++) {
        float dx = in[i].x - cen.x, dy = in[i].y - cen.y;
        float len = sqrtf(dx * dx + dy * dy);
        if (len < 0.001f) { out[i] = in[i]; continue; }
        float k = (len + pad) / len;
        out[i] = (Vector2){ cen.x + dx * k, cen.y + dy * k };
    }
}

// 帶黑描邊三角形（pad＝描邊厚度）
static void icon_tri(Vector2 a, Vector2 b, Vector2 c, float pad, Color fill)
{
    Vector2 in[3] = { a, b, c }, out[3];
    tri_expand(in, out, pad);
    DrawTriangle(out[0], out[1], out[2], OUTLINE);
    DrawTriangle(a, b, c, fill);
}

// 帶黑描邊圓形（外圈 2px 黑邊）
static void icon_circle(float cx, float cy, float rad, Color fill)
{
    render_px_disc((int)cx, (int)cy, rad + 2, OUTLINE);
    render_px_disc((int)cx, (int)cy, rad, fill);
}

// 帶黑描邊線段（兩側各 1px 黑邊）
static void icon_line(Vector2 a, Vector2 b, float thick, Color fill)
{
    DrawLineEx(a, b, thick + 2, OUTLINE);
    DrawLineEx(a, b, thick, fill);
}

// 圓頭盔（高光）＋護目框＋臉（眼／嘴）＋圍巾橫帶＋軀幹（扣環）＋雙腳，整體黑描邊
static void icon_chibi(int x, int y, int r, const Chibi *cb)
{
    int k = r / 10; if (k < 1) k = 1;   // 像素單位
    int R = r * 3 / 4;                  // 頭半徑
    int hy = y - r / 5;                 // 頭中心 y
    int tw = R * 3 / 2;                 // 軀幹寬（預先計算，地面投影用）

    // --- 2.5D 光照：地面投影（半透明暗圓盤，增加立體落地感）---
    render_px_disc(x, y + r - k, r / 2 + k, (Color){ 8, 6, 16, 90 });

    // 頭盔圓頂（黑邊＋盔色＋2.5D 高光/陰影）
    render_px_disc(x, hy, R + k, OUTLINE);
    render_px_disc(x, hy, R, cb->helmet);
    // 左上緣受光弧（金屬高光，兩段亮度）
    px(x - R * 2 / 3, hy - R + R / 4, R / 2, R / 4, col_lighten(cb->helmet, 0.55f));
    px(x - R / 2, hy - R + R / 8, R / 3, R / 6, col_lighten(cb->helmetHi, 0.45f));
    // 右下陰影弧（背光面）
    px(x + R / 4, hy + R / 3, R / 2, R / 4, col_darken(cb->helmet, 0.35f));
    // 頂部高光塊（原有）
    px(x + R / 4, hy - R * 2 / 3, R / 2, R / 3, cb->helmetHi);
    // 護目框（trim）＋上緣高光
    int vw = R + R / 2, vh = R;
    int vx = x - vw / 2, vy = hy - R / 6;
    px(vx - k, vy - k, vw + 2 * k, vh + 2 * k, OUTLINE);
    px(vx, vy, vw, vh, cb->trim);
    px(vx, vy, vw, k, col_lighten(cb->trim, 0.35f));
    // 臉＋眼＋嘴（2.5D：盔下陰影＋眼反光＋臉頰高光）
    int fx = vx + k, fy = vy + k, fw = vw - 2 * k, fh = vh - 2 * k;
    px(fx, fy, fw, fh, cb->face);
    px(fx, fy, fw, fh / 4, col_darken(cb->face, 0.28f));   // 頭盔投影
    int ew = fw / 5, eh = fh / 4;
    int ex1 = fx + fw / 5, ex2 = fx + fw - 2 * (fw / 5), ey = fy + fh / 5;
    px(ex1, ey, ew, eh, cb->eye);
    px(ex2, ey, ew, eh, cb->eye);
    px(ex1 + ew / 3, ey + eh / 6, ew / 3, eh / 4, (Color){ 255, 255, 255, 235 });  // 眼反光
    px(ex2 + ew / 3, ey + eh / 6, ew / 3, eh / 4, (Color){ 255, 255, 255, 235 });
    px(fx + fw / 3, fy + fh - fh / 3, fw / 3, fh / 5, cb->mouth);
    px(fx + k, fy + fh / 2, fw / 6, fh / 5, col_lighten(cb->face, 0.30f));              // 左頰高光
    px(fx + fw - fw / 6 - k, fy + fh / 2, fw / 6, fh / 5, col_lighten(cb->face, 0.30f)); // 右頰高光
    // 圍巾橫帶（2.5D：上緣高光）
    int by = vy + vh + k;
    px(x - R - k, by, R * 2 + 2 * k, 3 * k + 2, OUTLINE);
    px(x - R, by + 1, R * 2, 3 * k, cb->band);
    px(x - R, by + 1, R * 2, k, col_lighten(cb->band, 0.30f));
    // 軀幹＋扣環（2.5D：上亮下暗漸層＋左緣受光＋右緣陰影）
    int ty = by + 3 * k + 2, th = y + r - ty;
    px(x - tw / 2 - k, ty, tw + 2 * k, th + k, OUTLINE);
    px(x - tw / 2, ty, tw, th, cb->torso);
    px(x - tw / 2, ty, tw, th / 3, col_lighten(cb->torso, 0.22f));
    px(x - tw / 2, ty + th - th / 4, tw, th / 4, col_darken(cb->torso, 0.30f));
    px(x - tw / 2, ty, k, th, col_lighten(cb->torso, 0.40f));
    px(x + tw / 2 - k, ty, k, th, col_darken(cb->torso, 0.35f));
    px(x - tw / 6, ty + th / 3, tw / 3, th / 4, cb->buckle);
    px(x - tw / 6, ty + th / 3, tw / 3, k, col_lighten(cb->buckle, 0.40f));
    // 雙腳
    px(x - tw / 2, y + r - 2 * k, tw / 3, 2 * k, OUTLINE);
    px(x + tw / 2 - tw / 3, y + r - 2 * k, tw / 3, 2 * k, OUTLINE);
    // 配件
    if (cb->variant == 1) {   // 哥布林尖耳
        icon_tri((Vector2){ x - R, hy }, (Vector2){ x - R - 3 * k, hy - 3 * k },
                 (Vector2){ x - R + 2 * k, hy + 2 * k }, k, cb->helmet);
        icon_tri((Vector2){ x + R, hy }, (Vector2){ x + R + 3 * k, hy - 3 * k },
                 (Vector2){ x + R - 2 * k, hy + 2 * k }, k, cb->helmet);
    } else if (cb->variant == 2) {   // 翅膀
        icon_tri((Vector2){ x - R, hy }, (Vector2){ x - R - 4 * k, hy - 3 * k },
                 (Vector2){ x - R + 2 * k, hy + 3 * k }, k, (Color){ 235, 235, 245, 255 });
        icon_tri((Vector2){ x + R, hy }, (Vector2){ x + R + 4 * k, hy - 3 * k },
                 (Vector2){ x + R - 2 * k, hy + 3 * k }, k, (Color){ 235, 235, 245, 255 });
    } else if (cb->variant == 3) {   // 豬鼻
        px(x - 2 * k, hy + R / 2, 4 * k, 3 * k, OUTLINE);
        px(x - 2 * k + 1, hy + R / 2 + 1, 4 * k - 2, 3 * k - 2, cb->mouth);
    } else if (cb->variant == 4) {   // 鬍子
        px(x - R + k, fy + fh / 2, R * 2 - 2 * k, fh / 2, cb->mouth);
    }
}

// 各角色卡的 Q 版配色（卡牌圖示與戰場單位共用）
static void chibi_colors(CardType c, Chibi *cb)
{
    switch (c) {
        case CARD_SKELETONS:
            *cb = (Chibi){ (Color){ 235, 230, 215, 255 }, (Color){ 255, 255, 245, 255 },
                (Color){ 120, 115, 105, 255 }, (Color){ 235, 230, 215, 255 },
                (Color){ 12, 8, 20, 255 }, (Color){ 12, 8, 20, 255 },
                (Color){ 150, 145, 135, 255 }, (Color){ 235, 230, 215, 255 },
                (Color){ 150, 145, 135, 255 }, 0 };
            break;
        case CARD_GOBLINS:
            *cb = (Chibi){ (Color){ 110, 200, 90, 255 }, (Color){ 150, 230, 130, 255 },
                (Color){ 90, 60, 40, 255 }, (Color){ 110, 200, 90, 255 },
                (Color){ 220, 60, 60, 255 }, (Color){ 60, 120, 50, 255 },
                (Color){ 110, 80, 50, 255 }, (Color){ 110, 80, 50, 255 },
                (Color){ 140, 105, 65, 255 }, 1 };
            break;
        case CARD_KNIGHT:
            *cb = (Chibi){ (Color){ 170, 170, 190, 255 }, (Color){ 225, 225, 240, 255 },
                (Color){ 210, 170, 60, 255 }, (Color){ 240, 200, 160, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 120, 80, 60, 255 },
                (Color){ 70, 110, 180, 255 }, (Color){ 150, 150, 170, 255 },
                (Color){ 90, 90, 110, 255 }, 0 };
            break;
        case CARD_ARCHERS:
            *cb = (Chibi){ (Color){ 150, 100, 60, 255 }, (Color){ 190, 140, 90, 255 },
                (Color){ 100, 70, 40, 255 }, (Color){ 240, 200, 160, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 120, 80, 60, 255 },
                (Color){ 180, 60, 60, 255 }, (Color){ 180, 120, 80, 255 },
                (Color){ 120, 80, 50, 255 }, 0 };
            break;
        case CARD_MUSKETEER:
            *cb = (Chibi){ (Color){ 120, 80, 140, 255 }, (Color){ 160, 110, 180, 255 },
                (Color){ 80, 50, 100, 255 }, (Color){ 240, 200, 160, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 120, 80, 60, 255 },
                (Color){ 200, 60, 60, 255 }, (Color){ 120, 80, 140, 255 },
                (Color){ 90, 60, 110, 255 }, 0 };
            break;
        case CARD_VALKYRIE:
            *cb = (Chibi){ (Color){ 200, 170, 90, 255 }, (Color){ 235, 210, 130, 255 },
                (Color){ 150, 120, 50, 255 }, (Color){ 240, 200, 160, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 120, 80, 60, 255 },
                (Color){ 200, 60, 60, 255 }, (Color){ 200, 170, 90, 255 },
                (Color){ 150, 120, 50, 255 }, 2 };
            break;
        case CARD_MINI_PEKKA:
            *cb = (Chibi){ (Color){ 60, 60, 80, 255 }, (Color){ 90, 90, 110, 255 },
                (Color){ 40, 40, 55, 255 }, (Color){ 90, 90, 110, 255 },
                (Color){ 200, 60, 60, 255 }, (Color){ 30, 30, 40, 255 },
                (Color){ 40, 40, 55, 255 }, (Color){ 60, 60, 80, 255 },
                (Color){ 40, 40, 55, 255 }, 0 };
            break;
        case CARD_HOG_RIDER:
            *cb = (Chibi){ (Color){ 230, 160, 150, 255 }, (Color){ 245, 190, 180, 255 },
                (Color){ 160, 110, 70, 255 }, (Color){ 240, 180, 140, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 200, 120, 120, 255 },
                (Color){ 160, 110, 70, 255 }, (Color){ 160, 110, 70, 255 },
                (Color){ 110, 70, 40, 255 }, 3 };
            break;
        case CARD_BABY_DRAGON:
            *cb = (Chibi){ (Color){ 200, 80, 80, 255 }, (Color){ 235, 120, 120, 255 },
                (Color){ 150, 50, 50, 255 }, (Color){ 230, 110, 110, 255 },
                (Color){ 255, 230, 100, 255 }, (Color){ 120, 40, 40, 255 },
                (Color){ 150, 50, 50, 255 }, (Color){ 200, 80, 80, 255 },
                (Color){ 150, 50, 50, 255 }, 2 };
            break;
        case CARD_GIANT:
            *cb = (Chibi){ (Color){ 190, 140, 100, 255 }, (Color){ 225, 175, 135, 255 },
                (Color){ 140, 100, 60, 255 }, (Color){ 220, 170, 130, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 160, 110, 70, 255 },
                (Color){ 140, 100, 60, 255 }, (Color){ 190, 140, 100, 255 },
                (Color){ 140, 100, 60, 255 }, 4 };
            break;
        default:
            *cb = (Chibi){ (Color){ 160, 160, 180, 255 }, (Color){ 200, 200, 220, 255 },
                (Color){ 110, 110, 130, 255 }, (Color){ 200, 200, 220, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 120, 80, 60, 255 },
                (Color){ 110, 110, 130, 255 }, (Color){ 160, 160, 180, 255 },
                (Color){ 110, 110, 130, 255 }, 0 };
            break;
    }
}

// --- 卡牌 PNG 圖檔自動載入（assets/images/<名稱>.png）---
// 檔名表（依 CARD_COUNT 順序）；找不到檔或載入失敗 → 退回內建繪製，不崩潰。
static const char *CARD_PNG_NAMES[CARD_COUNT] = {
    "skeletons", "goblins", "zap", "knight", "archers", "cannon",
    "arrows", "goblin_barrel", "tesla", "musketeer", "valkyrie",
    "mini_pekka", "hog_rider", "fireball", "baby_dragon", "giant",
    "balloon", "rocket"
};

typedef struct {
    Texture2D tex;    // id==0 表示尚未載入或無檔
    bool tried;       // 已嘗試載入（避免每幀重複檢查檔案）
} CardPngCache;
static CardPngCache g_pngCache[CARD_COUNT];

// 取得卡牌 PNG 貼圖（延遲載入＋快取；失敗回傳 id==0 的空貼圖）
static Texture2D card_png_get(CardType c)
{
    if (c < 0 || c >= CARD_COUNT) return (Texture2D){ 0 };
    CardPngCache *pc = &g_pngCache[c];
    if (!pc->tried) {
        pc->tried = true;
        char path[128];
        snprintf(path, sizeof(path), "assets/images/%s.png", CARD_PNG_NAMES[c]);
        if (FileExists(path)) {
            Texture2D t = LoadTexture(path);
            if (t.id != 0) {
                SetTextureFilter(t, TEXTURE_FILTER_POINT);   // 像素風：最近鄰取樣
                pc->tex = t;
            }
        }
    }
    return pc->tex;
}

// ============================================================
// 每張卡牌的視覺識別：獨立強調色（accent）
// - 18 張卡各有一組主題強調色，套用於：右上角菱形寶石、
//   卡名文字染色、卡面頂緣亮線，讓每張卡在稀有度配色之外
//   仍有自己的辨識度。
// ============================================================
static Color card_accent(CardType c)
{
    switch (c) {
        case CARD_SKELETONS:     return (Color){ 235, 230, 215, 255 };  // 骷髏：白骨
        case CARD_GOBLINS:       return (Color){ 100, 210, 80, 255 };   // 哥布林：綠
        case CARD_ZAP:           return (Color){ 255, 235, 50, 255 };   // 電擊：電光黃
        case CARD_KNIGHT:        return (Color){ 90, 130, 230, 255 };   // 騎士：鋼藍
        case CARD_ARCHERS:       return (Color){ 185, 125, 65, 255 };   // 弓箭手：皮革棕
        case CARD_CANNON:        return (Color){ 120, 130, 150, 255 };  // 加農砲：砲灰
        case CARD_ARROWS:        return (Color){ 210, 220, 235, 255 };  // 箭雨：銀白
        case CARD_GOBLIN_BARREL: return (Color){ 150, 100, 55, 255 };   // 滾桶：木桶棕
        case CARD_TESLA:         return (Color){ 80, 200, 255, 255 };   // 電磁砲：電光藍
        case CARD_MUSKETEER:     return (Color){ 165, 100, 210, 255 };  // 火槍手：紫
        case CARD_VALKYRIE:      return (Color){ 245, 205, 80, 255 };   // 女武神：金
        case CARD_MINI_PEKKA:    return (Color){ 170, 30, 50, 255 };    // 迷你皮卡：深紅
        case CARD_HOG_RIDER:     return (Color){ 245, 160, 150, 255 };  // 野豬騎士：豬粉
        case CARD_FIREBALL:      return (Color){ 255, 160, 30, 255 };   // 火球：橘
        case CARD_BABY_DRAGON:   return (Color){ 240, 110, 60, 255 };   // 幼龍：龍橙紅
        case CARD_GIANT:         return (Color){ 215, 165, 115, 255 };  // 巨人：小麥
        case CARD_BALLOON:       return (Color){ 250, 70, 110, 255 };   // 氣球：桃紅
        case CARD_ROCKET:        return (Color){ 250, 245, 245, 255 };  // 火箭：白
        default:                 return (Color){ 200, 200, 210, 255 };
    }
}

// 像素菱形寶石（黑描邊＋上亮下暗＋高光點）：卡牌右上角識別 gem
static void accent_gem(int cx, int cy, int r, Color accent)
{
    // 黑描邊菱形（外擴一圈）
    for (int dy = -r - 1; dy <= r + 1; dy++) {
        int w = (r + 1) - (dy < 0 ? -dy : dy);
        if (w > 0) px(cx - w, cy + dy, 2 * w + 1, 1, OUTLINE);
    }
    // 內部填充：上半亮面、下半原色
    for (int dy = -r; dy <= r; dy++) {
        int w = r - (dy < 0 ? -dy : dy);
        if (w <= 0) continue;
        Color c = (dy < 0) ? col_lighten(accent, 0.30f) : accent;
        px(cx - w, cy + dy, 2 * w + 1, 1, c);
    }
    // 高光點
    px(cx - 1, cy - r + 1, 2, 2, col_lighten(accent, 0.65f));
}

void render_draw_card_icon(CardType c, float cx, float cy, float s)
{
    // 優先使用外部 PNG（存在且載入成功）；否則退回內建向量繪製
    Texture2D png = card_png_get(c);
    if (png.id != 0) {
        Rectangle src = { 0.0f, 0.0f, (float)png.width, (float)png.height };
        Rectangle dst = { cx - s * 0.5f, cy - s * 0.5f, s, s };
        DrawTexturePro(png, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        return;
    }

    int x = (int)cx, y = (int)cy, r = (int)(s * 0.5f);
    switch (c) {
        case CARD_SKELETONS: {
            // 骷髏：白骨＋黑眼窝
            Chibi cb = { (Color){ 235, 230, 215, 255 }, (Color){ 255, 255, 245, 255 },
                (Color){ 120, 115, 105, 255 }, (Color){ 235, 230, 215, 255 },
                (Color){ 12, 8, 20, 255 }, (Color){ 12, 8, 20, 255 },
                (Color){ 150, 145, 135, 255 }, (Color){ 235, 230, 215, 255 },
                (Color){ 150, 145, 135, 255 }, 0 };
            icon_chibi(x, y, r, &cb);
            break;
        }
        case CARD_GOBLIN_BARREL: {
            // 木桶
            px(x - r, y - r / 2, r * 2, r + r / 2, OUTLINE);
            px(x - r + 1, y - r / 2 + 1, r * 2 - 2, r + r / 2 - 2, (Color){ 110, 80, 50, 255 });
            px(x - r + 1, y - r / 2 + 1, r * 2 - 2, 2, (Color){ 140, 105, 65, 255 });
            break;
        }
        case CARD_GOBLINS: {
            // 哥布林：綠臉＋尖耳＋紅眼
            Chibi cb = { (Color){ 110, 200, 90, 255 }, (Color){ 150, 230, 130, 255 },
                (Color){ 90, 60, 40, 255 }, (Color){ 110, 200, 90, 255 },
                (Color){ 220, 60, 60, 255 }, (Color){ 60, 120, 50, 255 },
                (Color){ 110, 80, 50, 255 }, (Color){ 110, 80, 50, 255 },
                (Color){ 140, 105, 65, 255 }, 1 };
            icon_chibi(x, y, r, &cb);
            break;
        }
        case CARD_ZAP: {
            // 電擊：黃色閃電（黑描邊三角形）
            icon_tri((Vector2){ x + 2, y - r }, (Vector2){ x - r + 2, y + 2 },
                     (Vector2){ x - 1, y + 2 }, 1.5f, (Color){ 255, 240, 90, 255 });
            icon_tri((Vector2){ x - 1, y + 2 }, (Vector2){ x + r - 2, y - 2 },
                     (Vector2){ x + 1, y - 2 }, 1.5f, (Color){ 255, 240, 90, 255 });
            icon_tri((Vector2){ x - 2, y + r }, (Vector2){ x + r - 2, y - 1 },
                     (Vector2){ x + 1, y - 1 }, 1.5f, (Color){ 255, 220, 60, 255 });
            break;
        }
        case CARD_KNIGHT: {
            // 騎士：銀盔＋金護目框＋藍圍巾（參考圖 Q 版風格）
            Chibi cb = { (Color){ 170, 170, 190, 255 }, (Color){ 225, 225, 240, 255 },
                (Color){ 210, 170, 60, 255 }, (Color){ 240, 200, 160, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 120, 80, 60, 255 },
                (Color){ 70, 110, 180, 255 }, (Color){ 150, 150, 170, 255 },
                (Color){ 90, 90, 110, 255 }, 0 };
            icon_chibi(x, y, r, &cb);
            break;
        }
        case CARD_ARCHERS: {
            // 弓箭手：棕色兜帽＋紅圍巾
            Chibi cb = { (Color){ 150, 100, 60, 255 }, (Color){ 190, 140, 90, 255 },
                (Color){ 100, 70, 40, 255 }, (Color){ 240, 200, 160, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 120, 80, 60, 255 },
                (Color){ 180, 60, 60, 255 }, (Color){ 180, 120, 80, 255 },
                (Color){ 120, 80, 50, 255 }, 0 };
            icon_chibi(x, y, r, &cb);
            break;
        }
        case CARD_CANNON: {
            // 加農砲：砲管＋底座
            px(x - r + 2, y + 2, r * 2 - 4, r - 4, OUTLINE);
            px(x - r + 3, y + 3, r * 2 - 6, r - 6, (Color){ 90, 90, 100, 255 });
            px(x - 2, y - r + 2, 6, r, (Color){ 60, 60, 70, 255 });  // 砲管
            px(x - 1, y - r + 3, 4, r - 2, (Color){ 100, 100, 115, 255 });
            break;
        }
        case CARD_ARROWS: {
            // 箭雨：三支箭（黑描邊箭身與箭頭）
            for (int i = -1; i <= 1; i++) {
                int ax = x + i * 5;
                icon_line((Vector2){ ax, y - r + 2 }, (Vector2){ ax, y + r - 4 }, 2,
                          (Color){ 180, 140, 90, 255 });
                icon_tri((Vector2){ ax - 2, y + r - 4 }, (Vector2){ ax + 2, y + r - 4 },
                         (Vector2){ ax, y + r }, 1.0f, (Color){ 220, 220, 220, 255 });
            }
            break;
        }
        case CARD_TESLA: {
            // 電塔：線圈＋電弧
            px(x - 3, y - r + 4, 6, r * 2 - 8, OUTLINE);
            px(x - 2, y - r + 5, 4, r * 2 - 10, (Color){ 80, 120, 160, 255 });
            for (int i = 0; i < 3; i++)
                px(x - 4, y - r + 6 + i * 5, 8, 2, (Color){ 120, 200, 255, 255 });
            px(x - 2, y - r + 2, 4, 3, (Color){ 200, 240, 255, 255 });
            break;
        }
        case CARD_MUSKETEER: {
            // 火槍手：紫色帽＋紅圍巾
            Chibi cb = { (Color){ 120, 80, 140, 255 }, (Color){ 160, 110, 180, 255 },
                (Color){ 80, 50, 100, 255 }, (Color){ 240, 200, 160, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 120, 80, 60, 255 },
                (Color){ 200, 60, 60, 255 }, (Color){ 120, 80, 140, 255 },
                (Color){ 90, 60, 110, 255 }, 0 };
            icon_chibi(x, y, r, &cb);
            break;
        }
        case CARD_VALKYRIE: {
            // 女武神：金盔＋白翅膀
            Chibi cb = { (Color){ 200, 170, 90, 255 }, (Color){ 235, 210, 130, 255 },
                (Color){ 150, 120, 50, 255 }, (Color){ 240, 200, 160, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 120, 80, 60, 255 },
                (Color){ 200, 60, 60, 255 }, (Color){ 200, 170, 90, 255 },
                (Color){ 150, 120, 50, 255 }, 2 };
            icon_chibi(x, y, r, &cb);
            break;
        }
        case CARD_MINI_PEKKA: {
            // 迷你皮卡：黑盔＋紅眼
            Chibi cb = { (Color){ 60, 60, 80, 255 }, (Color){ 90, 90, 110, 255 },
                (Color){ 40, 40, 55, 255 }, (Color){ 90, 90, 110, 255 },
                (Color){ 200, 60, 60, 255 }, (Color){ 30, 30, 40, 255 },
                (Color){ 40, 40, 55, 255 }, (Color){ 60, 60, 80, 255 },
                (Color){ 40, 40, 55, 255 }, 0 };
            icon_chibi(x, y, r, &cb);
            break;
        }
        case CARD_HOG_RIDER: {
            // 飛斧騎士：豬臉＋豬鼻
            Chibi cb = { (Color){ 230, 160, 150, 255 }, (Color){ 245, 190, 180, 255 },
                (Color){ 160, 110, 70, 255 }, (Color){ 240, 180, 140, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 200, 120, 120, 255 },
                (Color){ 160, 110, 70, 255 }, (Color){ 160, 110, 70, 255 },
                (Color){ 110, 70, 40, 255 }, 3 };
            icon_chibi(x, y, r, &cb);
            break;
        }
        case CARD_FIREBALL: {
            // 火球：橘紅球＋火焰尾（黑描邊圓與三角）
            icon_circle(x, y + 2, r - 2, (Color){ 255, 120, 40, 255 });
            render_px_disc(x, y + 2, r - 4, (Color){ 255, 200, 80, 255 });
            icon_tri((Vector2){ x - 3, y - r + 2 }, (Vector2){ x + 3, y - r + 2 },
                     (Vector2){ x, y - 2 }, 1.0f, (Color){ 255, 160, 60, 255 });
            break;
        }
        case CARD_BABY_DRAGON: {
            // 幼龍：紅龍＋白翅膀＋黃眼
            Chibi cb = { (Color){ 200, 80, 80, 255 }, (Color){ 235, 120, 120, 255 },
                (Color){ 150, 50, 50, 255 }, (Color){ 230, 110, 110, 255 },
                (Color){ 255, 230, 100, 255 }, (Color){ 120, 40, 40, 255 },
                (Color){ 150, 50, 50, 255 }, (Color){ 200, 80, 80, 255 },
                (Color){ 150, 50, 50, 255 }, 2 };
            icon_chibi(x, y, r, &cb);
            break;
        }
        case CARD_GIANT: {
            // 巨人：大臉＋大鬍子
            Chibi cb = { (Color){ 190, 140, 100, 255 }, (Color){ 225, 175, 135, 255 },
                (Color){ 140, 100, 60, 255 }, (Color){ 220, 170, 130, 255 },
                (Color){ 40, 30, 30, 255 }, (Color){ 160, 110, 70, 255 },
                (Color){ 140, 100, 60, 255 }, (Color){ 190, 140, 100, 255 },
                (Color){ 140, 100, 60, 255 }, 4 };
            icon_chibi(x, y, r, &cb);
            break;
        }
        case CARD_BALLOON: {
            // 氣球：紅球＋籃子（黑描邊球體）
            icon_circle(x, y - 2, r - 2, (Color){ 220, 70, 70, 255 });
            render_px_disc(x, y - 2, r - 4, (Color){ 250, 120, 120, 255 });
            px(x - 4, y + r - 6, 8, 5, OUTLINE);
            px(x - 3, y + r - 5, 6, 3, (Color){ 140, 100, 60, 255 });
            DrawLineEx((Vector2){ x - 3, y + r - 6 }, (Vector2){ x - 2, y + 2 }, 1, OUTLINE);
            DrawLineEx((Vector2){ x + 3, y + r - 6 }, (Vector2){ x + 2, y + 2 }, 1, OUTLINE);
            break;
        }
        case CARD_ROCKET: {
            // 火箭：白色火箭＋尾焰
            px(x - 3, y - r + 2, 6, r * 2 - 6, OUTLINE);
            px(x - 2, y - r + 3, 4, r * 2 - 8, (Color){ 230, 230, 240, 255 });
            // 尾翼與尾焰（黑描邊三角形）
            icon_tri((Vector2){ x - 3, y - r + 6 }, (Vector2){ x - 6, y - r + 2 },
                     (Vector2){ x - 3, y - r + 2 }, 1.0f, (Color){ 200, 60, 60, 255 });
            icon_tri((Vector2){ x + 3, y - r + 6 }, (Vector2){ x + 6, y - r + 2 },
                     (Vector2){ x + 3, y - r + 2 }, 1.0f, (Color){ 200, 60, 60, 255 });
            icon_tri((Vector2){ x - 2, y + r - 4 }, (Vector2){ x + 2, y + r - 4 },
                     (Vector2){ x, y + r }, 1.0f, (Color){ 255, 180, 60, 255 });
            break;
        }
        default: break;
    }
}

// 卡牌：元氣騎士風——深色石金屬框＋稀有度漸層卡面＋紫水晶聖水徽章
// hover（滑鼠偵測，唯讀）→ 卡牌上跳＋霓虹金像素光暈；聖水不足→深灰像素網格罩
void render_draw_card(float x, float y, float w, float h,
                      CardType c, int elixir, bool affordable, bool selected)
{
    // 記錄選取狀態（供 render_draw_arena 畫部署預覽圈）
    g_deployPreviewActive = selected;

    // 牌組選擇大廳偵測：此版面（w>=100 且 y<550）只在選牌畫面出現；
    // 鏡像選取狀態與張數，供覆蓋層重繪與統計。
    if (ds_is_deck_layout(w, y)) {
        if ((int)c >= 0 && (int)c < CARD_COUNT) {
            g_dsSelected[(int)c] = selected;
            g_dsActive = true;
        }
    }

    // hover 偵測（唯讀輸入；命中判定仍以原位置為準，僅視覺跳起）
    Vector2 m = GetMousePosition();
    bool hover = CheckCollisionPointRec(m, (Rectangle){ x, y, w, h });
    float jump = hover ? 6.0f : 0.0f;

    int ix = (int)x, iy = (int)(y - jump), iw = (int)w, ih = (int)h;

    // 稀有度分級（依聖水費用）：1-2 普通（銀灰）／3-4 稀有（橘金）／5-6 史詩（亮紫＋光暈）
    Color rarA, rarB, frame, frameHi, frameLo;
    bool epic = false;
    if (elixir <= 2) {
        rarA = (Color){ 128, 134, 150, 255 }; rarB = (Color){ 46, 50, 64, 255 };    // 普通：銀灰
        frame = (Color){ 148, 154, 170, 255 };
        frameHi = (Color){ 216, 222, 236, 255 };
        frameLo = (Color){ 84, 88, 104, 255 };
    } else if (elixir <= 4) {
        rarA = (Color){ 196, 128, 48, 255 };  rarB = (Color){ 74, 40, 12, 255 };    // 稀有：橘金
        frame = (Color){ 224, 148, 48, 255 };
        frameHi = (Color){ 255, 214, 120, 255 };
        frameLo = (Color){ 140, 82, 20, 255 };
    } else {
        rarA = (Color){ 158, 72, 224, 255 };  rarB = (Color){ 56, 16, 96, 255 };    // 史詩：亮紫
        frame = (Color){ 168, 84, 240, 255 };
        frameHi = (Color){ 226, 170, 255, 255 };
        frameLo = (Color){ 92, 34, 148, 255 };
        epic = true;
    }

    // 每張卡牌的獨立強調色（識別 gem／卡名染色／卡面頂緣亮線）
    Color accent = card_accent(c);

    // 底部陰影座（畫在原點位置；hover 跳起時形成 2.5D 浮空感）
    px(ix + 5, (int)y + ih - 5, iw - 10, 8, (Color){ 0, 0, 0, 100 });

    // 史詩：外圈紫色光暈（呼吸動畫）
    if (epic) {
        float pulse = 0.6f + 0.4f * sinf(GetTime() * 4.0f + (float)c);
        px(ix - 6, iy - 6, iw + 12, ih + 12,
           (Color){ 190, 100, 255, (unsigned char)(30 + 26 * pulse) });
    }

    // hover／選取：霓虹金像素光暈（兩層，呼吸動畫）
    if (hover || selected) {
        float pulse = 0.6f + 0.4f * sinf(GetTime() * 6.0f);
        px(ix - 7, iy - 7, iw + 14, ih + 14,
           (Color){ 255, 210, 80, (unsigned char)(36 + 34 * pulse) });
        px(ix - 4, iy - 4, iw + 8, ih + 8,
           (Color){ 255, 240, 150, (unsigned char)(66 + 44 * pulse) });
    }

    // 雙像素厚黑邊（外框）
    px(ix - 3, iy - 3, iw + 6, ih + 6, OUTLINE);
    px(ix - 1, iy - 1, iw + 2, ih + 2, OUTLINE);

    // 雙層斜角浮雕框（稀有度配色；上亮下暗斜面）
    px(ix, iy, iw, ih, frame);
    px(ix, iy, iw, 3, frameHi);                                // 上緣高光
    px(ix, iy + ih - 3, iw, 3, frameLo);                       // 下緣陰影
    px(ix, iy, 3, ih, col_lighten(frame, 0.18f));              // 左緣
    px(ix + iw - 3, iy, 3, ih, col_darken(frame, 0.35f));      // 右緣
    // 內層斜角（第二層浮雕）
    px(ix + 3, iy + 3, iw - 6, ih - 6, col_darken(frame, 0.22f));
    px(ix + 3, iy + 3, iw - 6, 2, col_lighten(frame, 0.30f));
    px(ix + 3, iy + ih - 5, iw - 6, 2, col_darken(frame, 0.45f));
    // 四角斜面亮角
    px(ix + 1, iy + 1, 7, 2, frameHi);
    px(ix + 1, iy + 1, 2, 7, frameHi);
    px(ix + iw - 8, iy + ih - 3, 7, 2, frameLo);
    px(ix + iw - 3, iy + ih - 8, 2, 7, frameLo);

    // 卡面：稀有度直向漸層（像素色帶）
    int fx = ix + 4, fy = iy + 4, fw = iw - 8, fh = ih - 8;
    int bands = 10;
    for (int b = 0; b < bands; b++) {
        float tt = (float)b / (float)(bands - 1);
        Color bc = {
            (unsigned char)(rarA.r + (rarB.r - rarA.r) * tt),
            (unsigned char)(rarA.g + (rarB.g - rarA.g) * tt),
            (unsigned char)(rarA.b + (rarB.b - rarA.b) * tt),
            255
        };
        int byy = fy + fh * b / bands;
        int bh = fh / bands + 1;
        if (byy + bh > fy + fh) bh = fy + fh - byy;
        px(fx, byy, fw, bh, bc);
    }
    // 卡面頂緣亮線（以卡牌強調色染色，強化每張卡的識別）＋黑內框
    px(fx, fy, fw, 2, col_lighten(accent, 0.25f));
    DrawRectangleLines(fx - 1, fy - 1, fw + 2, fh + 2, OUTLINE);

    // 卡名（像素風：黑邊白字，畫在卡上方；低解析度管線最小字級為
    // scale 2＝16px，卡面寬度塞不下，故沿用「卡上方」的原始設計）。
    // 長卡名以「水平壓縮間距」塞進自己的版面槽（相鄰卡牌間距），
    // 避免與鄰卡名稱重疊：大廳卡距 126、手牌卡距 100、NEXT 預覽 60 寬。
    const CardDef *def = card_get(c);
    if (def && def->name) {
        int tw = MeasureText(def->name, 14);
        int maxW;
        if (ds_is_deck_layout(w, y)) maxW = 124;        // 大廳：卡距 126 − 2
        else if (w >= 90)           maxW = 98;          // 手牌：卡距 100 − 2
        else                        maxW = 90;          // NEXT 預覽（60 寬）
        int nx = (tw <= maxW) ? (int)(x + w * 0.5f - tw * 0.5f)
                              : (int)(x + w * 0.5f - maxW * 0.5f);
        // 卡名以卡牌強調色染色（朝白色混合，維持深底可讀性）
        draw_text_outline_fit(def->name, nx, (int)y - 18, 14,
                              maxW, col_lighten(accent, 0.45f));
    }

    // 圖示（置中偏下，避開卡名區）
    float iconS = (iw < ih ? iw : ih) * 0.44f;
    render_draw_card_icon(c, ix + iw / 2.0f, iy + ih * 0.58f, iconS);

    // 聖水費用：左上角洋紅水滴圖示（Supercell 風；取代舊左下水晶）
    int bx = ix + 5, by = iy + 5;
    ds_elixir_drop(bx + 9, by + 11, 10, (Color){ 214, 40, 150, 255 },
                   (Color){ 255, 140, 210, 255 });
    char buf[8];
    snprintf(buf, sizeof(buf), "%d", elixir);
    int tw = MeasureText(buf, 12);
    // 數字置中於水滴圓盤（圓心 by+11，字高 14 → 頂部 by+4）
    draw_text_outline(buf, bx + 9 - tw / 2, by + 4, 12,
                      (Color){ 255, 255, 255, 255 }, OUTLINE);

    // 右上角：卡牌識別菱形 gem（強調色，與左上聖水水滴呼應）
    accent_gem(ix + iw - 12, iy + 14, 6, accent);

    // 等級標籤（左下角；低解析度最小字級 16px，上移避免貼齊卡底邊）
    draw_text_outline("Lv.11", ix + 5, iy + ih - 21, 10,
                      (Color){ 235, 235, 245, 255 }, OUTLINE);

    // 進度條（右下角：深藍底＋亮藍填充＋白框）
    int pbw = 34, pbh = 7;
    int pbx = ix + iw - 5 - pbw, pby = iy + ih - 14;
    px(pbx - 1, pby - 1, pbw + 2, pbh + 2, OUTLINE);
    px(pbx, pby, pbw, pbh, (Color){ 16, 28, 66, 255 });
    px(pbx, pby, pbw * 2 / 3, pbh, (Color){ 70, 150, 255, 255 });
    px(pbx, pby, pbw * 2 / 3, 2, (Color){ 150, 205, 255, 255 });
    DrawRectangleLines(pbx - 1, pby - 1, pbw + 2, pbh + 2,
                       (Color){ 235, 235, 245, 255 });

    // 聖水不足：深灰像素網格罩
    if (!affordable) {
        px(ix, iy, iw, ih, (Color){ 14, 12, 20, 150 });
        for (int gy = 0; gy < ih; gy += 6)
            for (int gx = 0; gx < iw; gx += 6)
                if (((gx / 6) + (gy / 6)) % 2 == 0)
                    px(ix + gx + 1, iy + gy + 1, 3, 3, (Color){ 64, 60, 74, 110 });
    }

    // 選取：頂緣金色光條（避開左上水滴圖示）
    if (selected)
        px(ix + 26, iy + 4, iw - 30, 3, (Color){ 255, 232, 120, 255 });
}

// 聖水能量條：元氣騎士風——深色鐵像素框＋紫霓虹漸層填充＋氣泡/高光＋水晶徽章
void render_draw_elixir(float x, float y, float w, float h, float elixir, float max)
{
    int ix = (int)x, iy = (int)y, iw = (int)w, ih = (int)h;
    float t = GetTime();

    // 外框：雙層黑邊＋深色鐵框（上亮下暗）
    px(ix - 5, iy - 5, iw + 10, ih + 10, OUTLINE);
    Color iron = (Color){ 56, 52, 66, 255 };
    px(ix - 3, iy - 3, iw + 6, ih + 6, iron);
    px(ix - 3, iy - 3, iw + 6, 3, col_lighten(iron, 0.32f));
    px(ix - 3, iy + ih, iw + 6, 3, col_darken(iron, 0.45f));
    px(ix - 3, iy - 3, 3, ih + 6, col_lighten(iron, 0.16f));
    px(ix + iw, iy - 3, 3, ih + 6, col_darken(iron, 0.30f));
    // 四角鉚釘
    px(ix - 2, iy - 2, 3, 3, (Color){ 100, 96, 110, 255 });
    px(ix + iw - 1, iy - 2, 3, 3, (Color){ 100, 96, 110, 255 });
    px(ix - 2, iy + ih - 1, 3, 3, (Color){ 30, 27, 38, 255 });
    px(ix + iw - 1, iy + ih - 1, 3, 3, (Color){ 30, 27, 38, 255 });

    // 內部暗底
    px(ix, iy, iw, ih, (Color){ 20, 14, 32, 255 });

    // 填充比例
    float ratio = max > 0 ? elixir / max : 0;
    if (ratio < 0) ratio = 0;
    if (ratio > 1) ratio = 1;
    int fillH = (int)(ih * ratio);

    // 紫霓虹漸層填充（由下往上，像素色帶）
    if (fillH > 0) {
        int top = iy + ih - fillH;
        Color lo = (Color){ 88, 28, 158, 255 };    // 底部深紫
        Color hi = (Color){ 224, 124, 255, 255 };  // 頂部亮紫
        int nb = fillH / 4;
        for (int b = 0; b < nb; b++) {
            float tt = (float)b / (float)(nb > 1 ? nb - 1 : 1);
            Color bc = {
                (unsigned char)(lo.r + (hi.r - lo.r) * tt),
                (unsigned char)(lo.g + (hi.g - lo.g) * tt),
                (unsigned char)(lo.b + (hi.b - lo.b) * tt),
                255
            };
            px(ix + 2, iy + ih - (b + 1) * 4, iw - 4, 4, bc);
        }
        int rem = fillH - nb * 4;   // 頂部剩餘色帶
        if (rem > 0)
            px(ix + 2, top, iw - 4, rem, hi);

        // 液面高光（閃爍）
        float shim = 0.7f + 0.3f * sinf(t * 7.0f);
        px(ix + 3, top, iw - 6, 2,
           (Color){ 255, 225, 255, (unsigned char)(150 + 80 * shim) });

        // 氣泡（確定性位置＋上浮動畫）
        for (int i = 0; i < 6; i++) {
            float seed = candy_hash(i, 7, 3);
            float bxp = ix + 4 + seed * (iw - 10);
            float span = fillH > 10 ? fillH - 10 : 10;
            float byy = iy + ih - 4 - fmodf(t * (16.0f + seed * 22.0f) + seed * 97.0f, span);
            px((int)bxp, (int)byy, 3, 3, (Color){ 255, 235, 255, 130 });
        }
    }

    // 玻璃反光條
    px(ix + 3, iy + 4, 3, ih - 8, (Color){ 255, 255, 255, 34 });

    // 像素點刻度（每 1 聖水一個亮點，靠右側）
    for (int i = 1; i < (int)max; i++) {
        float sy = iy + ih - ih * ((float)i / max);
        px(ix + iw - 6, (int)sy - 1, 3, 3, (Color){ 255, 255, 255, 88 });
    }

    // 管頂紫水晶徽章（閃爍光暈）
    float cp = 0.72f + 0.28f * sinf(t * 5.0f) + 0.12f * sinf(t * 13.0f);
    if (cp > 1.0f) cp = 1.0f;
    int cx = ix + iw / 2 - 11, cy = iy - 36;
    DrawCircle(cx + 11, cy + 11, 15, (Color){ 175, 85, 255, (unsigned char)(56 * cp) });
    px(cx - 1, cy - 1, 24, 24, OUTLINE);
    px(cx, cy, 22, 22, (Color){ 126, 54, 208, 255 });
    px(cx + 1, cy + 1, 20, 7, (Color){ 196, 128, 255, 255 });
    px(cx + 2, cy + 2, 6, 4, (Color){ 250, 235, 255, 255 });
    px(cx + 1, cy + 16, 20, 5, (Color){ 64, 26, 122, 255 });

    // 聖水數字（徽章右側，大字黑邊）
    draw_text_outline(TextFormat("%.0f", elixir), cx + 28, cy + 2, 24,
                      (Color){ 255, 240, 255, 255 }, OUTLINE);
}

// 皇冠計數：深色像素石底座＋發光黃/白高對比文字（元氣騎士風）
void render_draw_crowns(int x, int y, int crowns, const char *label)
{
    float t = GetTime();

    // 石底座（雙層黑邊＋深灰斜面＋四角鉚釘）
    int px0 = x - 10, py0 = y - 26, pw = 132, ph = 60;
    px(px0 - 2, py0 - 2, pw + 4, ph + 4, OUTLINE);
    Color base = (Color){ 46, 42, 56, 255 };
    px(px0, py0, pw, ph, base);
    px(px0, py0, pw, 3, col_lighten(base, 0.30f));
    px(px0, py0 + ph - 3, pw, 3, col_darken(base, 0.45f));
    px(px0, py0, 3, ph, col_lighten(base, 0.16f));
    px(px0 + pw - 3, py0, 3, ph, col_darken(base, 0.30f));
    px(px0 + 5, py0 + 5, 4, 4, (Color){ 96, 92, 106, 255 });
    px(px0 + pw - 9, py0 + 5, 4, 4, (Color){ 96, 92, 106, 255 });
    px(px0 + 5, py0 + ph - 9, 4, 4, (Color){ 28, 25, 36, 255 });
    px(px0 + pw - 9, py0 + ph - 9, 4, 4, (Color){ 28, 25, 36, 255 });

    // 標籤（黑邊發光黃字）
    draw_text_outline(label, px0 + 12, py0 + 7, 14,
                      (Color){ 255, 232, 140, 255 }, OUTLINE);

    // 三顆皇冠（點亮＝已得；亮者帶呼吸光暈）
    for (int i = 0; i < 3; i++) {
        int cx = x + i * 30;
        bool lit = (i < crowns);
        if (lit) {
            float pulse = 0.6f + 0.4f * sinf(t * 4.0f + i * 1.3f);
            DrawCircle(cx + 12, y + 14, 17,
                       (Color){ 255, 210, 90, (unsigned char)(36 + 30 * pulse) });
        }
        Color cc = lit ? (Color){ 255, 205, 80, 255 } : (Color){ 76, 70, 88, 255 };
        Color cd = lit ? (Color){ 212, 70, 70, 255 } : (Color){ 52, 48, 62, 255 };
        draw_crown_icon(cx, y + 2, 24, cc, cd);
    }

    // 數字（高對比白字黑邊）
    draw_text_outline(TextFormat("%d", crowns), x + 98, y + 4, 22,
                      (Color){ 255, 250, 225, 255 }, OUTLINE);
}

// ============================================================
// 牌組選擇大廳（Supercell 風格覆蓋層）
// 版面常數與 main.c 的 ds_card_rect／ds_diff_rect／ds_arena_rect 一致；
// 命中區域維持原位置，僅視覺全面取代（皇室戰爭風大廳）。
// ============================================================
#define DS_COLS       7
#define DS_CARD_W     112
#define DS_CARD_H     110
#define DS_GAP        14
#define DS_ROW_Y      180
#define DS_ROW_PITCH  130
#define DS_DIFF_W     160
#define DS_DIFF_H     32
#define DS_DIFF_GAP   20
#define DS_DIFF_Y     558
#define DS_ARENA_W    210
#define DS_ARENA_H    32
#define DS_ARENA_GAP  12
#define DS_ARENA_Y    558
#define DS_GROUP_GAP  44

static Rectangle ds_card_rect_local(int i)
{
    int col = i % DS_COLS, row = i / DS_COLS;
    int gridW = DS_COLS * DS_CARD_W + (DS_COLS - 1) * DS_GAP;
    int x0 = (SCREEN_W - gridW) / 2;
    return (Rectangle){
        (float)(x0 + col * (DS_CARD_W + DS_GAP)),
        (float)(DS_ROW_Y + row * DS_ROW_PITCH),
        (float)DS_CARD_W, (float)DS_CARD_H
    };
}

// 整列（難度群組＋間距＋場景群組）置中的最左 x（與 main.c ds_row_x0 一致）
static int ds_row_x0_local(void)
{
    int diffW  = AI_DIFF_COUNT * DS_DIFF_W + (AI_DIFF_COUNT - 1) * DS_DIFF_GAP;
    int arenaW = ARENA_THEME_COUNT * DS_ARENA_W + (ARENA_THEME_COUNT - 1) * DS_ARENA_GAP;
    return (SCREEN_W - (diffW + DS_GROUP_GAP + arenaW)) / 2;
}

static Rectangle ds_diff_rect_local(int i)
{
    return (Rectangle){
        (float)(ds_row_x0_local() + i * (DS_DIFF_W + DS_DIFF_GAP)),
        (float)DS_DIFF_Y, (float)DS_DIFF_W, (float)DS_DIFF_H
    };
}

static Rectangle ds_arena_rect_local(int i)
{
    int diffW = AI_DIFF_COUNT * DS_DIFF_W + (AI_DIFF_COUNT - 1) * DS_DIFF_GAP;
    int x0 = ds_row_x0_local() + diffW + DS_GROUP_GAP;
    return (Rectangle){
        (float)(x0 + i * (DS_ARENA_W + DS_ARENA_GAP)),
        (float)DS_ARENA_Y, (float)DS_ARENA_W, (float)DS_ARENA_H
    };
}

// 像素圓角矩形（2px 切角）
static void ds_round_rect(int x, int y, int w, int h, Color fill)
{
    px(x + 2, y, w - 4, h, fill);
    px(x, y + 2, w, h - 4, fill);
    px(x + 1, y + 1, w - 2, h - 2, fill);
}

// 像素菱形（背景格紋裝飾）
static void ds_diamond(int cx, int cy, int r, Color c)
{
    DrawPoly((Vector2){ (float)cx, (float)cy }, 4, (float)r, 0.0f, c);
}

// 聖水水滴圖示（尖頂＋圓底，洋紅）
static void ds_elixir_drop(int cx, int cy, int r, Color body, Color hi)
{
    px(cx - 1, cy - r - 5, 3, 5, body);
    px(cx - 2, cy - r - 3, 5, 4, body);
    render_px_disc(cx, cy, r, body);
    px(cx - r + 3, cy - 3, 3, 4, hi);
    px(cx - r + 2, cy + 1, 2, 2, hi);
}

// 防禦塔預覽底座（石塔＋城垛＋暗門拱；king=true 加皇冠）
static void ds_tower_preview(int x, int y, int w, int h, bool king)
{
    // 底部陰影座
    px(x - 4, y + h, w + 8, 5, (Color){ 0, 0, 0, 80 });
    // 塔身：石灰直向漸層帶
    int bands = 6;
    for (int b = 0; b < bands; b++) {
        float tt = (float)b / (float)(bands - 1);
        px(x, y + h * b / bands, w, h / bands + 1,
           (Color){ (unsigned char)(152 - 62 * tt), (unsigned char)(152 - 62 * tt),
                    (unsigned char)(168 - 68 * tt), 255 });
    }
    // 左亮緣／右暗緣（2.5D 受光）
    px(x, y, 3, h, (Color){ 196, 196, 210, 255 });
    px(x + w - 3, y, 3, h, (Color){ 78, 78, 94, 255 });
    // 城垛（頂部）
    int cw = w / 5;
    for (int i = 0; i < 5; i += 2)
        px(x + i * cw, y - 6, cw, 7, (Color){ 142, 142, 160, 255 });
    // 暗門拱
    int dw = w / 3, dx = x + w / 2 - dw / 2;
    px(dx, y + h - 16, dw, 16, (Color){ 40, 36, 52, 255 });
    px(dx + 1, y + h - 15, dw - 2, 4, (Color){ 62, 56, 78, 255 });
    if (king)
        draw_crown_icon(x + w / 2.0f - 12, y - 30, 24,
                        (Color){ 255, 205, 80, 255 }, (Color){ 212, 70, 70, 255 });
}

static void draw_deck_select_overlay(void)
{
    Vector2 m = GetMousePosition();

    // --- 點擊鏡像：難度／場景按鈕（同幀輸入狀態仍有效，與 main.c 一致）---
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        for (int i = 0; i < AI_DIFF_COUNT; i++)
            if (CheckCollisionPointRec(m, ds_diff_rect_local(i))) { g_dsDiff = i; break; }
        for (int i = 0; i < ARENA_THEME_COUNT; i++)
            if (CheckCollisionPointRec(m, ds_arena_rect_local(i))) { g_dsArena = i; break; }
    }

    // --- 背景：皇室藍直向漸層（上亮下暗）---
    int bands = 36;
    for (int b = 0; b < bands; b++) {
        float tt = (float)b / (float)(bands - 1);
        px(0, b * (SCREEN_H / bands), SCREEN_W, SCREEN_H / bands + 1,
           (Color){ (unsigned char)(52 - 36 * tt), (unsigned char)(102 - 68 * tt),
                    (unsigned char)(210 - 114 * tt), 255 });
    }
    // 斜向菱形格紋（奇偶列錯開半格 → 菱形網）
    for (int row = 0; row * 44 <= SCREEN_H + 44; row++) {
        for (int col = 0; col * 44 <= SCREEN_W + 44; col++) {
            int cx = col * 44 + (row % 2 ? 22 : 0);
            int cy = row * 44;
            ds_diamond(cx, cy, 9, (Color){ 18, 42, 104, 110 });
            ds_diamond(cx, cy, 4, (Color){ 70, 120, 220, 60 });
        }
    }

    // --- 頂部橫幅（深藍＋金邊）---
    px(0, 0, SCREEN_W, 46, (Color){ 16, 36, 96, 255 });
    px(0, 44, SCREEN_W, 3, (Color){ 255, 205, 90, 255 });
    px(0, 47, SCREEN_W, 2, (Color){ 120, 80, 30, 255 });

    // DECK 頁籤（作用中：亮金浮起）
    ds_round_rect(16, 6, 104, 34, (Color){ 214, 150, 50, 255 });
    ds_round_rect(16, 6, 104, 30, (Color){ 255, 224, 130, 255 });
    ds_round_rect(18, 8, 100, 24, (Color){ 255, 240, 180, 255 });
    draw_text_outline("牌組", 16 + (104 - MeasureText("牌組", 18)) / 2, 12, 18,
                      (Color){ 90, 50, 10, 255 }, OUTLINE);

    // COLLECTION 頁籤（未作用：暗藍）
    ds_round_rect(128, 6, 148, 34, (Color){ 30, 58, 130, 255 });
    ds_round_rect(130, 8, 144, 26, (Color){ 40, 72, 156, 255 });
    draw_text_outline("收藏", 128 + (148 - MeasureText("收藏", 15)) / 2, 14, 15,
                      (Color){ 150, 180, 240, 255 }, OUTLINE);

    // 牌組編號按鈕 1–5（亮金圓角浮起；1 號作用中）
    for (int i = 0; i < 5; i++) {
        int bx = 1066 + i * 40, by = 6;
        bool act = (i == 0);
        ds_round_rect(bx, by, 34, 34, act ? (Color){ 190, 120, 30, 255 }
                                          : (Color){ 140, 95, 35, 255 });
        ds_round_rect(bx, by, 34, 30, act ? (Color){ 255, 224, 130, 255 }
                                          : (Color){ 224, 172, 70, 255 });
        ds_round_rect(bx + 2, by + 2, 30, 24, act ? (Color){ 255, 244, 190, 255 }
                                                  : (Color){ 244, 204, 120, 255 });
        char nb[2]; nb[0] = (char)('1' + i); nb[1] = 0;
        draw_text_outline(nb, bx + (34 - MeasureText(nb, 18)) / 2, by + 6, 18,
                          (Color){ 90, 50, 10, 255 }, OUTLINE);
    }

    // --- 標題區重繪（覆蓋 main.c 的棕色文字；同位置同字級完全遮蓋）---
    const char *title = "選擇你的牌組";
    draw_text_outline(title, (SCREEN_W - MeasureText(title, 44)) / 2, 52, 44,
                      (Color){ 255, 214, 92, 255 }, OUTLINE);
    const char *sub = TextFormat("從 %d 張卡牌中選 8 張 - 點擊切換", CARD_COUNT);
    draw_text_outline(sub, (SCREEN_W - MeasureText(sub, 18)) / 2, 114, 18,
                      (Color){ 168, 200, 255, 255 }, OUTLINE);
    int dsAch = 0;
    for (int i = 0; i < ACH_COUNT; i++) if (g_dsSave.ach[i]) dsAch++;
    const char *stats = TextFormat("生涯：%d 場戰鬥  %d勝 - %d負 - %d和  |  成就 %d/%d",
        g_dsSave.battles, g_dsSave.wins, g_dsSave.losses, g_dsSave.draws, dsAch, ACH_COUNT);
    draw_text_outline(stats, (SCREEN_W - MeasureText(stats, 14)) / 2, 146, 14,
                      (Color){ 235, 205, 150, 255 }, OUTLINE);

    // --- 卡牌網格重繪（與 main.c 同矩形；選取狀態讀鏡像 g_dsSelected）---
    for (int i = 0; i < CARD_COUNT; i++) {
        Rectangle r = ds_card_rect_local(i);
        const CardDef *def = card_get((CardType)i);
        render_draw_card(r.x, r.y, r.width, r.height,
                         (CardType)i, def ? def->elixir : 0,
                         true, g_dsSelected[i]);

        // 已選：右上角綠色打勾徽章（與 main.c 同位置）
        if (g_dsSelected[i]) {
            float bx = r.x + r.width - 16, by = r.y + 16;
            render_px_disc((int)bx, (int)by, 12, (Color){ 80, 180, 80, 255 });
            DrawLineEx((Vector2){ bx - 5, by }, (Vector2){ bx - 1, by + 5 }, 3, RAYWHITE);
            DrawLineEx((Vector2){ bx - 1, by + 5 }, (Vector2){ bx + 6, by - 5 }, 3, RAYWHITE);
        }
    }

    // --- 難度選擇列（Supercell 風：金／藍 3D 浮起按鈕；選取鏡像 g_dsDiff）---
    for (int i = 0; i < AI_DIFF_COUNT; i++) {
        Rectangle db = ds_diff_rect_local(i);
        bool sel = (i == g_dsDiff);
        bool hov = CheckCollisionPointRec(m, db);
        int bx = (int)db.x, by = (int)db.y, bw = (int)db.width, bh = (int)db.height;
        px(bx, by + bh, bw, 4, (Color){ 0, 0, 0, 90 });                    // 底部陰影座
        ds_round_rect(bx, by, bw, bh,
                      sel ? (Color){ 150, 95, 20, 255 } : (Color){ 20, 40, 96, 255 });
        ds_round_rect(bx + 1, by + 1, bw - 2, bh - 3,
                      sel ? (Color){ 255, 214, 92, 255 }
                          : hov ? (Color){ 72, 112, 204, 255 }
                                : (Color){ 44, 76, 156, 255 });
        DrawRectangleLinesEx(db, sel ? 2 : 1,
                             sel ? (Color){ 255, 240, 170, 255 }
                                 : (Color){ 96, 136, 224, 255 });
        const char *dn = ai_difficulty_name((AIDifficulty)i);
        draw_text_outline(dn, bx + (bw - MeasureText(dn, 18)) / 2, by + 6, 18,
                          sel ? (Color){ 70, 40, 5, 255 }
                              : (Color){ 190, 215, 255, 255 }, OUTLINE);
    }

    // --- 場景主題選擇列（同風格；選取鏡像 g_dsArena）---
    for (int i = 0; i < ARENA_THEME_COUNT; i++) {
        Rectangle ab = ds_arena_rect_local(i);
        bool sel = (i == g_dsArena);
        bool hov = CheckCollisionPointRec(m, ab);
        int bx = (int)ab.x, by = (int)ab.y, bw = (int)ab.width, bh = (int)ab.height;
        px(bx, by + bh, bw, 4, (Color){ 0, 0, 0, 90 });
        ds_round_rect(bx, by, bw, bh,
                      sel ? (Color){ 150, 95, 20, 255 } : (Color){ 20, 40, 96, 255 });
        ds_round_rect(bx + 1, by + 1, bw - 2, bh - 3,
                      sel ? (Color){ 255, 214, 92, 255 }
                          : hov ? (Color){ 72, 112, 204, 255 }
                                : (Color){ 44, 76, 156, 255 });
        DrawRectangleLinesEx(ab, sel ? 2 : 1,
                             sel ? (Color){ 255, 240, 170, 255 }
                                 : (Color){ 96, 136, 224, 255 });
        const char *an = arena_theme_name((ArenaTheme)i);
        draw_text_outline(an, bx + (bw - MeasureText(an, 15)) / 2, by + 8, 15,
                          sel ? (Color){ 70, 40, 5, 255 }
                              : (Color){ 190, 215, 255, 255 }, OUTLINE);
    }

    // --- 底部資訊帶（深藍橫帶＋金邊；覆蓋原 START 列下方空間）---
    px(0, 590, SCREEN_W, 3, (Color){ 255, 205, 90, 255 });
    px(0, 593, SCREEN_W, SCREEN_H - 593, (Color){ 14, 30, 80, 255 });
    px(0, 596, SCREEN_W, 2, (Color){ 8, 18, 50, 255 });

    // 國王塔／公主塔預覽底座（左側）
    ds_tower_preview(36, 624, 54, 62, true);
    ds_tower_preview(112, 636, 42, 50, false);

    // 平均聖水費用（已選卡牌；未選時顯示全部卡牌平均）
    int selN = 0;
    float elxSum = 0.0f, allSum = 0.0f;
    int allN = 0;
    for (int i = 0; i < CARD_COUNT; i++) {
        const CardDef *d = card_get((CardType)i);
        if (!d) continue;
        allSum += (float)d->elixir;
        allN++;
        if (g_dsSelected[i]) { selN++; elxSum += (float)d->elixir; }
    }
    float avgElx = selN > 0 ? elxSum / selN : (allN > 0 ? allSum / allN : 0.0f);
    ds_elixir_drop(202, 642, 11, (Color){ 214, 40, 150, 255 },
                   (Color){ 255, 140, 210, 255 });
    draw_text_outline("平均", 224, 604, 10, (Color){ 255, 205, 90, 255 }, OUTLINE);
    px(222, 618, 104, 40, (Color){ 10, 14, 36, 255 });
    DrawRectangleLinesEx((Rectangle){ 222, 618, 104, 40 }, 2, RAYWHITE);
    char elxTxt[8];
    snprintf(elxTxt, sizeof(elxTxt), "%.1f", avgElx);
    draw_text_outline(elxTxt, 222 + (104 - MeasureText(elxTxt, 20)) / 2, 626, 20,
                      WHITE, OUTLINE);

    // RANDOM 按鈕（原命中矩形；亮橘 3D 浮起）
    Rectangle rb = { (float)(SCREEN_W / 2 - 250), 600.0f, 210, 54 };
    bool rHover = CheckCollisionPointRec(m, rb);
    px((int)rb.x, (int)rb.y + 54, 210, 5, (Color){ 0, 0, 0, 100 });
    ds_round_rect((int)rb.x, (int)rb.y, 210, 54, (Color){ 150, 70, 20, 255 });
    ds_round_rect((int)rb.x + 1, (int)rb.y + 1, 208, 48,
                  rHover ? (Color){ 255, 180, 120, 255 } : (Color){ 250, 145, 85, 255 });
    ds_round_rect((int)rb.x + 3, (int)rb.y + 3, 204, 12, (Color){ 255, 200, 150, 255 });
    DrawRectangleLinesEx(rb, 3, (Color){ 255, 205, 90, 255 });
    const char *rt = "隨機";
    draw_text_outline(rt, (int)(rb.x + (rb.width - MeasureText(rt, 20)) / 2),
                      (int)rb.y + 14, 20, RAYWHITE, OUTLINE);

    // BATTLE 按鈕（原 START 命中矩形；滿 8 張亮綠、未滿灰顯）
    Rectangle sb = { (float)(SCREEN_W / 2 + 40), 600.0f, 210, 54 };
    bool ready = (selN == DECK_SIZE);
    bool sHover = ready && CheckCollisionPointRec(m, sb);
    px((int)sb.x, (int)sb.y + 54, 210, 5, (Color){ 0, 0, 0, 100 });
    ds_round_rect((int)sb.x, (int)sb.y, 210, 54,
                  ready ? (Color){ 30, 110, 40, 255 } : (Color){ 90, 85, 75, 255 });
    ds_round_rect((int)sb.x + 1, (int)sb.y + 1, 208, 48,
                  !ready ? (Color){ 150, 140, 125, 255 }
                         : sHover ? (Color){ 140, 225, 140, 255 }
                                  : (Color){ 95, 200, 95, 255 });
    if (ready)
        ds_round_rect((int)sb.x + 3, (int)sb.y + 3, 204, 12, (Color){ 190, 245, 190, 255 });
    DrawRectangleLinesEx(sb, 3,
                         ready ? (Color){ 255, 235, 140, 255 }
                               : (Color){ 140, 130, 110, 255 });
    const char *st = "開始戰鬥";
    draw_text_outline(st, (int)(sb.x + (sb.width - MeasureText(st, 22)) / 2),
                      (int)sb.y + 14, 22,
                      ready ? RAYWHITE : (Color){ 210, 205, 195, 255 }, OUTLINE);

    // 選取計數（覆蓋 main.c 原文字位置 920,612）
    const char *cnt = TextFormat("已選：%d / %d", selN, DECK_SIZE);
    int cw = MeasureText(cnt, 18);
    px(912, 604, cw + 16, 34, (Color){ 10, 14, 36, 255 });
    DrawRectangleLinesEx((Rectangle){ 912, 604, (float)cw + 16, 34 }, 2,
                         (Color){ 255, 205, 90, 255 });
    draw_text_outline(cnt, 920, 612, 18,
                      selN == DECK_SIZE ? (Color){ 140, 235, 140, 255 }
                                        : (Color){ 235, 205, 150, 255 }, OUTLINE);

    // 提示文字（覆蓋原 y=668 灰字）
    const char *hint = "選滿 8 張後按 ENTER 開始";
    draw_text_outline(hint, (SCREEN_W - MeasureText(hint, 14)) / 2, 668, 14,
                      (Color){ 168, 200, 255, 255 }, OUTLINE);
}
