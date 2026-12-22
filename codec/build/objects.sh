# Run from WSL after configure.sh: compiles mc.c and shim.c and converts everything to ../obj. usage: objects.sh <configured dir>
set -e; P=$(cd "$(dirname "$0")/.." && pwd); cd "$1"; top=$(cd .. && pwd)
OB="flacdec.o flacdata.o flacdsp.o flac.o opus/celt.o opus/dec.o opus/dec_celt.o opus/dsp.o opus/parse.o opus/pvq.o opus/rc.o opus/silk.o opus/tab.o opus/frame_duration_tab.o vorbis_data.o mathtables.o"
for f in mc shim; do ./rxdk-cc -std=c17 -O2 -w -I$top/src -I. -c $P/$f.c -o $f.o; done
python3 $P/elf2coff.py $P/obj mc.o shim.o $(for o in $OB; do echo libavcodec/$o; done) libavutil/log2_tab.o libavutil/float_scalarproduct.o libavutil/float_dsp.o
