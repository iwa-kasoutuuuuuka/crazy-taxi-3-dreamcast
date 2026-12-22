cd ~/dc/kos/utils/dc-chain; grep -vE '^\s*#|^\s*$' Makefile.default.cfg; echo ----; grep -vE '^#' profiles/profile.stable.mk | head -40; ls scripts; grep -vE '^\s*#|^\s*$' ../../doc/environ.sh.sample
