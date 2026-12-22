V = 'dc/viewer/viewer.c'
fix('01_stage_1F_truck_textures',        # the trucks of 1-F are cars of SMALL APPLE (types 22..24); only the WEST COAST pictures were loaded
    (V, 'ttexn = h.texture_count; tex_mask = 1u << city;', 'ttexn = h.texture_count; tex_mask = cx_now >= 0 ? 1u | 4u : 1u << city;      /* 1-F: cars of WEST COAST, trucks of SMALL APPLE; "city" is only the last one looked at in the menu */'))
fix('02_traffic_colour_slot',            # type 18 shares pictures with the taxis: colour 0 is the taxi's yellow, and in GLITTER OASIS that picture is not loaded
    ('reference/traffic_ref.c', '''    if (color < 0 || type < 5) return 0;
    if (type <= 8 || type == 24) return color % 2;
    return color % 3 + (type == 10 || type == 11 || type == 12 || type == 14);     /* 枠0はタクシーの色 */''', '''    if (color < 0 || type < 5) return 0;
    return 1 + color % (type <= 8 || type == 24 ? 2 : 3);     /* 0 = タクシーの色か色なし、1.. = それ以外の色。種類 18 は色が4枠の画像と3枠の画像を両方使うので、枠の数は描く側で見る */'''),
    (V, 'if(tex_slot && (cur_tex[ti].reserved1 & 255)) ti += tex_slot;', 'int nc = cur_tex[ti].reserved1 & 255;            /* 4 colours = the taxi\'s and three others, 2 or 3 = no taxi among them */\n        if(tex_slot && nc) ti += nc == 4 ? tex_slot : tex_slot - 1;'))
fix('03_two_controllers',                # the last controller found replaced all others: an idle second pad switched the first one off
    (V, '        in = *c;\n    MAPLE_FOREACH_END()\n', '''        in.buttons |= c->buttons;                       /* all pads together: an idle second one must not switch the first off */
        if(c->ltrig > in.ltrig) in.ltrig = c->ltrig;
        if(c->rtrig > in.rtrig) in.rtrig = c->rtrig;
        if(abs(c->joyx) > abs(in.joyx)) in.joyx = c->joyx;
        if(abs(c->joyy) > abs(in.joyy)) in.joyy = c->joyy;
    MAPLE_FOREACH_END()
'''))
fix('04_view_B_leaves_round',            # pause, X (view), B (draw distance): went to the title, because "paused" stays set in the view modes
    (V, 'if(paused && (press & CONT_B) && menus) goto new_round;', 'if(paused && !mode && (press & CONT_B) && menus) goto new_round;'))
fix('05_traffic_after_read_error',       # a failed read of trafcar.pak left the unread buffer in tcar: the next round drew from it (crash)
    (V, '    if(cx_now >= 0) { if(!ok) ttexn = 0; return; }\n', '''    if(!ok) {                                           /* nothing half read may stay for the next round */
        for(uint32_t i = 0; ttx && i < ttexn; i++) if(ttx[i]) pvr_mem_free(ttx[i]);
        ttexn = 0; free(tcar); tcar = NULL; free((void *)tdir); tdir = NULL; ntcar = 0;
    }
    if(cx_now >= 0) return;
'''))
fix('06_load_failure_returns_to_title',  # one failed read while loading: main() returned (console menu), or a round without car/rules that no button could leave
    (V, '''    mutex_lock(&io_lock);
    ok = fs_seek(fd, off, SEEK_SET) == (off_t)off && fs_read(fd, dst, n) == (ssize_t)n;
''', '''    mutex_lock(&io_lock);
    for(int k = ok = 0; k < 3 && !ok; k++) ok = fs_seek(fd, off, SEEK_SET) == (off_t)off && fs_read(fd, dst, n) == (ssize_t)n;      /* a read error is often gone the next time */
'''),
    (V, '''    if((p = memalign(32, (*size + 31) & ~(size_t)31)) && fs_read(f, p, *size) != (ssize_t)*size) { free(p); p = NULL; }
''', '''    if((p = memalign(32, (*size + 31) & ~(size_t)31))) {
        int ok = 0;
        for(int k = 0; k < 3 && !ok; k++) ok = fs_seek(f, 0, SEEK_SET) == 0 && fs_read(f, p, *size) == (ssize_t)*size;
        if(!ok) { free(p); p = NULL; }
    }
'''),
    (V, '''    if(!load_city(place)) { printf("CT3DC: load failed\\n"); return 1; }
    mode = have_car && load_collision(place) ? 0 : 1;
''', '''    int have_city = 0, have_col = 0;
    for(int k = 0; k < 2 && !have_col; k++) { have_city = load_city(place); have_col = have_city && load_collision(place); if(!have_col) printf("CT3DC: load failed\\n"); }
    if(menus && (!have_col || !have_car)) {
load_failed:
        note_frame("DISC READ ERROR - BACK TO THE TITLE"); thd_sleep(3000);
        goto new_round;
    }
    if(!have_city) return 1;
    mode = have_car && have_col ? 0 : 1;
'''),
    (V, '''    load_game(ci); load_traffic(ci); load_people(ci);
''', '''    load_game(ci);
    if(menus && !have_game) goto load_failed;           /* without the rules the round would never end */
    load_traffic(ci); load_people(ci);
'''))
fix('07_ui_read_retry',                  # a failed read of a picture pack: invisible menu; over.pak was read again in every picture (0.4 s each)
    ('dc/ui.c', 'if(b && fs_read(f, b, n) == (ssize_t)n) ok = ui_load_mem(set, b, n);', 'for(int k = 0; b && k < 3; k++) if(fs_seek(f, 0, SEEK_SET) == 0 && fs_read(f, b, n) == (ssize_t)n) { ok = ui_load_mem(set, b, n); break; }      /* a read error is often gone the next time */'),
    (V, "static int land_shown = -1;\n", "static int land_shown = -1, over_asked;                 /* over_asked: one try a round */\n"),
    (V, '&& !ui_loaded(UI_SET_OVER)) { static int said;', '&& !ui_loaded(UI_SET_OVER) && !over_asked++) { static int said;'),
    (V, "    pvr_wait_ready(); ui_free(UI_SET_OVER);\n}", "    pvr_wait_ready(); ui_free(UI_SET_OVER); over_asked = 0;\n}"))
