#!/bin/sh
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq > /work/apt-update.log 2>&1
apt-get install -y -qq --no-install-recommends gcc make libc6-dev libpcre2-dev zlib1g-dev python3 > /work/apt-install.log 2>&1
cd /work/tree/src
./configure > /work/l1-configure.log 2>&1
make > /work/l1-make.log 2>&1
sha256sum tt++ > /work/l1-tt++.sha256
{ uname -a; cat /etc/os-release | head -4; gcc --version | head -1; ldd --version | head -1; dpkg -l libpcre2-8-0 zlib1g | tail -2; python3 --version; } > /work/l1-env.txt 2>&1
nm tt++ | grep -i malloc_trim > /work/l1-malloc_trim.txt || echo "no malloc_trim symbol" > /work/l1-malloc_trim.txt
./tt++ -V > /work/l1-version.txt 2>&1 || true
