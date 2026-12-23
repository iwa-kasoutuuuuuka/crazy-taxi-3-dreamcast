/* tape_glue.h - part of viewer.c: CRAZY LEVEL while a drive is recorded; bar, clock, HERE / WE / GO, voices and class word of a replay (docs/REPLAY2.md 8) */
static tape_t tape;                                     /* of the replay that runs; tape_loaded() = it has the display of the original */
static level_t level;
static int level_fail, level_why;                        /* time and reason of a failed stage, level_fail -1 = none */
static int level_end, level_steps, level_mark;          /* time of the recording when the clock reached 0 or the stage was cleared, -1 = not yet; steps driven after GO; record of a cleared stage */
static int rec_on, rec_stage;                           /* being written; its stage, -1 = city */
static RpyRec rec;
static RpyCam rcam;

static void tape_rec_start(void) { level_start(&level); level_end = level_fail = -1; level_steps = level_mark = 0; }
static void tape_rec_step(const GameIn *in, const drive_info_t *d) {       /* after the rules, before the sample of this step is written */
    float p[3], r[3][3];
    if(rec_on && cx_now >= 0 && cx.state == CX_CLEAR) level_mark = cx.kind == CXK_TIME ? (int)prog_pack_time(cx.elapsed) : cx.record;
    if(rec_on && cx_now >= 0 && cx.state == CX_FAIL && level_fail < 0) { level_fail = (int)rec.tick; level_why = cx.why; }
    if(!rec_on || level_end >= 0 || go.phase == GP_COUNTDOWN) return;
    drive_pose(p, r); level_step(&level, in, d->vel, r[2], d->hit, go.aboard); level_steps++;
    if(cx_now < 0 ? go.time <= 0 : cx.state == CX_CLEAR) level_end = (int)rec.tick;
}
static void tape_rec_stop(void) {                       /* cx_now may be gone already. The ordinary game has no 3, 5 or 10 minutes: the row of the length nearest to what was driven */
    int m = play.minutes ? play.minutes : level_steps < 4 * 3600 ? 3 : level_steps < 15 * 1800 ? 5 : 10;
    tape_pack(rec.user, rec_stage < 0 ? (int)level.level : level_mark, level_end, m <= 3 ? 0 : m <= 5 ? 1 : 2);
    if(rec_stage >= 0 && level_end < 0 && level_fail >= 0) tape_fail(rec.user, level_fail, level_why);
    if(play.drivin) tape_place(rec.user, play.drivin);
    printf("RECORD level %d end %d class %d\n", (int)level.level, level_end, tape_class(rec.user, rec_stage < 0 ? -1 : cx_stage(rec_stage)->stage));
}

static int tape_lost, tape_why;                         /* time of the FAILED board, -1 = the stage was not failed; why */
static int tape_time, tape_was, tape_said, tape_tried;  /* time left in this step and the one before; the tone of the start was heard; the file was asked for */
static void tape_close(void) { if(tape_loaded()) idle_pvr(); tape_free(); tape_tried = 0; }
static void tape_begin(int number) {                    /* own recordings only: the demonstrations and endings have no display (0x56835) */
    const CxStage *s = cx_now >= 0 ? cx_stage(cx_now) : NULL;
    tape_tried = 1; tape_lost = -1;
    if(!tape_open(&tape, "/cd/tape.pak", play.city, s ? s->stage : -1, s ? s->kind : 0, number, rp->user)) { printf("CT3DC: no tape.pak\n"); return; }
    if((tape_lost = tape_failed(rp->user, tape.stage, &tape_why)) >= 0 && !end_load_file(END_STAGE, "/cd/stage.pak")) tape_lost = -1;
    printf("REPLAY level %x end %lx class %d, VRAM free %lu\n", (unsigned)rp->user[2], (unsigned long)rp->user[3], tape.cls, (unsigned long)pvr_mem_available());
}
static void tape_hud(void) {                            /* the display of a drive with nothing but the clock and the words */
    hud_reset(); memset(&hs, 0, sizeof(hs)); hs.total = -1; hs.gear = hs.speed = -1; hs.tip_kind = -1; hs.rating = HUD_RATE_NONE; hs.clock_mode = 1; tape_time = tape_was = tape_said = 0;
}
static int tape_count(void) { return (cx_now < 0 ? 320 : 169) - (int)rp->tick; }      /* the countdown of the rules: a recording begins with its first step, a shortened one does not */
static void tape_play(const int32_t aux[4], int jump) { /* after each step of the replay */
    int n = tape_count();
    unsigned say;
    if(!tape_tried) { tape_begin(-1); tape_hud(); }      /* a test that did not come through the loading */
    if(!tape_loaded()) return;
    tape_time = aux[1]; if(cx_now < 0 || tape.word_t < 0) hs.time = tape_time;      /* the clock of a cleared stage stands still */
    hs.msg = n > 0 ? (cx_now >= 0 ? (n <= 80 ? HUD_MSG_READY : HUD_MSG_NONE) : n <= 14 ? HUD_MSG_WE : n <= 40 ? HUD_MSG_HERE : HUD_MSG_NONE) : n > -60 ? HUD_MSG_GO : HUD_MSG_NONE;
    if(!jump) {
        if(n == 40 && cx_now < 0) sound_say(0x1010088);
        if(n == 80 && cx_now >= 0) sound_say(0x1010080);   /* 0x52C89 */
        if(n == 1 && cx_now >= 0) sound_say(0x1010091);
        if(cx_now < 0 && tape_was > 0 && tape_time <= 0 && tape.cls < 0) sound_say(0x1010067);      /* the original starts it too when a word follows, and cuts it 8 or 16 steps later: one voice */
        if((int)rp->tick == (int)(tape.user[3] & 0xffffff) - 61 && tape.cls >= 0) sound_ready(tape_voice(&tape));
    }
    if(n <= 0 && !tape_said) { tape_said = 1; sound_play(0x30015); }       /* 0x54707: when the clock starts */
    tape_was = tape_time;
    hud_step(&hs);
    if((say = tape_step(&tape, (int)rp->tick)) != 0) sound_say(say);
    if(tape_lost >= 0 && !jump && (int)rp->tick == tape_lost + 20) { printf("REPLAY failed %d\n", tape_why); sound_say(end_fail_voice(tape_why)); }      /* 0x69480 */
    if(tape.word_t == 0) printf("REPLAY class %d\n", tape.cls);
}
static int tape_show(void) {                            /* in the translucent list */
    static const int8_t key[RPC_COUNT] = { [RPC_CHASE] = 0, [RPC_SIDE] = 1, [RPC_ORBIT] = 2, [RPC_ROAD] = 3, [RPC_FRONT] = 4, [RPC_BACK] = 5, [RPC_SPIN] = -1, [RPC_RANDOM] = -1, [RPC_FIXED] = -1, [RPC_PATH] = -1, [RPC_AIM] = -1 };
    int n;
    ui_begin(&dr, UI_TR); if(!tape.off || hs.msg) hud_draw(&hs); n = ui_end();      /* without the display GO brings the clock back for a second */
    if(tape_lost >= 0 && (int)rp->tick >= tape_lost && end_loaded(END_STAGE)) n += end_fail_draw(&dr, UI_TR);
    return n + tape_draw(&tape, tape_count() > 0, cx_now < 0 && tape_time <= 0, key[rcam.view], &dr);
}

