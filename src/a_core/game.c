// ============================================================
// game.c — 遊戲核心邏輯實作
// ============================================================
#include "game.h"
#include "arena.h"
#include "ai.h"
#include "audio.h"

#define MATCH_TIME      180.0f   // 全場 3 分鐘
#define OVERTIME_TIME   120.0f   // 加時賽 2 分鐘（第4、5分鐘）
#define ELIXIR_BASE_RATE 0.7f    // 1x 倍率：每秒 +0.7（約 1.4 秒 +1）

void game_init_with_deck(GameState *g, const CardType *playerDeck)
{
    g->elixir = 5.0f;            // 開場 5 滴圣水
    g->enemyElixir = 5.0f;       // 敵方開場同樣 5 滴
    g->elixirMultiplier = 1.0f;
    g->timeLeft = MATCH_TIME;
    g->overtime = false;
    g->phase = PHASE_PLAYING;
    g->winnerSide = -1;
    g->endReason = END_NONE;
    g->lastEnemyCard = CARD_COUNT;
    g->lastEnemyTimer = 0.0f;
    g->playerCardsPlayed = 0;   // M8b：統計計數清零

    // M5a：玩家牌組可自選（NULL = 預設 8 張）；敵方牌組隨機
    if (playerDeck != NULL)
        deck_init_custom(&g->playerDeck, playerDeck);
    else
        deck_init(&g->playerDeck);
    deck_init_random(&g->enemyDeck);

    tower_side_init(&g->player, PRINCESS_TOWER_HP, KING_TOWER_HP);
    tower_side_init(&g->enemy,  PRINCESS_TOWER_HP, KING_TOWER_HP);

    units_init(g->units);
    ai_init();

    // M6c：清空 FX 事件池
    for (int i = 0; i < FX_MAX; i++) g->fx[i].active = false;
}

void game_init(GameState *g)
{
    game_init_with_deck(g, NULL);
}

void game_update(GameState *g, float dt)
{
    if (g->phase != PHASE_PLAYING) return;

    // --- 敵方出牌特效倒計時 ---
    if (g->lastEnemyTimer > 0.0f) g->lastEnemyTimer -= dt;

    // --- M6c：攻擊 FX 老化 ---
    for (int i = 0; i < FX_MAX; i++) {
        FxEvent *f = &g->fx[i];
        if (!f->active) continue;
        f->t += dt;
        if (f->t >= f->life) f->active = false;
    }

    // --- 計時 ---
    g->timeLeft -= dt;
    if (g->timeLeft <= 0.0f) {
        g->timeLeft = 0.0f;

        // 平手且還沒加時 → 進入加時 2 分鐘（第4、5分鐘）
        if (!g->overtime && g->player.crowns == g->enemy.crowns) {
            g->overtime = true;
            g->timeLeft = OVERTIME_TIME;
            return;
        }

        // 時間到（或加時結束）：皇冠多者勝
        if (g->player.crowns > g->enemy.crowns) {
            g->phase = PHASE_WIN;  g->winnerSide = 0;
            g->endReason = END_CROWNS;
            audio_play_sfx(SFX_WIN);  // M4b: 勝利音效
        } else if (g->enemy.crowns > g->player.crowns) {
            g->phase = PHASE_LOSE; g->winnerSide = 1;
            g->endReason = END_CROWNS;
            audio_play_sfx(SFX_LOSE);  // M4b: 失敗音效
        } else {
            // 皇冠平手 → 比雙方剩餘塔血量（加時賽平手判定；
            // 正規時間平手會進入加時，故走到這裡＝加時結束）
            float pHP = 0.0f, eHP = 0.0f;
            for (int i = 0; i < TOWERS_PER_SIDE; i++) {
                pHP += g->player.tower[i].hp;
                eHP += g->enemy.tower[i].hp;
            }
            if (pHP > eHP) {
                g->phase = PHASE_WIN;  g->winnerSide = 0;
                g->endReason = END_CROWNS;
                audio_play_sfx(SFX_WIN);
            } else if (eHP > pHP) {
                g->phase = PHASE_LOSE; g->winnerSide = 1;
                g->endReason = END_CROWNS;
                audio_play_sfx(SFX_LOSE);
            } else {
                g->phase = PHASE_DRAW; g->winnerSide = -1;
                g->endReason = END_DRAW;
            }
        }
        return;
    }

    // --- 圣水倍率（依階段＋剩餘時間）---
    //   對戰：第1、2分鐘 = 1x；第3分鐘（最後60秒）= 2x
    //   加時：第4分鐘（前60秒）= 2x；第5分鐘（後60秒）= 3x
    float mult;
    if (!g->overtime) {
        mult = (g->timeLeft <= 60.0f) ? 2.0f : 1.0f;
    } else {
        mult = (g->timeLeft <= 60.0f) ? 3.0f : 2.0f;
    }
    g->elixirMultiplier = mult;

    // --- 圣水回復（雙方各自回復；M7：敵方另乘難度倍率，Easy/Normal=1.0、Hard=1.15）---
    g->elixir += ELIXIR_BASE_RATE * mult * dt;
    if (g->elixir > ELIXIR_MAX) g->elixir = ELIXIR_MAX;
    g->enemyElixir += ELIXIR_BASE_RATE * mult * ai_elixir_mult() * dt;
    if (g->enemyElixir > ELIXIR_MAX) g->enemyElixir = ELIXIR_MAX;

    // --- 小兵更新（移動、索敵、攻擊、塔反擊、勝負檢查）---
    units_update(g->units, g, dt);

    // --- 敵方 AI（索敵、決策、出牌）---
    ai_update(g, dt);
}

