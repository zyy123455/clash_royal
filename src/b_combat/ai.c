// ============================================================
// ai.c — 敵方 AI 實作（B 的模組）
//
// 行為模式：
//   1. 威脅偵測：玩家小兵逼近／入侵 AI 半場
//   2. 法術評估：玩家小兵群聚 → 施放；或一發秒塔／磨低血量塔
//   3. 小兵部署：
//      - 有威脅 → 防守部署（攔截／掩護塔）
//      - 無威脅 → 進攻推進：
//          · Sink：圣水充足且手上有坦克 → 後排（國王塔後）堆疊大推進
//          · 橋頭集結：輸出型小兵優先攻玩家公主塔較弱的那一路
//   4. 圣水管理：空閒時存聖水（>=5 才進攻），被壓制時即時防守
//
// 法術目標優先序：一發秒塔 > 小兵集群 > 磨低血量塔
//
// M7：三級難度（AiProfile 參數表）
//   Easy   —— 反應慢（首 3.0s、間隔 2.2~4.5s）、視野窄、法術門檻高、
//              存水才進攻（>=7）、35% 機率-random 失誤、圣水無加成
//   Normal —— 基準行為（原參數）
//   Hard   —— 反應快（首 1.0s、間隔 0.6~1.6s）、視野廣、法術積極、
//              進攻門檻低（>=4）、敵方圣水回復 +15%
// ============================================================
#include "ai.h"
#include "arena.h"
#include "units.h"
#include "towers.h"
#include <math.h>

// --- M7：難度參數表 ---
typedef struct {
    float firstDelay;            // 首次決策延遲（秒）
    float thinkMin, thinkMax;    // 決策間隔範圍（秒）
    float threatRangeTiles;      // 威脅偵測範圍（格）
    float spellHpFb, spellHpArr; // 火球／箭雨施放門檻（範圍內總血量）
    float offenseElixir;         // 進攻所需最低圣水
    float sinkElixir;            // Sink（後排坦克）所需最低圣水（>= offenseElixir）
    float elixirMult;            // 敵方圣水回復倍率
    float mistakeChance;         // 每次決策「Random 失誤」機率
} AiProfile;

static const AiProfile AI_PROFILES[AI_DIFF_COUNT] = {
    //              first  thinkMin thinkMax threat  FB     ARR    offEl sinkEl elix  mistake
    /* EASY   */ { 3.0f,  2.2f,    4.5f,    4.0f,  700.0f, 350.0f, 7.0f, 9.0f,  1.00f, 0.35f },
    /* NORMAL */ { 2.0f,  1.2f,    2.8f,    6.0f,  400.0f, 200.0f, 5.0f, 8.0f,  1.00f, 0.00f },
    /* HARD   */ { 1.0f,  0.6f,    1.6f,    8.0f,  250.0f, 120.0f, 4.0f, 7.0f,  1.15f, 0.00f },
};

// --- AI 狀態 ---
static float thinkTimer = AI_PROFILES[AI_DIFF_NORMAL].firstDelay;
static unsigned int rng = 24680u;
static AIDifficulty difficulty = AI_DIFF_NORMAL;

static const AiProfile *profile(void)
{
    return &AI_PROFILES[difficulty];
}

static float rnd01(void)
{
    rng = rng * 1103515245u + 12345u;
    return (float)((rng >> 16) & 0x7FFFu) / 32767.0f;
}

static float rnd_range(float a, float b)
{
    return a + (b - a) * rnd01();
}

void ai_init(void)
{
    thinkTimer = profile()->firstDelay;
    rng = 24680u;
}

// --- M7：難度 API ---

void ai_set_difficulty(AIDifficulty d)
{
    if (d < 0 || d >= AI_DIFF_COUNT) d = AI_DIFF_NORMAL;
    difficulty = d;
    thinkTimer = AI_PROFILES[d].firstDelay;   // 重設倒計時，新難度立即生效
}

AIDifficulty ai_get_difficulty(void)
{
    return difficulty;
}

float ai_elixir_mult(void)
{
    return profile()->elixirMult;
}

const char *ai_difficulty_name(AIDifficulty d)
{
    if (d < 0 || d >= AI_DIFF_COUNT) return "普通";
    static const char *names[AI_DIFF_COUNT] = { "簡單", "普通", "困難" };
    return names[d];
}

// --- 小工具 ---

static float dist2(float ax, float ay, float bx, float by)
{
    float dx = ax - bx, dy = ay - by;
    return dx * dx + dy * dy;
}

