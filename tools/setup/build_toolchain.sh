#!/bin/bash
# Builds the sh-elf toolchain under ~/dc (no root needed). Log: ~/dc/toolchain.log
set -e
# Info manuals are not needed: stand-in makeinfo that only creates the requested output file
mkdir -p ~/dc/hostbin
cat > ~/dc/hostbin/makeinfo <<'M'
#!/bin/sh
[ "$1" = --version ] && { echo "makeinfo (GNU texinfo) 6.8"; exit 0; }
while [ $# -gt 0 ]; do case "$1" in -o) shift; : > "$1";; --output=*) : > "${1#*=}";; esac; shift; done
exit 0
M
chmod +x ~/dc/hostbin/makeinfo; export PATH=~/dc/hostbin:$PATH
cd ~/dc/kos/utils/dc-chain
sed -e "s#/opt/toolchains/dc#$HOME/dc#" -e 's/^makejobs=.*/makejobs=16/' -e 's/^enable_objc=.*/enable_objc=0/' -e 's/^enable_objcpp=.*/enable_objcpp=0/' Makefile.default.cfg > Makefile.cfg
grep -q '^use_custom_dependencies' Makefile.cfg || echo 'use_custom_dependencies=1' >> Makefile.cfg
grep -rn 'use_custom_dependencies' Makefile* scripts/*.mk | head -8; grep -E '^(sh_|arm_|make|use|enable)' Makefile.cfg
nice -n 10 make build-sh4 > ~/dc/toolchain.log 2>&1 && echo BUILD_OK || { echo BUILD_FAIL; grep -nE '\*\*\* \[|: error' logs/*.log | head; exit 1; }
~/dc/sh-elf/bin/sh-elf-gcc --version | head -1
