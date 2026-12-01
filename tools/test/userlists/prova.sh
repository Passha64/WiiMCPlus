# compila e prova browser/userlists.cpp sul PC (le intestazioni finte della
# Wii sono quelle del simulatore)
H=$(cd "$(dirname "$0")" && pwd)
S=$H/../../../source
D=$(mktemp -d)
gcc -c -I"$S" -o "$D/safesave.o" "$S/utils/safesave.c" && gcc -c -I"$S" -o "$D/natsort.o" "$S/utils/natsort.c" &&
g++ -std=gnu++17 -I"$H/../../sim/include" -I"$S" -I"$S/browser" -I"$S/main" -I"$S/external" -I"$S/utils" $(pkg-config --cflags freetype2 libpng) -o "$D/prova" "$H/prova.cpp" "$S/browser/userlists.cpp" "$D/safesave.o" "$D/natsort.o" && "$D/prova" "$D"
