TARGET = viewer.elf
OBJS = viewer.o fastmath.o water.o ui.o ja.o crash.o diag.o qr.o citydraw.o light.o drive.o chars.o ride.o scenery.o audio.o carsound.o sound.o stage_sound.o bigscreen.o rumble.o fx.o game_ref.o crazyx_cars.o crazyx_ref.o crazyx_obj.o crazyx_play.o replay_ref.o replay_act.o passenger.o voice.o driver_ref.o pass_cam.o passenger_ref.o passenger_voice.o prp_ground.o gdrom.o disc.o pads.o card_io.o peds_ref.o props_ref.o movie.o options.o ending.o window.o tape.o dest.o figure.o progress.o replay_card.o replay_menu.o save.o save_ref.o rail_ref.o fly_ref.o boat_ref.o sky_play.o
KOS_CFLAGS += -O3 -ffast-math -Wall -Wextra -std=gnu11 -DCT3_COL2
# src/dc/diag.c looks over the shoulder of these
DIAG_WRAP = $(foreach f,fs_iso9660_init vmu_fs_init maple_wait_scan malloc calloc memalign arch_panic arch_abort arch_exit_handler pvr_sync_reg_buffer,-Wl,--wrap=$(f))
OBJS += readahead.o evenclock.o
PLACES = places.ld
# the finished version (docs/FINAL.md): without everything of diag.c. All objects must be made anew when this changes
ifneq ($(FINAL),)
KOS_CFLAGS += -DCT3_FINAL
  OBJS := $(filter-out diag.o qr.o,$(OBJS)) final.o
DIAG_WRAP = $(foreach f,malloc calloc memalign arch_panic arch_abort arch_exit_handler,-Wl,--wrap=$(f))
PLACES = places_final.ld
endif
all: $(TARGET)
final.o: final_text.h diag.h crash.h ja.h
include $(KOS_BASE)/Makefile.rules
# places.ld: where in the two caches the functions and variables lie that a picture needs (up to 1.3 ms in the model). Made by tools/hw/place/place.sh (docs/SPEED.md)
$(TARGET): $(OBJS) $(PLACES)
	kos-cc $(DIAG_WRAP) -Wl,--wrap=timer_ns_gettime64,--wrap=timer_us_gettime64 -Wl,--wrap=cdrom_read_toc,--wrap=fs_open,--wrap=fs_read,--wrap=cdrom_read_sectors_ex,--wrap=maple_dev_status,--wrap=maple_dma_irq_hnd,--wrap=vmu_block_read,--wrap=vmu_block_write,--wrap=cdrom_get_status,--wrap=cdrom_reinit,--wrap=syscall_gdrom_send_command,--wrap=syscall_gdrom_check_command,--wrap=irq_create_context -Wl,--section-ordering-file=$(PLACES),-Map=viewer.map -o $@ $(OBJS) -lm
