// ============================================================
// lang.c — 語言模組實作（EN / ZH 中英切換）
//
// 設計：
//   - 語系狀態 g_lang；ZH 時使用 NotoSansTC 字型（assets/fonts/）。
//   - 卡牌名稱／敘述、難度、場景、UI 字串皆提供中英兩版。
//   - 字型以「所有中文字串出現過的字元」建立 glyph 清單（含 ASCII），
//     避免 LoadFontEx 載入整套字型（過慢、過大）。
//   - LoadFontEx 必須在 InitWindow() 之後呼叫（GL 內容需先初始化）。
// ============================================================
#include "lang.h"
#include "cards.h"
#include "save.h"
#include <string.h>
#include <stdlib.h>

// --- 語系狀態 ---
static Lang g_lang = LANG_EN;
static Font g_font = { 0 };
static bool g_fontLoaded = false;

#define FONT_PATH "assets/fonts/NotoSansCJKtc-Medium.otf"
#define FONT_PATH_FALLBACK "assets/fonts/NotoSansTC-VF.ttf"
#define FONT_BASE_SIZE 48   // glyph 點陣大小；繪製時可縮放

// ============================================================
// 中文字表
// ============================================================

// 18 張卡牌中文名稱（索引 = CardType）
static const char *CARD_NAMES_ZH[CARD_COUNT] = {
    [CARD_SKELETONS]    = "骷髏兵",
    [CARD_GOBLINS]      = "哥布林",
    [CARD_ZAP]          = "電擊",
    [CARD_KNIGHT]       = "騎士",
    [CARD_ARCHERS]      = "弓箭手",
    [CARD_CANNON]       = "加農砲",
    [CARD_ARROWS]       = "箭雨",
    [CARD_GOBLIN_BARREL]= "哥布林滾桶",
    [CARD_TESLA]        = "電塔",
    [CARD_MUSKETEER]    = "火槍手",
    [CARD_VALKYRIE]     = "女武神",
    [CARD_MINI_PEKKA]   = "迷你皮卡",
    [CARD_HOG_RIDER]    = "飛斧騎士",
    [CARD_FIREBALL]     = "火球",
    [CARD_BABY_DRAGON]  = "幼龍",
    [CARD_GIANT]        = "巨人",
    [CARD_BALLOON]      = "氣球",
    [CARD_ROCKET]       = "火箭",
};

// 18 張卡牌中文敘述（索引 = CardType）
static const char *CARD_DESCS_ZH[CARD_COUNT] = {
    [CARD_SKELETONS]    = "三隻便宜的骷髏兵，能圍攻任何目標，是牽制大型坦克的最佳選擇。",
    [CARD_GOBLINS]      = "四隻高速哥布林，手持致命匕首，傷害高但身板脆弱。",
    [CARD_ZAP]          = "瞬間電擊小範圍區域，傷害並眩暈所有目標 0.5 秒。",
    [CARD_KNIGHT]       = "堅實的近戰戰士，可靠又穩定的防守人選。",
    [CARD_ARCHERS]      = "兩名遠程射手，可同時攻擊地面與空中目標。",
    [CARD_CANNON]       = "固定防禦建築，發射砲彈攻擊地面部隊，會吸引敵方火力。",
    [CARD_ARROWS]       = "大範圍箭雨，消滅區域內的所有敵人，克制人海戰術。",
    [CARD_GOBLIN_BARREL]= "將三隻哥布林擲到戰場上的任意位置，從天而降的突襲！",
    [CARD_TESLA]        = "隱藏的防禦建築，可攻擊空中與地面目標，敵人靠近時才會現形。",
    [CARD_MUSKETEER]    = "遠程精準射手，可攻擊空中與地面目標。",
    [CARD_VALKYRIE]     = "強悍的戰士，揮舞巨斧旋轉攻擊周圍的所有敵人。",
    [CARD_MINI_PEKKA]   = "孤高的戰士，單發傷害極高，坦克與戰士都能一擊撕裂。",
    [CARD_HOG_RIDER]    = "跳過河流、只攻擊建築，快速而持續的壓制力量。",
    [CARD_FIREBALL]     = "巨大的火球爆炸中等範圍，對聚集的部隊造成重創。",
    [CARD_BABY_DRAGON]  = "會飛的龍，噴吐濺射火焰，可攻擊空中與地面目標。",
    [CARD_GIANT]        = "血量極厚的肉盾，只攻擊建築，擔任先鋒。",
    [CARD_BALLOON]      = "飛行的炸彈，只攻擊建築，死亡時爆裂造成範圍傷害。",
    [CARD_ROCKET]       = "遊戲中傷害最高的法術，緩慢、傷害巨大、可對空。",
};

// 難度（0=EASY 1=NORMAL 2=HARD）
static const char *DIFF_NAMES_ZH[3] = { "簡單", "普通", "困難" };
static const char *DIFF_NAMES_EN[3] = { "EASY", "NORMAL", "HARD" };

