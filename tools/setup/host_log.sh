#!/bin/bash
# Drive summary from the last host_viewer.sh run
cd ~/dc/hostview; for c in ac lv sa; do echo "== $c"; grep pending $c.log | awk 'NR%5==1' | sed 's/.*tri//' | cut -c1-190; done
