// ============================================================
// save.c — 存檔／統計／成就實作（M8 系統模組）
//
// 檔案格式（純文字、可讀、向後相容）：
//   CANDYRV1：deckValid / deck[0..7] / difficulty / 統計 / ach[0..9]
//   CANDYRV2：＋arenaTheme（difficulty 之後）
//   CANDYRV3：＋lang（arenaTheme 之後）
// ============================================================
#include "save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define SAVE_MAGIC "CANDYRV3"
#define SAVE_MAGIC_V2 "CANDYRV2"
#define SAVE_MAGIC_V1 "CANDYRV1"

// --- 成就定義表 ---
typedef struct {
    const char *name;
    const char *desc;
} AchDef;

static const AchDef ACH_DEFS[ACH_COUNT] = {
    { "First Blood",      "Win your first battle." },
    { "Crowd Pleaser",    "Earn 3 crowns in a single battle." },
    { "Tower Siege",      "Destroy a King Tower." },
    { "Overtime Hero",    "Win a battle in overtime." },
    { "Card Collector",   "Play 100 cards in total." },
    { "Veteran",          "Fight 10 battles in total." },
    { "Undefeated",       "Win 5 battles in total." },
    { "Crown Hoarder",    "Earn 50 crowns in total." },
    { "Spell Caster",     "Win a battle without losing a tower." },
    { "Flawless",         "Win a battle with 3 crowns and no tower lost." },
};

// --- 目前存檔路徑 ---
static char g_savePath[512] = {0};

void save_set_path(const char *path)
{
    if (path && path[0]) {
        strncpy(g_savePath, path, sizeof(g_savePath) - 1);
        g_savePath[sizeof(g_savePath) - 1] = '\0';
    }
}

const char *save_get_path(void)
{
    // 延遲決定預設路徑：%APPDATA%/CandyRoyale/save.dat
    if (g_savePath[0] == '\0') {
#ifdef _WIN32
        const char *appdata = getenv("APPDATA");
        if (appdata) {
            snprintf(g_savePath, sizeof(g_savePath), "%s\\CandyRoyale\\save.dat", appdata);
        } else {
            strcpy(g_savePath, "save.dat");
        }
#else
        strcpy(g_savePath, "save.dat");
#endif
    }
    return g_savePath;
}

void save_default(SaveData *d)
{
    memset(d, 0, sizeof(*d));
    d->deckValid = false;
    d->difficulty = AI_DIFF_NORMAL;
    d->arenaTheme = 0;
}

// --- 讀檔 ---
bool save_load(SaveData *d)
{
    FILE *f = fopen(save_get_path(), "r");
    if (!f) return false;

    char magic[16] = {0};
    if (fscanf(f, "%15s", magic) != 1 ||
        (strcmp(magic, SAVE_MAGIC) != 0 &&
         strcmp(magic, SAVE_MAGIC_V2) != 0 &&
         strcmp(magic, SAVE_MAGIC_V1) != 0)) {
        fclose(f);
        return false;
    }
    bool hasTheme = (strcmp(magic, SAVE_MAGIC) == 0 ||
                     strcmp(magic, SAVE_MAGIC_V2) == 0);
    bool hasLang  = (strcmp(magic, SAVE_MAGIC) == 0);

    int dv;
    if (fscanf(f, "%d", &dv) != 1) { fclose(f); return false; }
    d->deckValid = (dv != 0);

    for (int i = 0; i < DECK_SIZE; i++) {
        int c;
        if (fscanf(f, "%d", &c) != 1) { fclose(f); return false; }
        d->deck[i] = (CardType)c;
    }

    int diff;
    if (fscanf(f, "%d", &diff) != 1) { fclose(f); return false; }
    d->difficulty = diff;

    // M5c：舊版存檔（CANDYRV1）沒有場景欄位 → 預設糖果草原
    if (hasTheme) {
        int theme;
        if (fscanf(f, "%d", &theme) != 1) { fclose(f); return false; }
        d->arenaTheme = theme;
    } else {
        d->arenaTheme = 0;
    }

    // CANDYRV3+：語系欄位；舊存檔預設英文
    if (hasLang) {
        int lang;
        if (fscanf(f, "%d", &lang) != 1) { fclose(f); return false; }
        d->lang = lang;
    } else {
        d->lang = 0;
    }

    if (fscanf(f, "%d %d %d %d %d %d %d %d",
               &d->battles, &d->wins, &d->losses, &d->draws,
               &d->crownsEarned, &d->cardsPlayed, &d->kingKills,
               &d->overtimeWins) != 8) {
        fclose(f);
        return false;
    }

    for (int i = 0; i < ACH_COUNT; i++) {
        int a;
        if (fscanf(f, "%d", &a) != 1) { fclose(f); return false; }
        d->ach[i] = (a != 0);
    }

    fclose(f);
    return true;
}