// 場景主題（0=Candy Meadow 1=Frosting Glacier）
static const char *ARENA_NAMES_ZH[2] = { "糖果草原", "糖霜冰川" };
static const char *ARENA_NAMES_EN[2] = { "Candy Meadow", "Frosting Glacier" };

// 10 個成就中文名稱／說明（索引 = ACH_DEFS 順序）
static const char *ACH_NAMES_ZH[ACH_COUNT] = {
    "首殺", "群眾寵兒", "攻城", "加時英雄", "卡牌收藏家",
    "老兵", "不敗", "皇冠收藏家", "法師", "完美",
};
static const char *ACH_DESCS_ZH[ACH_COUNT] = {
    "贏得第一場戰鬥。",
    "單場獲得 3 皇冠。",
    "摧毀一座國王塔。",
    "在加時賽中獲勝。",
    "總共打出 100 張卡牌。",
    "總共進行 10 場戰鬥。",
    "總共獲勝 5 場。",
    "總共獲得 50 皇冠。",
    "未失任何塔贏得戰鬥。",
    "以 3 皇冠且未失任何塔贏得戰鬥。",
};

// ============================================================
// 語系狀態 API
// ============================================================
void lang_init(void) { g_lang = LANG_EN; }

void lang_set(Lang l) { g_lang = l; }

Lang lang_get(void) { return g_lang; }

bool lang_is_zh(void) { return g_lang == LANG_ZH; }

const char *lang_code(void) { return g_lang == LANG_ZH ? "ZH" : "EN"; }

const char *lang_t(const char *en, const char *zh)
{
    return (g_lang == LANG_ZH && zh) ? zh : en;
}

// ============================================================
// 卡牌／難度／場景名稱在地化
// ============================================================
const char *lang_card_name(int cardId)
{
    if (cardId < 0 || cardId >= CARD_COUNT) return "";
    if (g_lang == LANG_ZH) return CARD_NAMES_ZH[cardId];
    const CardDef *def = card_get((CardType)cardId);
    return def ? def->name : "";
}

const char *lang_card_desc(int cardId)
{
    if (cardId < 0 || cardId >= CARD_COUNT) return "";
    if (g_lang == LANG_ZH) return CARD_DESCS_ZH[cardId];
    return card_desc((CardType)cardId);
}

const char *lang_difficulty_name(int diff)
{
    if (diff < 0 || diff > 2) return "?";
    return (g_lang == LANG_ZH) ? DIFF_NAMES_ZH[diff] : DIFF_NAMES_EN[diff];
}

const char *lang_arena_name(int arena)
{
    if (arena < 0 || arena > 1) return "?";
    return (g_lang == LANG_ZH) ? ARENA_NAMES_ZH[arena] : ARENA_NAMES_EN[arena];
}

const char *lang_achievement_name(int i)
{
    if (i < 0 || i >= ACH_COUNT) return "?";
    if (g_lang == LANG_ZH) return ACH_NAMES_ZH[i];
    return achievement_name(i);
}

const char *lang_achievement_desc(int i)
{
    if (i < 0 || i >= ACH_COUNT) return "?";
    if (g_lang == LANG_ZH) return ACH_DESCS_ZH[i];
    return achievement_desc(i);
}

// ============================================================
// 額外字串登記（UI 字串由呼叫端註冊，確保 glyph 全收錄）
// ============================================================
#define MAX_EXTRA_STRINGS 96
static const char *g_extra[MAX_EXTRA_STRINGS];
static int g_extraCount = 0;

void lang_collect_strings(const char **strings, int count)
{
    for (int i = 0; i < count && g_extraCount < MAX_EXTRA_STRINGS; i++)
        g_extra[g_extraCount++] = strings[i];
}

// ============================================================
// CJK 字型載入
// ============================================================

// UTF-8 解碼：指標走訪一個字元，回傳碼點；*len 回傳該字元佔幾bytes
static int utf8_decode(const char **p, int *len)
{
    const unsigned char *s = (const unsigned char *)(*p);
    unsigned char c = s[0];
    int n, cp;
    if (c < 0x80)      { n = 1; cp = c; }
    else if ((c >> 5) == 0x6) { n = 2; cp = c & 0x1F; }
    else if ((c >> 4) == 0xE) { n = 3; cp = c & 0x0F; }
    else if ((c >> 3) == 0x1E){ n = 4; cp = c & 0x07; }
    else { n = 1; cp = '?'; }   // 非法位元組：當 '?' 處理
    for (int i = 1; i < n; i++)
        cp = (cp << 6) | (s[i] & 0x3F);
    *len = n;
    (*p) += n;
    return cp;
}

