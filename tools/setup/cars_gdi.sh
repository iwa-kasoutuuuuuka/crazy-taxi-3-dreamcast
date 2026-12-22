#!/bin/bash
# after all_gdi.sh: one image per player car (cara..carl, Crazy X 1-J, self-driving), to look at each car
for c in a b c d e f g h i j k l; do bash "/mnt/g/Crazy Taxi 3/tools/setup/build_gdi.sh" car$c x3$c || exit 1; done