fix('08_crash_after_failed_load',        # null pointers after one failed read / refused memory block
    (V, 'txaddr = NULL; dir = NULL; tex = NULL; path = NULL; resident = 0;', 'txaddr = NULL; dir = NULL; tex = NULL; path = NULL; npath = 0; resident = 0;      /* npath of the last city with no path: start_car crashed when xx.cam did not open */'),
    (V, '''    fs_close(fd); fd = FILEHND_INVALID;
    return ok;
}

/* the driver sits in the car''', '''    fs_close(fd); fd = FILEHND_INVALID;
    if(!ok) { for(int i = 0; cchunk && i < ncar; i++) free(cchunk[i]); ncar = 0; }      /* draw_part must not find half a car (replay_car goes on without one) */
    return ok;
}

/* the driver sits in the car'''),
    (V, 'if(!map) { map = whole_file("/cd/chars.map", &nm); mot = whole_file("/cd/lite.mot", &nt); }', 'if(!map) map = whole_file("/cd/chars.map", &nm);\n    if(!mot) mot = whole_file("/cd/lite.mot", &nt);'),
    (V, 'if(!load_car(n) || !load_man(play.driver)) printf("REPLAY no car %d\\n", n);', 'have_man = load_car(n) && load_man(play.driver);\n    if(!have_man) printf("REPLAY no car %d\\n", n);'),
    (V, '    uint8_t *buf = memalign(32, bufsz + 32);\n    /* textures lie', '    uint8_t *buf = memalign(32, bufsz + 32);\n    if(!buf || !ad) { free(buf); return 0; }\n    /* textures lie'),
    (V, 'if(!wallbuf || !drive_walls(wallbuf, nw)) printf("CT3DC: no walls\\n");', 'if(!wallbuf || !drive_walls(wallbuf, nw)) { printf("CT3DC: no walls\\n"); return 0; }      /* drive.c would go on with the freed walls of the last city */'))
fix('09_stage_name_cut',                 # "3-ARAZY ATTACK": the code word of the city stages has two letters ("3-A WC CRAZY ATTACK"), the others four
    (V, 'static int cx_rule(int r)', '''static const char *cx_title(char *to, size_t n, const CxStage *s) {      /* "1-F XM13 CRAZY FOOTBALL" -> "1-F CRAZY FOOTBALL", "3-A WC CRAZY ATTACK" -> "3-A CRAZY ATTACK" */
    const char *q = strchr(s->name + 4, ' ');
    snprintf(to, n, "%.3s%s", s->name, q ? q : "");
    return to;
}
static int cx_rule(int r)'''),
    (V, '''        const char *q = cx_stage(cx_by_stage(i))->name;
        snprintf(s[i], sizeof(s[i]), "%.3s%s", q, q + 8); stage[i] = s[i];
''', '''        stage[i] = cx_title(s[i], sizeof(s[i]), cx_stage(cx_by_stage(i)));
'''),
    (V, 'snprintf(name, sizeof(name), "%.3s%s", s->name, s->name + 8);', 'cx_title(name, sizeof(name), s);'))
