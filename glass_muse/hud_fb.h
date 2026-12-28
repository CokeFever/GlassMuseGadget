#ifndef GLASS_HUD_FB_H
#define GLASS_HUD_FB_H

#include <stdint.h>

enum glass_hud_state {
    HUD_STATE_ADVERTISING = 0,
    HUD_STATE_CONFIRM,
    HUD_STATE_CONNECTED_IDLE,
    HUD_STATE_LISTENING,
    HUD_STATE_THINKING,
    HUD_STATE_RESPONDING,
    HUD_STATE_DONE,
    HUD_STATE_ERROR,
};

int glass_hud_init(void);
void glass_hud_close(void);
void glass_hud_set_state(enum glass_hud_state state, const char *subtitle);
void glass_hud_set_battery(uint8_t pct);
void glass_hud_render_tick(uint32_t now_ms);

#endif