# KallistiOS compiles with -fno-builtin: fabsf was a call, 3,000 times in a picture, and so was every memcpy of 12 bytes. Only what draws: the arithmetic of the car must not be regrouped (fastmath.c)
viewer.o citydraw.o scenery.o light.o chars.o ride.o fx.o: KOS_CFLAGS += -Dfabsf=__builtin_fabsf -Dmemcpy=__builtin_memcpy
viewer.o: zones.c zones.h pvs.c pvs.h cores.c cores.h clips.c
crash.o: crash.h
readahead.o gdrom.o viewer.o stage_sound.o: readahead.h
disc.o viewer.o: disc.h crash.h
pads.o viewer.o: pads.h
card_io.o: progress.h
diag.o viewer.o gdrom.o: diag.h crash.h
diag.o: measure_data.h ja.h
diag.o bigscreen.o: KOS_CFLAGS += -I$(KOS_BASE)/kernel/arch/dreamcast/hardware/pvr       # pvr_internal.h
diag.o qr.o: qr.h
qr.o: KOS_CFLAGS += -Os
bigscreen.o viewer.o: bigscreen.h
rumble.o viewer.o: rumble.h drive.h
viewer.o water.o: water.h
ui.o viewer.o: ui.h ui_data.h
ui.o options.o ja.o replay_menu.o viewer.o: ja.h ja_data.h
citydraw.o viewer.o: crash.h citydraw.h ctpack2.h ctpack.h drive.h chars.h
chars.o: chars.h ctpack.h
light.o citydraw.o viewer.o scenery.o: light.h
light.o: light_ref.h
ride.o viewer.o drive.o: ride.h chars.h ctpack.h
scenery.o: scenery.h ctpack.h
audio.o carsound.o sound.o stage_sound.o: audio.h carsound.h sound.h drive.h stage_sound.h
stage_sound.o viewer.o: stage_sound.h crazyx_ref.h crazyx_obj.h
fx.o: fx.h ctpack.h
movie.o viewer.o: movie.h audio.h
window.o ui.o viewer.o: window.h window_data.h cabbie_data.h msg_data.h ui.h
tape.o viewer.o: tape.h tape_data.h tape_glue.h game_ref.h crazyx_ref.h
figure.o ui.o viewer.o: figure.h chars.h ctpack.h ui.h readahead.h
dest.o ui.o viewer.o: dest.h dest_data.h ui.h
ending.o viewer.o: ending.h ending_data.h ui.h progress.h save_ref.h game_ref.h
options.o viewer.o: options.h options_data.h ui.h progress.h
progress.o options.o viewer.o save.o save_ref.o: progress.h progress_data.h save_ref.h game_ref.h
game_ref.o: game_ref.h
rail_ref.o drive.o viewer.o: rail_ref.h traffic_ref.h
fly_ref.o sky_play.o viewer.o: fly_ref.h
sky_play.o viewer.o: sky_play.h crazyx_play.h crazyx_obj.h boat_ref.h traffic_ref.h
boat_ref.o viewer.o drive.o: boat_ref.h fly_ref.h traffic_ref.h
drive.o: drive_rail.h river_ref.h
viewer.o: rail_glue.h
rail_ref.o fly_ref.o boat_ref.o sky_play.o: KOS_CFLAGS += -O2 -fbuiltin
crazyx_cars.o drive.o: traffic_ref.h traffic_ref.c crazyx_rush.c crazyx_rush.h crazyx_rush_tab.h crazyx_cars.h crazyx_cars_tab.h
crazyx_ref.o viewer.o crazyx_obj.o: crazyx_ref.h crazyx_tab.h crazyx_obj.h game_ref.h
peds_ref.o props_ref.o: prp.h peds_ref.h props_ref.h
viewer.o drive.o: peds_ref.h props_ref.h prp.h
crazyx_play.o drive.o viewer.o: crazyx_play.h crazyx_obj.h
crazyx_play.o: KOS_CFLAGS += -fbuiltin
crazyx_obj.o: KOS_CFLAGS += -fbuiltin -fno-inline-functions   # sh-elf-gcc 13.2.0 stops with an internal error without the second one
crazyx_cars.o peds_ref.o props_ref.o passenger.o voice.o driver_ref.o pass_cam.o passenger_ref.o passenger_voice.o prp_ground.o: KOS_CFLAGS += -fbuiltin
drive.o: physics_col2.c hit_gen.c camera_gen.c col2.c col2.h drive.h
replay_ref.o drive.o viewer.o: replay_ref.h replay_glue.h drive_replay.h
passenger.o viewer.o voice.o: passenger.h voice.h passenger_ref.h chars.h audio.h
passenger_ref.o passenger_voice.o: passenger_ref.h passenger_tab.h passenger_vtab.h prp.h
driver_ref.o viewer.o: driver_ref.h driver_vtab.h passenger_ref.h
pass_cam.o viewer.o: pass_cam.h passenger_ref.h
