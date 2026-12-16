// ============================================================
// deck.c — 牌組循環實作（FIFO 待補隊列）
// 規則：手牌 4 張 + 待補隊列 4 張。打出某張牌後，
//       該格補上「待補隊列前端」，打出的牌排到隊列後端。
//       這樣下一張永遠照牌組順序循環，且不會補到手上的牌。
// ============================================================
#include "deck.h"
#include <stdlib.h>   // M5a: rand()（AI 隨機牌組）

// 預設牌組（8 張經典卡）
static const CardType DEFAULT_DECK[DECK_SIZE] = {
    CARD_SKELETONS, CARD_KNIGHT,   CARD_ARCHERS,  CARD_GOBLINS,
    CARD_MUSKETEER, CARD_GIANT,    CARD_FIREBALL, CARD_ARROWS
};

// 把牌組陣列載入 deck/hand/waiting（手牌=前4張、待補=後4張）
static void deck_load(Deck *d, const CardType *cards)
{
    for (int i = 0; i < DECK_SIZE; i++)
        d->deck[i] = cards[i];

    // 手牌 = 牌組前 4 張
    for (int i = 0; i < HAND_SIZE; i++)
        d->hand[i] = d->deck[i];

    // 待補隊列 = 牌組後 4 張（前端為下一張）
    for (int i = 0; i < WAIT_SIZE; i++)
        d->waiting[i] = d->deck[HAND_SIZE + i];
}

void deck_init(Deck *d)
{
    deck_load(d, DEFAULT_DECK);
}

void deck_init_custom(Deck *d, const CardType *cards)
{
    // 驗證：必須是 8 張「不重複」的合法卡牌。
    // 無效（NULL／越界／重複）→ 降級為預設牌組，避免壞牌組流入對局。
    bool ok = (cards != NULL);
    bool seen[CARD_COUNT] = { false };
    for (int i = 0; ok && i < DECK_SIZE; i++) {
        CardType c = cards[i];
        if (c < 0 || c >= CARD_COUNT || seen[c]) ok = false;
        else seen[c] = true;
    }

    if (!ok) {
        deck_load(d, DEFAULT_DECK);
        return;
    }
    deck_load(d, cards);
}

void deck_init_random(Deck *d)
{
    // Fisher-Yates 洗牌全部 CARD_COUNT 張，取前 8 張
    CardType pool[CARD_COUNT];
    for (int i = 0; i < CARD_COUNT; i++)
        pool[i] = (CardType)i;

    for (int i = CARD_COUNT - 1; i > 0; i--) {
        int j = rand() % (i + 1);
        CardType t = pool[i];
        pool[i] = pool[j];
        pool[j] = t;
    }

    deck_load(d, pool);
}

CardType deck_get(const Deck *d, int handSlot)
{
    if (handSlot < 0 || handSlot >= HAND_SIZE) return CARD_COUNT;
    return d->hand[handSlot];
}

CardType deck_get_next(const Deck *d)
{
    // 下一張 = 待補隊列前端
    return d->waiting[0];
}

void deck_play(Deck *d, int handSlot)
{
    if (handSlot < 0 || handSlot >= HAND_SIZE) return;

    CardType played = d->hand[handSlot];

    // 補牌：手牌該格換成待補隊列前端
    d->hand[handSlot] = d->waiting[0];

    // 待補隊列左移（移除前端），打出的牌排到隊尾
    for (int i = 0; i < WAIT_SIZE - 1; i++) {
        d->waiting[i] = d->waiting[i + 1];
    }
    d->waiting[WAIT_SIZE - 1] = played;
}