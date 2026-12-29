#!/bin/sh
# Builds ../build/pengvin/libstreetnames.so on Linux and tries it with the stand-in for PengVIn (test.cpp).
#   ./build.sh                                             with g++ (runs on systems as new as yours)
#   CXX="python3 -m ziglang c++ -target x86_64-linux-gnu.2.31" ./build.sh    as released (pip install ziglang==0.17.1)
#   SAN="-fsanitize=address,undefined" ./build.sh          to look for mistakes
set -e
cd "$(dirname "$0")"
OUT=../build/pengvin
FLAGS="-std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers $SAN"
mkdir -p $OUT
${CXX:-g++} $FLAGS -fPIC -fvisibility=hidden -fno-exceptions -fno-rtti -fno-threadsafe-statics \
    -DFONT_DIR='"../third_party"' -DPENGVIN_DIR='"."' ${SAN:--s} -shared streetnames.cpp -o $OUT/libstreetnames.so -lm -lpthread
g++ $FLAGS -rdynamic test.cpp -o $OUT/test -ldl
for how in plain own broken; do
    rm -rf $OUT/mod && mkdir -p $OUT/mod $OUT/pictures
    own="../third_party/Yellowtail-Regular.ttf $how"
    [ $how != plain ] || own=
    echo "== $how"
    $OUT/test $OUT/libstreetnames.so $OUT/pictures $OUT/mod $own
done