// 收集所有字串出現過的唯一碼點（含 ASCII 32..127），0 結尾
static int *build_glyph_list(const char **strings, int strCount, int *outCount)
{
    // 上限：ASCII 96 + 字串內不重複 CJK（抓一個安全上限）
    int cap = 96 + 4096;
    int *list = (int *)malloc(cap * sizeof(int));
    if (!list) { *outCount = 0; return NULL; }
    int n = 0;

    // 1) ASCII 可印字 32..127（數字、英文、標點）
    for (int c = 32; c < 127; c++) list[n++] = c;

    // 2) 字串內碼点（去重）
    for (int s = 0; s < strCount; s++) {
        const char *p = strings[s];
        if (!p) continue;
        while (*p) {
            int len = 0;
            int cp = utf8_decode(&p, &len);
            if (cp < 128) continue;             // ASCII 已加入
            bool found = false;
            for (int i = 0; i < n; i++)
                if (list[i] == cp) { found = true; break; }
            if (!found && n < cap - 1) list[n++] = cp;
        }
    }
    list[n] = 0;   // 0 結尾（raylib 慣例）
    *outCount = n;
    return list;
}

bool lang_font_load(void)
{
    if (g_fontLoaded) return true;

    // 收集所有需要轉譯的字串：卡牌名稱＋敘述＋難度＋場景＋呼叫端登記的 UI 字串
    const char *all[MAX_EXTRA_STRINGS + CARD_COUNT * 2 + 5];
    int allCount = 0;
    for (int i = 0; i < CARD_COUNT; i++) {
        if (CARD_NAMES_ZH[i]) all[allCount++] = CARD_NAMES_ZH[i];
        if (CARD_DESCS_ZH[i]) all[allCount++] = CARD_DESCS_ZH[i];
    }
    for (int i = 0; i < 3; i++) all[allCount++] = DIFF_NAMES_ZH[i];
    for (int i = 0; i < 2; i++) all[allCount++] = ARENA_NAMES_ZH[i];
    for (int i = 0; i < ACH_COUNT; i++) {
        if (ACH_NAMES_ZH[i]) all[allCount++] = ACH_NAMES_ZH[i];
        if (ACH_DESCS_ZH[i]) all[allCount++] = ACH_DESCS_ZH[i];
    }
    for (int i = 0; i < g_extraCount && allCount < (int)(sizeof(all)/sizeof(all[0])); i++)
        all[allCount++] = g_extra[i];

    int glyphCount = 0;
    int *glyphs = build_glyph_list(all, allCount, &glyphCount);
    if (!glyphs) return false;

    g_font = LoadFontEx(FONT_PATH, FONT_BASE_SIZE, glyphs, glyphCount);
    if (g_font.texture.id == 0)   // 靜態字重檔載入失敗時退回可變字型
        g_font = LoadFontEx(FONT_PATH_FALLBACK, FONT_BASE_SIZE, glyphs, glyphCount);
    free(glyphs);

    if (g_font.texture.id == 0) {
        g_fontLoaded = false;
        return false;
    }
    g_fontLoaded = true;
    return true;
}

void lang_font_unload(void)
{
    if (g_fontLoaded) {
        UnloadFont(g_font);
        g_font = (Font){ 0 };
        g_fontLoaded = false;
    }
}

// ============================================================
// 繪製／量測工具：依語系自動選字型
// ============================================================
static bool use_cjk_font(void)
{
    return g_lang == LANG_ZH && g_fontLoaded;
}

void lang_draw_text(const char *text, int x, int y, int fontSize, Color tint)
{
    if (use_cjk_font()) {
        DrawTextEx(g_font, text, (Vector2){ (float)x, (float)y },
                   (float)fontSize, 1.0f, tint);
    } else {
        DrawText(text, x, y, fontSize, tint);
    }
}

void lang_draw_text_center(const char *text, int cx, int y, int fontSize, Color tint)
{
    int w = lang_measure_text(text, fontSize);
    lang_draw_text(text, cx - w / 2, y, fontSize, tint);
}

int lang_measure_text(const char *text, int fontSize)
{
    if (use_cjk_font()) {
        return (int)MeasureTextEx(g_font, text, (float)fontSize, 1.0f).x;
    }
    return MeasureText(text, fontSize);
}

// --- 強制 CJK 字型（EN 模式的「中文」按鈕字樣也要能畫） ---
bool lang_font_ready(void) { return g_fontLoaded; }

void lang_draw_text_force(const char *text, int x, int y, int fontSize, Color tint)
{
    if (g_fontLoaded) {
        DrawTextEx(g_font, text, (Vector2){ (float)x, (float)y },
                   (float)fontSize, 1.0f, tint);
    } else {
        DrawText(text, x, y, fontSize, tint);
    }
}

int lang_measure_text_force(const char *text, int fontSize)
{
    if (g_fontLoaded) {
        return (int)MeasureTextEx(g_font, text, (float)fontSize, 1.0f).x;
    }
    return MeasureText(text, fontSize);
}