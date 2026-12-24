/* mapgo.h - "goto N" of the scripts, by the buttons a player would use: the map of the stages, the list of the replays. Shared by steps.h (PC) and tools/soak/dc/dcscript.h (Dreamcast).
 * The including file gives: menu_now, the menu of the game or NULL; window.h */
static int map_from[MAP_PLACES]; static uint32_t map_by[MAP_PLACES];
static uint32_t map_reach(int at, uint32_t open) {      /* every place the direction pad leads to from here */
    static const uint32_t way[8] = { UI_BTN_UP, UI_BTN_DOWN, UI_BTN_LEFT, UI_BTN_RIGHT, UI_BTN_UP | UI_BTN_LEFT, UI_BTN_UP | UI_BTN_RIGHT, UI_BTN_DOWN | UI_BTN_LEFT, UI_BTN_DOWN | UI_BTN_RIGHT };
    int q[MAP_PLACES], n = 0; uint32_t seen = 1u << at; q[n++] = at; map_from[at] = -1;
    for(int i = 0; i < n; i++) for(int k = 0; k < 8; k++) { int t = map_move(q[i], way[k], open); if(!(seen >> t & 1)) { seen |= 1u << t; map_from[t] = q[i]; map_by[t] = way[k]; q[n++] = t; } }
    return seen;
}
/* to: stage 0..24; in the replays the row without counting MEMORY CARD; 99 = EXIT, on the map 98 = CABBIE and 97 = CAB. 1 = there, 0 = press *b, -1 = no way */
static int map_go(int to, uint32_t *b) {
    if(!menu_now || menu_now->screen != MENU_STAGES || to < 0) return -1;
    if(menu_now->kind) {
        int last = menu_now->nreplays, row = to >= 90 ? last : to + (to >= (last == 17));
        if(row > last) return -1;
        if(menu_now->cursor == row) return 1;
        *b = menu_now->cursor < row ? CONT_DPAD_DOWN : CONT_DPAD_UP; return 0;
    }
    if(!win_loaded(WIN_MAP)) {                          /* no map.pak: the stages are a list, driver and cab are chosen afterwards */
        if(to == 98 || to == 97) { printf("LIST instead of the map: nothing to choose at %d\n", to); return 1; }
        if(to >= 90) to = menu_now->nstages;
        if(menu_now->cursor == to) return 1;
        *b = menu_now->cursor < to ? CONT_DPAD_DOWN : CONT_DPAD_UP; return 0;
    }
    if(to >= 90) to = to == 98 ? MAP_CABBIE : to == 97 ? MAP_CAB : MAP_EXIT;
    if(to >= MAP_PLACES) return -1;
    if(menu_now->cursor == to) return 1;
    if(!(map_reach(menu_now->cursor, menu_now->open | (menu_now->rides ? MAP_RIDES : 0)) >> to & 1)) return -1;
    while(map_from[to] != menu_now->cursor) to = map_from[to];
    uint32_t w = map_by[to]; *b = (w & UI_BTN_UP ? CONT_DPAD_UP : 0) | (w & UI_BTN_DOWN ? CONT_DPAD_DOWN : 0) | (w & UI_BTN_LEFT ? CONT_DPAD_LEFT : 0) | (w & UI_BTN_RIGHT ? CONT_DPAD_RIGHT : 0); return 0;
}