// 最近的存活 AI 塔（side 1）；回傳索引並輸出中心座標，無塔回傳 -1
static int nearest_ai_tower(const GameState *g, float x, float y, float *tx, float *ty)
{
    int best = -1;
    float bestD2 = 1e30f;
    for (int i = 0; i < TOWERS_PER_SIDE; i++) {
        if (g->enemy.tower[i].destroyed) continue;
        float cx, cy;
        arena_tower_center(1, i, &cx, &cy);
        float d2 = dist2(x, y, cx, cy);
        if (d2 < bestD2) {
            bestD2 = d2; best = i;
            if (tx) *tx = cx;
            if (ty) *ty = cy;
        }
    }
    return best;
}

// 找最危險的玩家小兵（距離 AI 塔最近／已入侵半場）。
// 回傳索引；無威脅回傳 -1。輸出該小兵座標。
static int find_threat(const GameState *g, float *threatX, float *threatY)
{
    int best = -1;
    float bestScore = 1e30f;

    // 預先算好 3 座 AI 塔座標，避免每隻小兵都重算一次
    float tcx[TOWERS_PER_SIDE], tcy[TOWERS_PER_SIDE];
    bool talive[TOWERS_PER_SIDE];
    bool anyTower = false;
    for (int t = 0; t < TOWERS_PER_SIDE; t++) {
        talive[t] = !g->enemy.tower[t].destroyed;
        if (talive[t]) {
            arena_tower_center(1, t, &tcx[t], &tcy[t]);
            anyTower = true;
        }
    }
    if (!anyTower) return -1;   // AI 無塔（遊戲已結束）

    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *u = &g->units[i];
        if (!u->alive || u->team != TEAM_PLAYER) continue;

        // 最近的存活 AI 塔（距離平方最小；同距取先者，與原行為一致）
        int tower = -1;
        float bestD2 = 1e30f;
        for (int t = 0; t < TOWERS_PER_SIDE; t++) {
            if (!talive[t]) continue;
            float d2 = dist2(u->x, u->y, tcx[t], tcy[t]);
            if (d2 < bestD2) { bestD2 = d2; tower = t; }
        }
        if (tower < 0) continue;
        float d = sqrtf(bestD2);

        // 威脅條件：已過河（入侵 AI 半場）或距塔足夠近
        bool onAiHalf = (u->y < RIVER_Y + RIVER_H);
        bool nearTower = (d < profile()->threatRangeTiles * TILE_PX);
        if (!onAiHalf && !nearTower) continue;

        // 危險分數：距離塔（越小越危險）；已過河加分
        float score = d;
        if (onAiHalf) score -= 2.0f * TILE_PX;

        if (score < bestScore) {
            bestScore = score;
            best = i;
            if (threatX) *threatX = u->x;
            if (threatY) *threatY = u->y;
        }
    }
    return best;
}

// --- 法術評估 ---

// 塔「低血量」門檻：血量低於最大 HP 的此比例 → 視為可磨血（chip）目標。
// 只在無集群、也無法一發秒塔時才對塔施放，避免浪費法術。
#define AI_LOW_TOWER_FRAC 0.45f

// 候選小兵（try_spells 用）：只收集一次玩家存活小兵，
// 避免每張法術卡都重掃全池並重複過濾。
typedef struct {
    float x, y, hp;
    bool flying;
} SpellCand;

