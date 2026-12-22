#!/bin/bash
# Compiles the viewer in ~/dc/viewer and writes build/disc/viewer.elf
P="/mnt/g/Crazy Taxi 3"; . ~/dc/kos/environ.sh
mkdir -p ~/dc/viewer; cp "$P"/src/dc/viewer/* "$P"/src/dc/ctpack.h "$P"/src/dc/render_opt/{citydraw.c,citydraw.h,ctpack2.h} "$P"/src/dc/col2.[ch] "$P"/src/dc/{chars,ride,rumble,bigscreen,scenery,audio,carsound,fx,crash,ui,movie,options,ending,progress,passenger,voice}.[ch] "$P"/src/dc/{options_data.h,ending_data.h,progress_data.h,save.c} "$P"/src/dc/{ui_data,pass_hold}.h "$P"/src/reference/{replay_ref,passenger_ref,driver_ref,pass_cam,game_ref,crazyx_ref,crazyx_rush,crazyx_cars,crazyx_obj,save_ref,traffic_ref,peds_ref,props_ref}.[ch] "$P"/src/reference/{replay_glue,passenger_tab,passenger_vtab,driver_vtab,prp,crazyx_tab,crazyx_rush_tab,crazyx_cars_tab}.h "$P"/src/reference/{passenger_voice,prp_ground}.c ~/dc/viewer/; sed -i 's#"../reference/#"#' ~/dc/viewer/{passenger,voice}.[ch]; cd ~/dc/viewer
make 2>&1 | grep -v '^kos-cc' ; [ viewer.elf -nt viewer.c ] || exit 1
sh-elf-size viewer.elf 2>/dev/null || ~/dc/sh-elf/bin/sh-elf-size viewer.elf; cp viewer.elf "$P/build/disc/"
