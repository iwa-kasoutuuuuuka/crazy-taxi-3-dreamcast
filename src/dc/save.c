/* VMU にセーブを置く薄い層。形式と検査は src/reference/save_ref.c、宣言は save_ref.h の末尾。説明: docs/MODES.md
   CT3_SAVE.A と CT3_SAVE.B (各 4 ブロック。まれに 5: docs/MODES.md) に交互に書く。書き込み中に電源が切れたり抜かれたりしても片方は残る。
   ただし FAT の1ブロックを書いている途中の事故は防げない (vmufs の制限)。実機・エミュレーターでは未確認。 */
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include <stdlib.h>
#include <string.h>
#include "save_ref.h"

#define HDR SAVE_VMU                     /* 見出し 128B + 絵 1 枚 512B。必ずこの形で書くので vmu_pkg_parse は使わない */
static const char *const NAME[2] = { "CT3_SAVE.A", "CT3_SAVE.B" };

static maple_device_t *card(int port, int unit) {
    maple_device_t *v = maple_enum_dev(port, unit);
    return v && (v->info.functions & MAPLE_FUNC_MEMCARD) ? v : NULL;
}

/* 2つのファイルを1度に読む。vmufs_read を2回呼ぶと、管理領域 (15 ブロック、1ブロックに1コマ) も2回読み、記録が残るまでが 0.5 秒延びる。r[] は vmufs_read と同じ: 0、-1 管理領域が読めない、-2 ファイルなし、-3 中身が読めない */
static void read_both(maple_device_t *v, void *b[2], int n[2], int r[2]) {
    static vmu_root_t root; vmu_dir_t *dir = NULL; uint16_t *fat = NULL; int i, k, me, plain;
    r[0] = r[1] = -1;
    vmufs_mutex_lock();
    if(vmufs_root_read(v, &root)) { vmufs_mutex_unlock(); return; }
    plain = root.fat_size == 1 && root.dir_size > 0 && root.dir_size < 32;
    if(plain && (dir = malloc(vmufs_dir_blocks(&root))) && (fat = malloc(512)) && vmufs_dir_read(v, &root, dir) == 0 && vmufs_fat_read(v, &root, fat) == 0) for(i = 0; i < 2; i++) {
        if((me = vmufs_dir_find(&root, dir, NAME[i])) < 0) { r[i] = -2; continue; }
        unsigned at = dir[me].firstblk; const int size = dir[me].filesize;
        r[i] = -3; for(k = 0; k < size && at < 256; k++) at = fat[at];
        if(size < 1 || size > 200 || k < size || at != 0xfffa || !(b[i] = malloc(size * 512))) continue;      /* 並びが壊れている */
        for(k = 0; k < 2 && r[i]; k++) if(vmufs_file_read(v, fat, dir + me, b[i]) == 0) { r[i] = 0; n[i] = size * 512; }      /* 一度の読み損ないで、1つ前のセーブを選ばない */
    }
    free(dir); free(fat); vmufs_mutex_unlock();
    if(!plain) for(i = 0; i < 2; i++) {                                /* ふつうと違うカード: KallistiOS に任せる */
        r[i] = vmufs_read(v, NAME[i], &b[i], &n[i]);
        if(r[i] == -3) { free(b[i]); b[i] = NULL; n[i] = 0; r[i] = vmufs_read(v, NAME[i], &b[i], &n[i]); }
    }
}
typedef struct { int which, found[2], blocks[2]; SaveErr e[2]; } state;      /* blocks = 今のファイルの大きさ。読めなければ 0 */
static SaveVmu scan(maple_device_t *v, SaveData *d, state *s) {
    void *b[2] = { NULL, NULL }; int n[2] = { 0, 0 }, r[2];
    read_both(v, b, n, r);
    if(r[0] == -1 || r[1] == -1) { free(b[0]); free(b[1]); return SV_IO; }      /* カードの管理領域が読めない */
    for(int i = 0; i < 2; i++) {
        s->found[i] = r[i] != -2;                                         /* -2 = ファイルなし、-3 = 読めない */
        s->blocks[i] = n[i] / 512;
        if(n[i] < HDR) { free(b[i]); b[i] = NULL; }
    }
    s->which = save_pick(d, b[0] ? (uint8_t *)b[0] + HDR : NULL, b[0] ? n[0] - HDR : 0, b[1] ? (uint8_t *)b[1] + HDR : NULL, b[1] ? n[1] - HDR : 0, &s->e[0], &s->e[1]);
    free(b[0]); free(b[1]);
    if(s->e[0] == SAVE_NEWER || s->e[1] == SAVE_NEWER) return SV_NEWER;
    return s->which >= 0 ? SV_OK : s->found[0] || s->found[1] ? SV_BROKEN : SV_NONE;
}

SaveVmu save_vmu_load(int port, int unit, SaveData *d) {
    maple_device_t *v = card(port, unit); state s;
    save_default(d);
    return v ? scan(v, d, &s) : SV_NOCARD;
}

/* 電源が FAT とディレクトリの書き込みの間で切れると、見出しだけが古いまま残り、vmufs は二度とその名前に書けない (-3)。見出しが2つになることもある (-4)。
   その名前の見出しだけを消す。FAT には触らない (その場所はもう空いているか、使われないまま残るだけ) */