// 嘗試施放法術：評估每張付得起的法術，找最佳目標。
// 目標優先序：一發秒塔 > 小兵集群 > 磨低血量塔。
// 回傳 true 表示已施放（每個決策週期最多一張法術）。
static bool try_spells(GameState *g)
{
    // 一次收集玩家存活小兵（集群評估用）；場上無小兵時仍可評估塔目標
    SpellCand cand[MAX_UNITS];
    int nCand = 0;
    for (int i = 0; i < MAX_UNITS; i++) {
        const Unit *u = &g->units[i];
        if (!u->alive || u->team != TEAM_PLAYER) continue;
        cand[nCand].x = u->x;
        cand[nCand].y = u->y;
        cand[nCand].hp = u->hp;
        cand[nCand].flying = u->flying;
        nCand++;
    }

    for (int slot = 0; slot < HAND_SIZE; slot++) {
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        if (!def || def->category != CARD_SPELL) continue;
        if (def->spawnCard != CARD_COUNT) continue;   // 生成型法術（哥布林滾桶）不做傷害評估
        if (g->enemyElixir < (float)def->elixir) continue;

        float radius = def->spellRadius * TILE_PX;
        bool groundOnly = !def->spellAffectsAir;
        float r2 = radius * radius;
        float threshold = (card == CARD_FIREBALL) ? profile()->spellHpFb
                                                  : profile()->spellHpArr;
        int minCount   = (card == CARD_FIREBALL) ? 2 : 3;

        // --- 塔目標評估 ---
        // 對塔傷害（spellDamageTower；0 = 與 spellDamage 相同）
        int towerDmg = (def->spellDamageTower > 0) ? def->spellDamageTower
                                                   : def->spellDamage;
        int finishTower = -1;          // 可一發摧毀的塔（國王塔優先＝直接勝利）
        int chipTower = -1;            // 低血量、值得磨血的塔
        float chipBestHp = 1e30f;
        for (int i = 0; i < TOWERS_PER_SIDE; i++) {
            if (g->player.tower[i].destroyed) continue;
            float thp = g->player.tower[i].hp;
            if (thp <= (float)towerDmg) {
                // 可秒：國王塔優先（直接勝利），否則取第一座公主塔
                if (finishTower < 0 || i == TOWER_KING) finishTower = i;
            } else if (thp <= g->player.tower[i].maxHp * AI_LOW_TOWER_FRAC
                    && thp < chipBestHp) {
                chipBestHp = thp;
                chipTower = i;
            }
        }

        // --- 集群評估（僅當場上有玩家小兵）---
        // 以每個玩家小兵為集群中心，找覆蓋最多／血量最高的位置
        float bestX = 0, bestY = 0, bestHp = 0;
        int bestCount = 0;
        bool clusterWorth = false;
        if (nCand > 0) {
            for (int i = 0; i < nCand; i++) {
                if (groundOnly && cand[i].flying) continue;

                // 統計以 cand[i] 為中心、半徑 radius 內的可打目標數量與總血量
                // （groundOnly：火球不能打飛行 → 只算地面）
                int count = 0; float hp = 0.0f;
                for (int j = 0; j < nCand; j++) {
                    if (groundOnly && cand[j].flying) continue;
                    if (dist2(cand[i].x, cand[i].y, cand[j].x, cand[j].y) <= r2) {
                        count++;
                        hp += cand[j].hp;
                    }
                }
                if (count > bestCount || (count == bestCount && hp > bestHp)) {
                    bestCount = count;
                    bestHp = hp;
                    bestX = cand[i].x;
                    bestY = cand[i].y;
                }
            }
            // 施放條件：群聚量達標，或單一高血量目標（值得法術傷害）
            clusterWorth = (bestCount >= minCount && bestHp >= threshold)
                        || bestHp >= threshold * 2.0f;
        }

        // --- 決策優先序：秒塔 > 集群 > 磨低血塔 ---
        if (finishTower >= 0) {
            float tx, ty;
            arena_tower_center(0, finishTower, &tx, &ty);
            if (game_play_card_side(g, 1, slot, tx, ty)) return true;
            continue;
        }
        if (clusterWorth) {
            // 輕微隨機偏移，讓落點更自然
            float px = bestX + rnd_range(-0.3f, 0.3f) * TILE_PX;
            float py = bestY + rnd_range(-0.3f, 0.3f) * TILE_PX;
            if (game_play_card_side(g, 1, slot, px, py)) return true;
            continue;
        }
        if (chipTower >= 0) {
            float tx, ty;
            arena_tower_center(0, chipTower, &tx, &ty);
            if (game_play_card_side(g, 1, slot, tx, ty)) return true;
            continue;
        }
    }
    return false;
}

// --- 小兵部署 ---

// 防守選牌：有飛行威脅 → 只能選對空卡；地面威脅 → 依威脅血量挑坦克或 DPS。
static int pick_defense_card(const GameState *g, const Unit *threat)
{
    int bestSlot = -1;
    float bestScore = -1.0f;
    bool flyingThreat = threat->flying;

    for (int slot = 0; slot < HAND_SIZE; slot++) {
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        // 防守：小兵＋建築皆可（加農砲/電塔可固定防守點）
        if (!def || (def->category != CARD_TROOP && def->category != CARD_BUILDING)) continue;
        if (g->enemyElixir < (float)def->elixir) continue;

        float score;
        if (flyingThreat) {
            if (!def->targetsAir) continue;             // 打不到飛行 → 跳過
            score = 100.0f + (float)def->damage * def->count;
        } else {
            // 地面：HP＋輸出；威脅很厚 → 額外偏坦
            score = (float)def->hp + (float)def->damage * def->count * 0.5f;
            if (threat->hp > 1000.0f) score += (float)def->hp * 0.5f;
        }
        if (score > bestScore) { bestScore = score; bestSlot = slot; }
    }
    return bestSlot;
}

