#!/bin/bash
# dump every 15th frame of the default AC drive around the plaza
P="/mnt/g/Crazy Taxi 3"; cd ~/dc/hostview; mkdir -p dh "$P/build/hole"; cp -u "$P"/build/data/{ac.*,car.pak} dh/; timeout 60 ./vh2 dh "$P/build/hole" ac 750 15 | awk '/pending/{n++; if(n>19&&n<26) print}' | grep -o "seg.*"
