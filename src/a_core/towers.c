// ============================================================
// towers.c — 塔與皇冠系統實作
// ============================================================
#include "towers.h"
#include "audio.h"

void tower_side_init(TowerSide *s, float princessHp, float kingHp)
{
    for (int i = 0; i < TOWERS_PER_SIDE; i++) {
        s->tower[i].hp = (i == TOWER_KING) ? kingHp : princessHp;
        s->tower[i].maxHp = s->tower[i].hp;
        s->tower[i].destroyed = false;
        s->tower[i].activated = false;
    }
    s->crowns = 0;
}

bool tower_apply_damage(TowerSide *enemy, int idx, float dmg, TowerSide *attacker)
{
    if (idx < 0 || idx >= TOWERS_PER_SIDE) return false;

    Tower *t = &enemy->tower[idx];
    if (t->destroyed) return false;

    t->hp -= dmg;

    // 國王塔受到傷害即啟用（即使未被摧毀）
    if (idx == TOWER_KING && t->hp > 0.0f) t->activated = true;

    if (t->hp > 0.0f) return false;

    // --- 塔被摧毀 ---
    t->hp = 0.0f;
    t->destroyed = true;
    audio_play_sfx(SFX_TOWER_DESTROY);  // M4b: 塔摧毀音效

    if (idx == TOWER_KING) {
        // 國王塔被拆：攻擊方直接獲得全部 3 皇冠（直接勝利）
        attacker->crowns = 3;
        return true;
    }

    // 公主塔：攻擊方 +1 皇冠
    attacker->crowns++;

    // 任一公主塔倒下 → 啟用該側國王塔
    enemy->tower[TOWER_KING].activated = true;

    return true;
}

bool tower_king_destroyed(const TowerSide *s)
{
    return s->tower[TOWER_KING].destroyed;
}