// M6c：推入攻擊 FX 事件（找空位；已滿則覆寫剩餘時間最短的）
void fx_push(GameState *g, FxKind kind, int team,
             float x0, float y0, float x1, float y1, float life)
{
    FxEvent *slot = NULL;
    for (int i = 0; i < FX_MAX; i++) {
        if (!g->fx[i].active) { slot = &g->fx[i]; break; }
    }
    if (slot == NULL) {   // 全滿 → 挑剩餘時間最短的覆寫
        float bestRemain = -1.0f;
        for (int i = 0; i < FX_MAX; i++) {
            float remain = g->fx[i].life - g->fx[i].t;
            if (bestRemain < 0.0f || remain < bestRemain) {
                bestRemain = remain;
                slot = &g->fx[i];
            }
        }
    }
    slot->active = true;
    slot->kind   = kind;
    slot->team   = team;
    slot->x0 = x0; slot->y0 = y0;
    slot->x1 = x1; slot->y1 = y1;
    slot->t  = 0.0f;
    slot->life = life;
}

bool game_play_card(GameState *g, int handSlot, float x, float y)
{
    return game_play_card_side(g, 0, handSlot, x, y);
}

bool game_play_card_side(GameState *g, int side, int handSlot, float x, float y)
{
    if (g->phase != PHASE_PLAYING) return false;
    if (side != 0 && side != 1) return false;

    Deck       *deck  = (side == 0) ? &g->playerDeck : &g->enemyDeck;
    float      *elix  = (side == 0) ? &g->elixir     : &g->enemyElixir;
    TowerSide  *mine  = (side == 0) ? &g->player     : &g->enemy;
    TowerSide  *foe   = (side == 0) ? &g->enemy      : &g->player;
    UnitTeam    team  = (side == 0) ? TEAM_PLAYER    : TEAM_ENEMY;

    CardType card = deck_get(deck, handSlot);
    if (card == CARD_COUNT) return false;

    const CardDef *def = card_get(card);
    if (def == NULL) return false;

    // 圣水不足
    if (*elix < def->elixir) return false;

    // 部署位置：
    //   法術 → 可丟全場任何地方（皇室戰爭規則）
    //   小兵 → 只能放自己半場（摧毀對側公主塔後可擴大）
    if (def->category == CARD_SPELL) {
        if (!arena_in_bounds(x, y)) return false;
    } else {
        if (!game_can_deploy_side(g, side, x, y)) return false;
    }

    // 扣圣水、循環補牌
    *elix -= def->elixir;
    deck_play(deck, handSlot);

    // M8b：統計玩家出牌數
    if (side == 0) g->playerCardsPlayed++;

    if (def->category == CARD_SPELL) {
        // --- 法術：對範圍內的「對側塔」＋「對側小兵」造成傷害 ---
        float radius = def->spellRadius * TILE_PX;
        float r2 = radius * radius;

        // 塔傷害（spellDamageTower；0 = 與 spellDamage 相同）
        int towerDmg = (def->spellDamageTower > 0) ? def->spellDamageTower
                                                   : def->spellDamage;

        // 塔
        for (int i = 0; i < TOWERS_PER_SIDE; i++) {
            float tx, ty;
            arena_tower_center(1 - side, i, &tx, &ty);   // 對側的塔
            float dx = x - tx, dy = y - ty;
            if (dx * dx + dy * dy <= r2) {
                tower_apply_damage(foe, i, (float)towerDmg, mine);
            }
        }

        // 小兵（對側、範圍內；遵守對空限制）
        for (int i = 0; i < MAX_UNITS; i++) {
            Unit *u = &g->units[i];
            if (!u->alive) continue;
            if (u->team == team) continue;                    // 不打自己側
            if (u->flying && !def->spellAffectsAir) continue; // 對空限制
            float dx = x - u->x, dy = y - u->y;
            if (dx * dx + dy * dy <= r2) {
                u->hp -= (float)def->spellDamage;
                if (u->hp <= 0.0f) {
                    units_kill(u, g->units, g);   // 氣球死亡爆裂可連鎖
                } else if (def->stunDuration > 0.0f) {
                    u->stunTimer = def->stunDuration;   // M5a：Zap 眩暈
                }
            }
        }

        // 哥布林滾桶：落地生成小兵（對 casting 側）
        if (def->spawnCard != CARD_COUNT) {
            units_spawn_ex(g->units, def->spawnCard, team, x, y, def->spawnCount);
        }

        game_check_end(g);
    } else {
        // --- 小兵卡：生成單位（此側）---
        units_spawn(g->units, card, team, x, y);
    }

    // 敵方出牌 → 記錄供 UI 顯示（位置＋卡牌＋特效時間）
    if (side == 1) {
        g->lastEnemyCard = card;
        g->lastEnemyX = x;
        g->lastEnemyY = y;
        g->lastEnemyTimer = 1.2f;
    }

    return true;
}