// 進攻選牌：偏好巨人（坦克推進），其餘隨機加權，避免每張都打同一張。
static int pick_offense_card(const GameState *g)
{
    int bestSlot = -1;
    float bestScore = -1.0f;

    for (int slot = 0; slot < HAND_SIZE; slot++) {
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        if (!def || def->category != CARD_TROOP) continue;
        if (g->enemyElixir < (float)def->elixir) continue;

        float score = (float)def->hp * 0.3f + (float)def->damage * def->count;
        if (card == CARD_GIANT) score += 50.0f;         // 坦克推進加成
        score *= rnd_range(0.8f, 1.2f);                 // 隨機性
        if (score > bestScore) { bestScore = score; bestSlot = slot; }
    }
    return bestSlot;
}

// Sink 選牌：挑「坦克」級小兵（高血量、能頂塔推進）。
// 只認 hp >= 1300 的小兵；直取建築者（buildingsOnly）優先。無合格牌回傳 -1。
static int pick_sink_card(const GameState *g)
{
    int bestSlot = -1;
    float bestScore = -1.0f;

    for (int slot = 0; slot < HAND_SIZE; slot++) {
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        if (!def || def->category != CARD_TROOP) continue;
        if (g->enemyElixir < (float)def->elixir) continue;
        if (def->hp < 1300) continue;                   // 非坦克（骷髏／哥布林…）跳過

        float score = (float)def->hp;
        if (def->buildingsOnly) score += 1000.0f;       // 巨人／飛斧…直取建築，優先
        if (score > bestScore) { bestScore = score; bestSlot = slot; }
    }
    return bestSlot;
}

// 嘗試部署小兵：有威脅 → 防守；無威脅 → 進攻。回傳 true 表示已部署。
static bool try_troops(GameState *g)
{
    float deployX, deployY;
    int bestSlot = -1;

    float tx = 0, ty = 0;
    int threat = find_threat(g, &tx, &ty);

    if (threat >= 0) {
        // --- 防守：攔截在「威脅→最近 AI 塔」之間 ---
        const Unit *tu = &g->units[threat];
        float towerX, towerY;
        nearest_ai_tower(g, tu->x, tu->y, &towerX, &towerY);

        if (tu->y > RIVER_Y + RIVER_H) {
            // 威脅還在玩家半場 → 部署在塔前（塔與河之間）預備抵禦
            deployX = towerX;
            deployY = towerY + 2.5f * TILE_PX;
        } else {
            // 威脅已入侵 → 攔截點：威脅往塔方向 35% 處
            deployX = tu->x + (towerX - tu->x) * 0.35f;
            deployY = tu->y + (towerY - tu->y) * 0.35f;
        }
        bestSlot = pick_defense_card(g, tu);
    } else {
        // --- 進攻：無威脅 ---
        if (g->enemyElixir < profile()->offenseElixir) return false;   // 存聖水

        // 較弱一路（供橋頭推進用）
        float lhp = g->player.tower[TOWER_PRINCESS_L].destroyed ? 0.0f
                                                          : g->player.tower[TOWER_PRINCESS_L].hp;
        float rhp = g->player.tower[TOWER_PRINCESS_R].destroyed ? 0.0f
                                                          : g->player.tower[TOWER_PRINCESS_R].hp;
        bool useLeft = (lhp <= rhp);   // 較弱一路（相同優先左）

        // Sink 策略：圣水充足且手上有坦克 → 後排（國王塔後）部署坦克，緩慢堆疊大推進
        int sinkSlot = -1;
        if (g->enemyElixir >= profile()->sinkElixir)
            sinkSlot = pick_sink_card(g);

        if (sinkSlot >= 0) {
            float kx, ky;
            arena_tower_center(1, TOWER_KING, &kx, &ky);
            deployX = kx;                                            // 與國王塔同軸
            deployY = ky - TOWER_H / 2.0f - UNIT_RADIUS - 2.0f;      // 國王塔上方（AI 底線）
            bestSlot = sinkSlot;
        } else {
            // 橋頭推進：輸出型小兵，優先攻玩家公主塔較弱的那一路
            float bridgeX = useLeft ? (BRIDGE_L_X + BRIDGE_W * 0.5f)
                                    : (BRIDGE_R_X + BRIDGE_W * 0.5f);
            deployX = bridgeX;
            deployY = RIVER_Y - 2.0f * TILE_PX;   // 橋頭（AI 半場，河上方 2 格）

            // 擴大部署區：該路玩家公主塔已拆 → 可越河 deeper 部署
            bool expanded = useLeft ? g->player.tower[TOWER_PRINCESS_L].destroyed
                                    : g->player.tower[TOWER_PRINCESS_R].destroyed;
            if (expanded) {
                deployY = RIVER_Y + RIVER_H + 2.0f * TILE_PX;   // 玩家半場、河下方 2 格
            }
            bestSlot = pick_offense_card(g);
        }
    }

    if (bestSlot < 0) return false;

    // 驗證部署位置（AI 半場／擴大區）；非法則夾回 AI 半場再試
    if (!game_can_deploy_side(g, 1, deployX, deployY)) {
        deployY = fminf(deployY, DEPLOY_ENEMY_MAX_Y - UNIT_RADIUS);
        deployY = fmaxf(deployY, ARENA_Y + UNIT_RADIUS);
        if (!game_can_deploy_side(g, 1, deployX, deployY)) return false;
    }

    return game_play_card_side(g, 1, bestSlot, deployX, deployY);
}