/* ---------------------------------------------------------------- CRAZY DRIVIN' */
static int drivin_back;                                 /* 1 = the menu starts at its settings */
static void drivin_open(void) {                         /* the bar while it is recorded */
    time_t t = time(NULL); struct tm d; uint32_t date = localtime_r(&t, &d) ? (uint32_t)((d.tm_year + 1900) * 10000 + (d.tm_mon + 1) * 100 + d.tm_mday) : 0;
    if(!tape_open_rec(&tape, "/cd/tape.pak", play.city, play.drivin, date)) printf("CT3DC: no tape.pak\n");
    printf("DRIVIN bar, VRAM free %lu\n", (unsigned long)pvr_mem_available());
}
static void drivin_path(void) {                         /* the camera, the loading, the car and the rules begin at the first point of the route */
    const drivin_t *s = drivin_start(play.city, play.drivin); float a = s->yaw * (6.283185f / 65536.0f), w = 0;
    memcpy(path[0], s->at, 12); path[1][0] = s->at[0] + 100 * fsin(a); path[1][1] = s->at[1]; path[1][2] = s->at[2] + 100 * fcos(a);
    for(int i = 0; i < 2 && i + 4 < npath; i++) { float x = fabsf(path[i + 4][0] - path[i][0]); if(x > w) w = x; }
    if(w > 1 && 0.99f / w < path_jump) path_jump = 0.99f / w;
}
static int drivin_card(void) { for(int i = 0; i < PROG_SLOTS; i++) if(rcCard(i)) return 1; return 0; }
/* after the rules of each step; was, left = phase and clock before it */
static void drivin_step(int was, int left) {
    int n = 0, t;
    if(game.phase == 1 && game.time == left && left > 0) {      /* 0x575E5: this clock runs while somebody gets in or out too */
        go.time = --game.time; if(game.time == 599 && go.nsound < (int)(sizeof(go.sound) / sizeof(go.sound[0]))) go.sound[go.nsound++] = 0x1010066;
    }
    for(int i = 0; i < go.nsound; i++) {
        uint32_t s = go.sound[i];
        if(s == 0x1010087) s = 0x101007D;               /* 0x85663 */
        if(s == 0x30004 || (s >= 0x3000c && s <= 0x30010) || s == 0x30020 || s == 0x60000 || s == 0x40008) continue;      /* 0x52043; the boards with money are not there (0x1CB4C4) */
        go.sound[n++] = s;
    }
    go.nsound = n; t = go.time;
    if(was == GP_COUNTDOWN && go.phase != GP_COUNTDOWN) sound_play(0x30015);        /* 0x54707 */
    if(t > 0 && t <= 300 && t % 60 == 0 && t != left) sound_play(0x30012);          /* 0x54B64 */
    if(t <= 0 && left > 0) sound_play(0x30013);         /* 0x54B88 */
}