static int drop_entry(maple_device_t *v, const char *name, int keep) {
    static vmu_root_t root; vmu_dir_t *dir; int r = -1, i;
    vmufs_mutex_lock();
    if(vmufs_root_read(v, &root) == 0 && (dir = malloc(vmufs_dir_blocks(&root)))) {
        if(vmufs_dir_read(v, &root, dir) == 0) {
            for(i = 0; i < root.dir_size * 16; i++) if(dir[i].filetype && !strncmp(dir[i].filename, name, 12) && keep-- <= 0) { memset(dir + i, 0, sizeof *dir); dir[i].dirty = 1; }
            r = vmufs_dir_write(v, &root, dir);
        }
        free(dir);
    }
    vmufs_mutex_unlock(); return r;
}
/* 1 = その名前の見出しが他のファイルのブロックを指している (FAT とディレクトリの間で電源が切れ、その後に他のファイルがそこへ保存された)。そのまま vmufs_write すると他のファイルを壊す。-1 = 読めない */
static int shared(maple_device_t *v, const char *name) {
    static vmu_root_t root; vmu_dir_t *dir = NULL; uint16_t *fat = NULL; uint8_t mine[256] = { 0 }; int r = -1, me, i, k; unsigned b;
    vmufs_mutex_lock();
    if(vmufs_root_read(v, &root)) { vmufs_mutex_unlock(); return -1; }
    if(root.fat_size != 1) r = 0;                                      /* FAT が1ブロックでないカードは調べない */
    else if((dir = malloc(vmufs_dir_blocks(&root))) && (fat = malloc(512)) && vmufs_dir_read(v, &root, dir) == 0 && vmufs_fat_read(v, &root, fat) == 0) {
        r = 0;
        if((me = vmufs_dir_find(&root, dir, name)) >= 0) {
            for(b = dir[me].firstblk, k = 0; b < 256 && k < 256; b = fat[b], k++) mine[b] = 1;
            for(i = 0; i < root.dir_size * 16; i++) if(dir[i].filetype && strncmp(dir[i].filename, name, 12)) for(b = dir[i].firstblk, k = 0; b < 256 && k < 256; b = fat[b], k++) r |= mine[b];
        }
    }
    free(dir); free(fat); vmufs_mutex_unlock(); return r;
}
int (*save_vmu_check)(SaveVmu st, const SaveData *old);
SaveVmu save_vmu_store(int port, int unit, SaveData *d, const uint16_t pal[16], const uint8_t icon[512]) {
    static SaveData old, back;                                         /* 大きいのでスタックに置かない。複数スレッドから呼ばないこと */
    static uint8_t raw[SAVE_MAX];
    maple_device_t *v = card(port, unit); state s; vmu_pkg_t p; uint8_t *out = NULL; int len = 0, w, r, was, need, size; uint32_t serial = d->serial;
    if(!v) return SV_NOCARD;
    if(!(size = (int)save_encode(d, raw, sizeof raw))) return SV_IO;   /* 長さは通し番号では変わらない */
    need = SAVE_BLOCKS(size);
    was = r = scan(v, &old, &s);
    if(r == SV_IO || r == SV_NEWER) return r;
    w = s.which == 0;                                                  /* 使用中でない方。両方だめなら A */
    if(!s.found[w] || s.blocks[w] < need) {                            /* 新しいファイルか、前より大きくなる。vmufs_write は前の分を空けてから数える */
        const int n = vmufs_free_blocks(v), w0 = w;
        if(n < 0) return SV_IO;                                        /* 読めないのは満杯ではない */
        if((!s.found[w] || s.blocks[w]) && n + s.blocks[w] < need) return SV_FULL;      /* あるのに大きさが読めない時は vmufs_write が数える */
        was = r = scan(v, &old, &s);                                   /* 数える間にも替わりうる。確認は書く直前の中身で */
        if(r == SV_IO || r == SV_NEWER) return r;
        if((w = s.which == 0) != w0) return SV_CHANGED;
    }
    d->serial = s.which >= 0 ? old.serial + 1 : 1;
    memset(&p, 0, sizeof p);
    strcpy(p.desc_short, "CRAZY TAXI 3"); strcpy(p.desc_long, "CRAZY TAXI 3 OPTIONS & RECORDS"); strcpy(p.app_id, "CT3DC");
    p.icon_cnt = 1; memcpy(p.icon_pal, pal, sizeof p.icon_pal); p.icon_data = (uint8_t *)icon;
    p.eyecatch_type = VMUPKG_EC_NONE; p.eyecatch_data = raw;           /* 長さ 0 の memcpy に渡るだけ */
    p.data = raw; p.data_len = need * 512 - HDR;                       /* size より後ろは 0 */
    if(save_encode(d, raw, sizeof raw) != (size_t)size || vmu_pkg_build(&p, &out, &len) < 0) { d->serial = serial; return SV_IO; }
    if(save_vmu_check && !save_vmu_check(was, &old)) { free(out); d->serial = serial; return SV_CHANGED; }
    r = s.found[w] ? shared(v, NAME[w]) : 0;
    if(r > 0 && s.e[w] == SAVE_OK && vmufs_free_blocks(v) < need) r = 0;      /* 中身が正しければブロックは自分の物。空きが足りないカードで見出しを消すと、もう保存できない */
    if(r < 0 || (r && drop_entry(v, NAME[w], 0))) { free(out); d->serial = serial; return SV_IO; }
    r = vmufs_write(v, NAME[w], out, len, VMUFS_OVERWRITE);
    if((r == -3 || r == -4) && save_vmu_check && !save_vmu_check(was, &old)) { free(out); d->serial = serial; return SV_IO; }      /* カードが替わっていないか、もう一度。新しいデータがもう書かれているかもしれないので、SV_CHANGED (何も書いていない) とは言えない */
    if((r == -3 || r == -4) && s.found[w] && drop_entry(v, NAME[w], r == -4) == 0) r = vmufs_write(v, NAME[w], out, len, VMUFS_OVERWRITE);
    free(out);
    if(r == 0 && scan(v, &back, &s) == SV_OK && s.which == w && back.serial == d->serial) return SV_OK;
    d->serial = serial;
    return r == -7 ? SV_FULL : SV_IO;
}