// 進攻生成法術：無可打的小兵時，把哥布林滾桶丟向玩家最弱的塔。
// 回傳 true 表示已施放。
static bool try_offense_barrel(GameState *g)
{
    if (g->enemyElixir < profile()->offenseElixir) return false;   // 與進攻一致：存聖水

    // 找玩家最弱的存活塔（公主塔優先：血量最低者）
    int best = -1;
    float bestHp = 1e30f;
    for (int i = 0; i < TOWERS_PER_SIDE; i++) {
        if (g->player.tower[i].destroyed) continue;
        if (g->player.tower[i].hp < bestHp) {
            bestHp = g->player.tower[i].hp;
            best = i;
        }
    }
    if (best < 0) return false;

    float tx, ty;
    arena_tower_center(0, best, &tx, &ty);

    for (int slot = 0; slot < HAND_SIZE; slot++) {
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        if (!def || def->category != CARD_SPELL) continue;
        if (def->spawnCard == CARD_COUNT) continue;   // 只認生成型法術（哥布林滾桶）
        if (g->enemyElixir < (float)def->elixir) continue;
        if (game_play_card_side(g, 1, slot, tx, ty)) return true;
    }
    return false;
}

// --- 主決策迴圈 ---

// M7：Easy 失誤——以一定機率「 randomly」打出一張付得起的牌（位置也隨機），
// 代表分心／判斷失誤。Normal／Hard 機率為 0，不受影響。
static bool try_mistake(GameState *g)
{
    const AiProfile *p = profile();
    if (p->mistakeChance <= 0.0f) return false;
    if (rnd01() >= p->mistakeChance) return false;

    // 隨機順序掃描手牌，挑第一張付得起的
    int order[HAND_SIZE];
    for (int i = 0; i < HAND_SIZE; i++) order[i] = i;
    for (int i = HAND_SIZE - 1; i > 0; i--) {          // Fisher-Yates
        int j = (int)(rnd01() * (float)(i + 1));
        if (j > i) j = i;
        int t = order[i]; order[i] = order[j]; order[j] = t;
    }

    for (int k = 0; k < HAND_SIZE; k++) {
        int slot = order[k];
        CardType card = deck_get(&g->enemyDeck, slot);
        const CardDef *def = card_get(card);
        if (!def || g->enemyElixir < (float)def->elixir) continue;

        // 隨機落點：法術全場；小兵限 AI 半場
        float px = rnd_range(ARENA_X + 24.0f, ARENA_X + ARENA_W - 24.0f);
        float py = (def->category == CARD_SPELL)
                 ? rnd_range(ARENA_Y + 24.0f, ARENA_Y + ARENA_H - 24.0f)
                 : rnd_range(ARENA_Y + 24.0f, DEPLOY_ENEMY_MAX_Y - 12.0f);

        if (game_play_card_side(g, 1, slot, px, py)) return true;
    }
    return false;
}

void ai_update(GameState *g, float dt)
{
    if (!g || g->phase != PHASE_PLAYING) return;

    thinkTimer -= dt;
    if (thinkTimer > 0.0f) return;

    // 重設倒計時（隨機間隔，避免節奏死板；範圍依難度）
    const AiProfile *p = profile();
    thinkTimer = rnd_range(p->thinkMin, p->thinkMax);

    // 決策順序：Easy 失誤（分心）→ 法術 → 小兵 → 進攻生成法術
    if (try_mistake(g)) return;
    if (try_spells(g)) return;
    if (try_troops(g)) return;
    try_offense_barrel(g);
}