CardType game_get_hand_card(const GameState *g, int handSlot)
{
    return deck_get(&g->playerDeck, handSlot);
}

CardType game_get_next_card(const GameState *g)
{
    return deck_get_next(&g->playerDeck);
}

bool game_can_deploy(const GameState *g, float x, float y)
{
    return game_can_deploy_side(g, 0, x, y);
}

// 塔佔地阻擋：站在塔腳（2.5×2 格）上不可部署小兵／建築。
// 已摧毀的塔不擋格（地板解放，與「破塔解鎖半場」規則一致）。
static bool tower_blocks_deploy(const GameState *g, float x, float y)
{
    for (int side = 0; side < 2; side++) {
        const TowerSide *s = (side == 0) ? &g->player : &g->enemy;
        for (int i = 0; i < TOWERS_PER_SIDE; i++) {
            if (s->tower[i].destroyed) continue;
            float tx, ty;
            arena_tower_center(side, i, &tx, &ty);
            if (x >= tx - TOWER_W / 2.0f && x <= tx + TOWER_W / 2.0f &&
                y >= ty - TOWER_H / 2.0f && y <= ty + TOWER_H / 2.0f)
                return true;
        }
    }
    return false;
}

bool game_can_deploy_side(const GameState *g, int side, float x, float y)
{
    if (!arena_in_bounds(x, y)) return false;
    if (tower_blocks_deploy(g, x, y)) return false;

    float midX = ARENA_X + ARENA_W / 2.0f;

    if (side == 0) {
        // 玩家：自己半場（河流以下）
        if (y >= DEPLOY_MIN_Y) return true;

        // 擴大：摧毀敵方公主塔 → 該側敵方半場（河流以上）可部署
        if (y < RIVER_Y) {
            if (g->enemy.tower[TOWER_PRINCESS_L].destroyed && x < midX) return true;
            if (g->enemy.tower[TOWER_PRINCESS_R].destroyed && x >= midX) return true;
        }
        return false;
    } else {
        // 敵方（AI）：自己半場（河流以上）
        if (y <= DEPLOY_ENEMY_MAX_Y) return true;

        // 擴大：摧毀我方公主塔 → 該側我方半場（河流以下）可部署
        if (y > RIVER_Y + RIVER_H) {
            if (g->player.tower[TOWER_PRINCESS_L].destroyed && x < midX) return true;
            if (g->player.tower[TOWER_PRINCESS_R].destroyed && x >= midX) return true;
        }
        return false;
    }
}

void game_check_end(GameState *g)
{
    if (g->phase != PHASE_PLAYING) return;

    // 國王塔被拆 → 直接勝利／落敗
    if (tower_king_destroyed(&g->enemy)) {
        g->phase = PHASE_WIN;  g->winnerSide = 0;
        g->endReason = END_KING_TOWER;
        audio_play_sfx(SFX_WIN);  // M4b: 勝利音效
        return;
    }
    if (tower_king_destroyed(&g->player)) {
        g->phase = PHASE_LOSE; g->winnerSide = 1;
        g->endReason = END_KING_TOWER;
        audio_play_sfx(SFX_LOSE);  // M4b: 失敗音效
        return;
    }

    // 加時賽突然死亡：先摧毀任何一座塔的一端即獲勝。
    // （進入加時時雙方皇冠必平手，故皇冠差異＝加時中剛破塔）
    if (g->overtime && g->player.crowns != g->enemy.crowns) {
        if (g->player.crowns > g->enemy.crowns) {
            g->phase = PHASE_WIN;  g->winnerSide = 0;
            g->endReason = END_CROWNS;
            audio_play_sfx(SFX_WIN);  // M4b: 勝利音效
        } else {
            g->phase = PHASE_LOSE; g->winnerSide = 1;
            g->endReason = END_CROWNS;
            audio_play_sfx(SFX_LOSE);  // M4b: 失敗音效
        }
    }
}
