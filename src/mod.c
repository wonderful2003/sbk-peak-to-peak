#include "modding.h"

#include "game/race/player/race_player_input.h"

#define PLAYER_ONE_UMBRELLA_AMMO 3
#define PLAYER_ONE_ITEM_REFILL_DELAY 30
#define ITEM_EFFECT_UMBRELLA 2
#define ACTION_EFFECT_SPEED_FAN 1

static s32 player_one_umbrella_refill_timer;
static s32 player_one_fan_refill_timer;

static void give_player_one_items(RacePlayer* player) {
    if (player == NULL || player->playerIndex != 0) {
        return;
    }

    player->itemEffectType = ITEM_EFFECT_UMBRELLA;
    player->itemEffectCount = PLAYER_ONE_UMBRELLA_AMMO;
    player->itemEffectPalette = 4;
    player->actionEffectType = ACTION_EFFECT_SPEED_FAN;
    player->actionEffectPalette = 4;
    player_one_umbrella_refill_timer = 0;
    player_one_fan_refill_timer = 0;
}

static void update_player_one_item_refills(RacePlayer* player) {
    if (player == NULL || player->playerIndex != 0 || player->isCpu != 0) {
        return;
    }

    if (player->itemEffectType == 0 || player->itemEffectCount == 0) {
        if (player_one_umbrella_refill_timer == 0) {
            player_one_umbrella_refill_timer = PLAYER_ONE_ITEM_REFILL_DELAY;
        } else {
            player_one_umbrella_refill_timer--;
            if (player_one_umbrella_refill_timer == 0) {
                player->itemEffectType = ITEM_EFFECT_UMBRELLA;
                player->itemEffectCount = PLAYER_ONE_UMBRELLA_AMMO;
                player->itemEffectPalette = 4;
            }
        }
    } else {
        player_one_umbrella_refill_timer = 0;
    }

    if (player->actionEffectType == 0) {
        if (player_one_fan_refill_timer == 0) {
            player_one_fan_refill_timer = PLAYER_ONE_ITEM_REFILL_DELAY;
        } else {
            player_one_fan_refill_timer--;
            if (player_one_fan_refill_timer == 0) {
                player->actionEffectType = ACTION_EFFECT_SPEED_FAN;
                player->actionEffectPalette = 4;
            }
        }
    } else {
        player_one_fan_refill_timer = 0;
    }
}

RECOMP_HOOK_RETURN("initRacePlayers") void after_initRacePlayers(void) {
    give_player_one_items(&gRacePlayers[0]);
}

RECOMP_HOOK("updateRacePlayerItemEffectUse") void before_updateRacePlayerItemEffectUse(RacePlayer* player) {
    update_player_one_item_refills(player);
}
