#!/usr/bin/env bash
# usage: cfg-rx.sh dir extra-configure-args
set -euo pipefail
cd "$(dirname "$0")"; top=$PWD; . ./common.sh
d=$1; shift; mkdir -p $d; cd $d
sdk='/mnt/c/Program Files/RXDK-360'
printf 'sdk=%q\n' "$sdk" > rxdk-env
printf '#include "config.h"\n#undef HAVE_STRERROR_R\n#define HAVE_STRERROR_R 0\n' > rxdk-error-config.h
export TMPDIR=.
cat > rxdk-cc <<'EOS'
#!/usr/bin/env bash
source ./rxdk-env
args=(); depfile=; previous=
for arg in "$@"; do
  [[ $previous == -MF ]] && depfile=$arg
  previous=$arg
  case "$arg" in
    */libavutil/error.c) args+=(-include rxdk-error-config.h);;
    */libswresample/rematrix.c) args+=(-O0);;
  esac
  case "$arg" in /*) arg=$(wslpath -w "$arg");; -I/*) arg="-I$(wslpath -w "${arg#-I}")";; esac
  args+=("$arg")
done
inc=$(wslpath -w "$sdk/bin/clang/include")
"$sdk/bin/clang/bin/clang.exe" --target=powerpc64-unknown-xbox360 -fshort-wchar -ffunction-sections -fdata-sections \
 -D__Picolibc__ -D_GNU_SOURCE -isystem "$inc/config" -isystem "$inc/picolibc" -include picolibc.h -include stdlib.h "${args[@]}" || exit $?
if [[ -n $depfile && -f $depfile ]]; then rm -f "$depfile"; fi
exit 0
EOS
cat > rxdk-ld <<'EOS'
#!/usr/bin/env bash
source ./rxdk-env
args=(); for a in "$@"; do [[ $a == -lm ]] || args+=("$a"); done
exec "$sdk/bin/clang/bin/ld.lld.exe" -e main --gc-sections "${args[@]}" --start-group "$(wslpath -w "$sdk/lib/xbox/libc.a")" \
 "$(wslpath -w "$sdk/lib/xbox/xapilib.a")" rxdk-helpers.a kernel_import.a --end-group
EOS
printf '#!/usr/bin/env bash\nsource ./rxdk-env\nexec "$sdk/bin/clang/bin/llvm-ar.exe" "$@"\n' > rxdk-ar
chmod +x rxdk-*
"$sdk/bin/clang/bin/clang.exe" --target=powerpc64-unknown-xbox360 -c "$(wslpath -w "$sdk/lib/xbox/kernel_import.s")" -o kernel_import.o
./rxdk-ar rcs kernel_import.a kernel_import.o
./rxdk-ar x "$(wslpath -w "$sdk/lib/xbox/libcMT.a")" crtfpr.o crtgpr.o crtvmx.o chkstk.o u64tod.o
./rxdk-ar rcs rxdk-helpers.a crtfpr.o crtgpr.o crtvmx.o chkstk.o u64tod.o
"$top/src/configure" --arch=ppc64 --target-os=none --enable-cross-compile --cc=./rxdk-cc --cxx=./rxdk-cc --ld=./rxdk-ld --ar=./rxdk-ar --ranlib=true --nm=nm --host-cc=gcc $COMP "$@"
make -j5
