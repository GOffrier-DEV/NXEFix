# Run from WSL after configure.sh: compiles mc.c and shim.c and converts everything to ../obj. usage: objects.sh <configured dir>
set -e; P=$(cd "$(dirname "$0")/.." && pwd); cd "$1"; top=$(cd .. && pwd)
OB="flacdec.o flacdata.o flacdsp.o flac.o opus/celt.o opus/dec.o opus/dec_celt.o opus/dsp.o opus/parse.o opus/pvq.o opus/rc.o opus/silk.o opus/tab.o opus/frame_duration_tab.o vorbis_data.o mathtables.o"
for f in "mc -Os" "shim -O2"; do set -- $f; ./rxdk-cc -std=c17 $2 -w -I$top/src -I. -c $P/$1.c -o $1.o; done
# for size: two pages less, and no loop of them does much of the work (silk: speech at low rates only)
for f in dec_celt silk celt; do ./rxdk-cc -std=c17 -Os -w -DHAVE_AV_CONFIG_H -D_ISOC11_SOURCE -fomit-frame-pointer -fno-math-errno -fno-signed-zeros -I$top/src -I. -c $top/src/libavcodec/opus/$f.c -o libavcodec/opus/$f.o; done
python3 $P/elf2coff.py $P/obj mc.o shim.o $(for o in $OB; do echo libavcodec/$o; done) libavutil/log2_tab.o libavutil/float_scalarproduct.o libavutil/float_dsp.o