fix('10_city_stage_result_black',        # 3-A 3-B S-S: result.pak finds no room beside the city: black letters on black
    (V, 'static int run_stage_result(void) {', 'static int stage_dropped;                               /* cars and people were given up for the result pictures: load them again before RETRY */\nstatic int run_stage_result(void) {'),
    (V, '''    ui_load_file(UI_SET_MENU, "/cd/menu.pak"); ui_load_file(UI_SET_RESULT, "/cd/result.pak");
    printf("STAGE result VRAM''', '''    ui_load_file(UI_SET_MENU, "/cd/menu.pak");
    if(!cx_own()) {                                     /* 700 KB of pictures do not fit beside a whole city */
        while(io_chunk >= 0) thd_sleep(1);
        drive_traffic(NULL, 0, 0); drive_people(NULL, 0, NULL); drop_pack(&prp); drop_pack(&pedpak); nthing = npeople = 0;
        for(uint32_t i = 0; i < ttexn; i++) if(ttx[i]) pvr_mem_free(ttx[i]);
        ttexn = 0; free(trfbuf); trfbuf = NULL; stage_dropped = 1;
    }
    ui_load_file(UI_SET_RESULT, "/cd/result.pak");
    printf("STAGE result VRAM'''),
    (V, 'if(menus) { ui_load_file(UI_SET_HUD, "/cd/hud.pak");', 'if(stage_dropped) { stage_dropped = 0; note_frame("LOADING"); load_traffic(ci); load_people(ci); }\n                if(menus) { ui_load_file(UI_SET_HUD, "/cd/hud.pak");'),
    (V, 'if(q) { open_stages = q == 1', 'if(q) { stage_dropped = 0; open_stages = q == 1'))
fix('11_traffic_no_memory',              # ttx = NULL with ttexn still set when its calloc is refused
    (V, '''        for(uint32_t i = 0; i < ttexn; i++) if(ttx[i]) pvr_mem_free(ttx[i]);
        ttexn = 0; free(tcar);''', '''        for(uint32_t i = 0; ttx && i < ttexn; i++) if(ttx[i]) pvr_mem_free(ttx[i]);
        ttexn = 0; free(tcar);'''))
fix('12_view_keys_stay_on',              # pause, X, Y, Y, START: only the back sides of the city are drawn from then on, in every round until the console is switched off
    (V, 'if(mode) { mode = colbuf ? 0 : 1; paused = 0; }', 'if(mode) { mode = colbuf ? 0 : 1; paused = 0; cull_mode = 3; far_dist = hd.draw_distance; }      /* Y and B of the view */'),
    (V, '    far_dist = hd.draw_distance;\n    printf("CT3DC: %s loaded', '    far_dist = hd.draw_distance; cull_mode = 3;\n    printf("CT3DC: %s loaded'))
fix('13_retry_other_packs',              # the retry of 07 for the packs read elsewhere: options, stage ending, sky and sea, effects
    ('dc/ending.c', 'if(b && fs_read(f, b, n) == (ssize_t)n) ok = end_load_mem(set, b, n);', 'for(int k = 0; b && k < 3; k++) if(fs_seek(f, 0, SEEK_SET) == 0 && fs_read(f, b, n) == (ssize_t)n) { ok = end_load_mem(set, b, n); break; }'),
    ('dc/options.c', 'if(b && fs_read(f, b, n) == (ssize_t)n) ok = opt_load_mem(b, n);', 'for(int k = 0; b && k < 3; k++) if(fs_seek(f, 0, SEEK_SET) == 0 && fs_read(f, b, n) == (ssize_t)n) { ok = opt_load_mem(b, n); break; }'),
    ('dc/scenery.c', 'return fs_seek(s->fd, off, SEEK_SET) == (off_t)off && fs_read(s->fd, dst, n) == (ssize_t)n;', 'for(int k = 0; k < 3; k++) if(fs_seek(s->fd, off, SEEK_SET) == (off_t)off && fs_read(s->fd, dst, n) == (ssize_t)n) return 1;\n    return 0;'),
    ('dc/fx.c', 'while(got < n) { ssize_t k = fs_read(f, buf + got, n - got); if(k <= 0) break; got += (size_t)k; }', 'for(int bad = 0; got < n; ) { ssize_t k = fs_read(f, buf + got, n - got); if(k > 0) got += (size_t)k; else if(++bad >= 3 || fs_seek(f, (off_t)got, SEEK_SET) != (off_t)got) break; }'))