// --- 寫檔 ---
bool save_write(const SaveData *d)
{
    const char *path = save_get_path();

    // 確保目錄存在（%APPDATA%/CandyRoyale/）
#ifdef _WIN32
    {
        char dir[512];
        strncpy(dir, path, sizeof(dir) - 1);
        dir[sizeof(dir) - 1] = '\0';
        char *slash = strrchr(dir, '\\');
        if (slash) {
            *slash = '\0';
            CreateDirectoryA(dir, NULL);
        }
    }
#endif

    FILE *f = fopen(path, "w");
    if (!f) return false;

    fprintf(f, "%s\n", SAVE_MAGIC);
    fprintf(f, "%d\n", d->deckValid ? 1 : 0);
    for (int i = 0; i < DECK_SIZE; i++)
        fprintf(f, "%d\n", (int)d->deck[i]);
    fprintf(f, "%d\n", d->difficulty);
    fprintf(f, "%d\n", d->arenaTheme);
    fprintf(f, "%d\n", d->lang);
    fprintf(f, "%d %d %d %d %d %d %d %d\n",
            d->battles, d->wins, d->losses, d->draws,
            d->crownsEarned, d->cardsPlayed, d->kingKills,
            d->overtimeWins);
    for (int i = 0; i < ACH_COUNT; i++)
        fprintf(f, "%d\n", d->ach[i] ? 1 : 0);

    fclose(f);
    return true;
}

// --- 成就定義表 ---
int achievement_count(void) { return ACH_COUNT; }

const char *achievement_name(int i)
{
    if (i < 0 || i >= ACH_COUNT) return "?";
    return ACH_DEFS[i].name;
}

const char *achievement_desc(int i)
{
    if (i < 0 || i >= ACH_COUNT) return "?";
    return ACH_DEFS[i].desc;
}

// --- M8c：成就判定 ---
int achievements_check(SaveData *d, const BattleResult *r, int *newly, int newCap)
{
    bool cond[ACH_COUNT];
    cond[0] = d->wins >= 1;                                   // First Blood
    cond[1] = r->crownsThisBattle >= 3;                       // Crowd Pleaser
    cond[2] = r->kingTowerKilled;                             // Tower Siege
    cond[3] = r->overtimeWin;                                 // Overtime Hero
    cond[4] = d->cardsPlayed >= 100;                          // Card Collector
    cond[5] = d->battles >= 10;                               // Veteran
    cond[6] = d->wins >= 5;                                   // Undefeated
    cond[7] = d->crownsEarned >= 50;                          // Crown Hoarder
    cond[8] = r->win && r->lostNoTower;                       // Spell Caster
    cond[9] = r->win && r->crownsThisBattle >= 3 && r->lostNoTower;  // Flawless

    int n = 0;
    for (int i = 0; i < ACH_COUNT; i++) {
        if (cond[i] && !d->ach[i]) {
            d->ach[i] = true;
            if (newly && n < newCap) newly[n] = i;
            n++;
        }
    }
    return n;
}