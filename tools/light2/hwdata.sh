#!/bin/bash
# WSL: hw.sh が読むデータ(音の入った ~/dc/hw/data の上に、regress.sh の新旧のデータを重ねる)
cd ~/dc/work_look || exit 1; rm -rf hwdata_
for k in base new both; do rm -rf hwdata_$k; cp -al ~/dc/hw/data hwdata_$k; cp --remove-destination data_$k/* hwdata_$k/; ls hwdata_$k | wc -l; done
