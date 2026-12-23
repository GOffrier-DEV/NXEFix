# Builds cdrip.xex from the user's checkout of lib360disc. See README.md.
# build.py [--lib360disc DIR] [--rebuild] [--timing]
#   --timing: for a test, not for a release: HDD:\cdrip.log gets the times of every track, the drive's speeds and the threads' use of their stacks
#   DIR: also from Lib360DiscRoot; default: lib360disc beside Prism
import glob, hashlib, os, re, shutil, struct, subprocess, sys, tarfile, urllib.request, zipfile
from concurrent.futures import ThreadPoolExecutor
VERSION = '1.0'                 # in the User-Agent: NXEfix/VERSION
OPUS = 'opus-1.6.1'             # from Xiph's own server, with the hash of its SHA256SUMS.txt
OPUS_URL = 'https://downloads.xiph.org/releases/opus/%s.tar.gz' % OPUS
OPUS_SHA256 = '6ffcb593207be92584df15b32466ed64bbec99109f007c82205f0194572411a1'
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'build', 'timing' if '--timing' in sys.argv else '').rstrip('\\')
RXDK = os.environ.get('RXDK360', r'C:\Program Files\RXDK-360').rstrip('\\')
XEDK = os.environ.get('XEDK', r'C:\Program Files (x86)\Microsoft Xbox 360 SDK').rstrip('\\')
CLANG = RXDK + r'\bin\clang\bin' + '\\'
INC = RXDK + r'\bin\clang\include' + '\\'

def option(name):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else None
ROOT = os.path.abspath(option('--lib360disc') or os.environ.get('Lib360DiscRoot') or os.path.join(HERE, '..', '..', '..', 'lib360disc'))

def run(args, **more):
    r = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', **more)
    if r.returncode or (r.stdout.strip() and 'warning' in r.stdout.lower()):
        print(r.stdout[-6000:])
    if r.returncode: sys.exit('failed: ' + os.path.basename(args[0]) + ' ' + str(args[-1]))
    return r.stdout

def newest(paths): return max(os.path.getmtime(p) for p in paths)

if not os.path.exists(ROOT + r'\include\lib360disc\cd_extract.h'): sys.exit('lib360disc not found: ' + ROOT)
if not os.path.exists(ROOT + r'\port\xbox360\opus\config.h') or 'DISC360_LOOKUP_SIMILAR' not in open(ROOT + r'\include\lib360disc\cd_lookup.h').read():
    sys.exit("This lib360disc hasn't all of NXEfix's changes yet: apply lib360disc.patch to " + ROOT)
if '--rebuild' in sys.argv: shutil.rmtree(OUT, ignore_errors=True)
os.makedirs(OUT + r'\obj', exist_ok=True)
# The objects go by the times of their sources. Those of another checkout can be older than the objects made from the last one
FROM = OUT + r'\obj\from.txt'
if not os.path.exists(FROM) or open(FROM, encoding='utf-8').read() != ROOT:
    for o in glob.glob(OUT + r'\obj\*.o'): os.remove(o)
    open(FROM, 'w', encoding='utf-8').write(ROOT)

# FFmpeg: its own small configuration, once, in WSL
FFMPEG = ROOT + r'\build\ffmpeg-rxdk-cd'
LIBS = [FFMPEG + r'\lib%s\lib%s.a' % (n, n) for n in ('avformat', 'avcodec', 'swresample', 'avutil')]
SCRIPT = [ROOT + r'\tools\configure-ffmpeg-rxdk.sh']
DONE = FFMPEG + r'\cdrip.done'         # after a build without an error
if not os.path.exists(DONE) or os.path.getmtime(DONE) < newest(SCRIPT):
    print('FFmpeg is built once, this takes some minutes ..')
    log = open(OUT + r'\ffmpeg.log', 'w')
    if subprocess.run(['wsl', '-e', 'bash', '-c', 'bash tools/configure-ffmpeg-rxdk.sh --cd-extract && make -C build/ffmpeg-rxdk-cd -j8'],
                      cwd=ROOT, stdout=log, stderr=log).returncode or not all(map(os.path.exists, LIBS)):
        sys.exit('FFmpeg: see ' + OUT + r'\ffmpeg.log')
    open(DONE, 'w').close()
SOURCE = glob.glob(FFMPEG + r'\source-*')[0]

# libopus: downloaded once, only its .c and .h files are used
opus = os.path.join(HERE, 'opus')
if not os.path.exists(os.path.join(opus, OPUS, 'COPYING')):
    os.makedirs(opus, exist_ok=True)
    package = os.path.join(opus, OPUS + '.tar.gz')
    if not os.path.exists(package):
        print('downloading ' + OPUS_URL)
        with urllib.request.urlopen(OPUS_URL, timeout=60) as r: data = r.read()
        open(package, 'wb').write(data)
    if hashlib.sha256(open(package, 'rb').read()).hexdigest() != OPUS_SHA256:
        os.remove(package)
        sys.exit('wrong SHA-256, removed: ' + package)
    with tarfile.open(package) as t: t.extractall(opus, filter='data')
OPUSDIR = os.path.join(opus, OPUS)
def opus_sources():
    for file, names in (('celt', ['CELT_SOURCES']), ('silk', ['SILK_SOURCES', 'SILK_SOURCES_FLOAT']), ('opus', ['OPUS_SOURCES', 'OPUS_SOURCES_FLOAT'])):
        text = open(os.path.join(OPUSDIR, file + '_sources.mk')).read().replace('\\\n', ' ')
        for name in names: yield from re.search(r'^%s\s*=(.*)$' % name, text, re.M)[1].split()

# No path of this machine in assertions, no debug information
COMMON = [CLANG + 'clang.exe', '--target=powerpc64-unknown-xbox360', '-c', '-O2', '-w', '-fshort-wchar', '-ffunction-sections', '-fdata-sections',
          '-fno-jump-tables', '-Wno-builtin-macro-redefined', '-D__FILE__=""', '-D__Picolibc__', '-D_GNU_SOURCE', '-DNDEBUG']
PICOLIBC = ['-isystem', INC + 'config', '-isystem', INC + 'picolibc', '-include', 'picolibc.h']
CXX = COMMON + ['-std=c++14', '-fno-exceptions', '-fno-rtti', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables', '-fno-threadsafe-statics',
    '-nostdinc++', '-isystem', INC + 'config', '-isystem', INC + 'libcxx', '-isystem', INC + 'libcxxabi', '-isystem', INC + 'picolibc',
    '-fms-extensions', '-fms-compatibility', '-fdeclspec', '-fms-compatibility-version=1920', '-D_INTPTR_T_DEFINED', '-D_UINTPTR_T_DEFINED',
    '-D__gnuc_va_list=__builtin_va_list', '-D_HAS_CHAR16_T_LANGUAGE_SUPPORT=1', '-D__STDC_WANT_LIB_EXT1__=1',
    '-DDECLSPEC_UUID(x)=__declspec(uuid(x))', '-D_MSC_FULL_VER=140050727', '-fdelayed-template-parsing', '-fwritable-strings', '-fno-autolink',
    '-D_WIN32=1', '-D_M_PPCBE=1', '-D_M_PPC=1', '-D_XBOX=1', '-DXBOX', '-D_XBOX_VER=200', '-D__export=', '-D_SIZE_T_DEFINED', '-D_XM_NO_INTRINSICS_',
    '-include', 'picolibc.h', '-include', 'stdint.h', '-include', '__stddef_max_align_t.h', '-include', HERE + r'\compat.h',
    '-isystem', RXDK + r'\include\xbox', '-I' + ROOT + r'\include', '-I' + ROOT + r'\deps\bearssl\inc', '-I' + SOURCE, '-I' + FFMPEG,
    '-I' + OPUSDIR + r'\include', '-DDISC360_LIBOPUS',
    '-DCDRIP_TIMING' if '--timing' in sys.argv else '-DDISC360_NO_CD_LOG', '-DDISC360_NO_LEGACY_LOOKUP', '-DDISC360_USER_AGENT="NXEfix/%s"' % VERSION]
BEARSSL = COMMON + ['-std=c11'] + PICOLIBC + ['-I' + ROOT + r'\deps\bearssl\inc', '-I' + ROOT + r'\deps\bearssl\src', '-DBR_64=0', '-DBR_USE_UNIX_TIME=0',
    '-DBR_USE_WIN32_TIME=0', '-DBR_USE_URANDOM=0', '-DBR_USE_GETENTROPY=0', '-DBR_RDRAND=0']

LIBOPUS = COMMON + ['-std=c11', '-fno-math-errno', '-fno-inline-functions', '-DHAVE_CONFIG_H', '-I' + ROOT + r'\port\xbox360\opus'] + PICOLIBC + [
    '-I' + os.path.join(OPUSDIR, d) for d in ('include', 'celt', 'silk', r'silk\float', 'src', '')]

jobs, objects, archive, opus_objects = [], [], [], []
headers = newest(glob.glob(HERE + r'\*.h') + glob.glob(ROOT + r'\include\lib360disc\*.h') + glob.glob(ROOT + r'\src\*.h') + [__file__])
for source in [HERE + r'\cdrip.cpp', HERE + r'\module.cpp'] + [ROOT + r'\src\%s.cpp' % n for n in ('CdRip', 'CdLookup', 'CdDiscId', 'Disc360CdExtract',
        'Disc360CdLookup', 'XboxOpticalDrive', 'Disc360Drive')]:
    # CdRip.cpp is lib360disc's, cdrip.cpp ours: one name for Windows
    o = OUT + r'\obj\%s%s.o' % ('nxe_' if source.startswith(HERE + '\\') else 'disc_', os.path.basename(source)[:-4])
    objects.append(o)
    if not os.path.exists(o) or os.path.getmtime(o) < max(headers, os.path.getmtime(source)): jobs.append(CXX + ['-o', o, source])
for source in glob.glob(ROOT + r'\deps\bearssl\src\**\*.c', recursive=True):
    o = OUT + r'\obj\br_%s.o' % os.path.relpath(source, ROOT + r'\deps\bearssl\src')[:-2].replace('\\', '_')
    archive.append(o)
    if not os.path.exists(o) or os.path.getmtime(o) < os.path.getmtime(source): jobs.append(BEARSSL + ['-o', o, source])
for name in opus_sources():
    source = os.path.join(OPUSDIR, name.replace('/', '\\'))
    o = OUT + r'\obj\op_%s.o' % name[:-2].replace('/', '_')
    opus_objects.append(o)
    if not os.path.exists(o) or os.path.getmtime(o) < os.path.getmtime(ROOT + r'\port\xbox360\opus\config.h'): jobs.append(LIBOPUS + ['-o', o, source])
with ThreadPoolExecutor(os.cpu_count()) as pool: list(pool.map(run, jobs))

def make_archive(name, members):
    path = OUT + '\\' + name
    if os.path.exists(path): os.remove(path)
    open(path + '.rsp', 'w').write('\n'.join('"' + m.replace('\\', '/') + '"' for m in members))
    run([CLANG + 'llvm-ar.exe', 'rcs', path, '@' + path + '.rsp'])
    return path
bearssl = make_archive('bearssl.a', archive)
libopus = make_archive('libopus.a', opus_objects)
# RXDK's libc.a is picolibc and, in the members named xbox_ and posix_, RXDK's own code under the GPL 3: only picolibc's are used
parts = OUT + r'\libc'
if not os.path.isdir(parts):
    os.makedirs(parts)
    run([CLANG + 'llvm-ar.exe', 'x', RXDK + r'\lib\xbox\libc.a'], cwd=parts)
picolibc = make_archive('picolibc.a', [p for p in glob.glob(parts + r'\*.o') if not os.path.basename(p).startswith(('xbox_', 'posix_'))])

run([CLANG + 'ld.lld.exe', '-r', '--gc-sections', '-e', 'CdRipMain', '-u', 'CdRipGetApi', '-Map', OUT + r'\elf.map', '-o', OUT + r'\cdrip.o'] + objects +
    ['--start-group'] + LIBS + [libopus, bearssl, picolibc, '--end-group'])

# RXDK's clang restores the stack wrongly after a block with an array of variable size: lwz rX,0(rY) / mr r1,rZ / stw rX,0(rY).
# The function then returns with data as its stack pointer. Nothing here may have that
def broken_restore(path):
    data = open(path, 'rb').read()
    words = struct.unpack('>%dI' % (len(data) // 4), data[:len(data) // 4 * 4])
    for i, w in enumerate(words):
        if w >> 26 == 32 and not w & 0xFFFF and w >> 16 & 31 > 1:
            after = words[i + 1:i + 13]
            if 36 << 26 | w & 0x3FF0000 in after and any(x >> 26 == 31 and x >> 1 & 0x3FF == 444 and x >> 16 & 31 == 1 and x >> 21 & 31 == x >> 11 & 31 for x in after): return True
    return False
bad = [os.path.basename(o) for o in objects + archive + opus_objects + LIBS if broken_restore(o)]
if bad: sys.exit('arrays of variable size on the stack, the compiler breaks them: ' + ' '.join(bad))
run([sys.executable, '-I', os.path.join(HERE, '..', 'codec', 'elf2coff.py'), OUT, OUT + r'\cdrip.o'])
bin = XEDK + r'\bin\win32' + '\\'
run([bin + 'link.exe', '/nologo', '/dll', '/XEX:NO', '/ENTRY:CdRipMain', '/DEF:' + HERE + r'\cdrip.def', '/NODEFAULTLIB', '/OPT:REF', '/OPT:ICF',
    '/ALIGN:128,4096', '/IGNORE:4089', '/PDBALTPATH:cdrip', '/MAP:' + OUT + r'\cdrip.map', '/OUT:' + OUT + r'\cdrip.exe', '/IMPLIB:' + OUT + r'\cdrip.lib',
    OUT + r'\cdrip.obj', 'xboxkrnl.lib', 'xapilib.lib', 'xnet.lib', 'libcmt.lib'], env=dict(os.environ, LIB=XEDK + r'\lib\xbox'))
run([bin + 'imagexex.exe', '/nologo', '/config:' + HERE + r'\xex.xml', '/out:' + OUT + r'\cdrip.xex', OUT + r'\cdrip.exe'])

# What must not be in a release
image = open(OUT + r'\cdrip.exe', 'rb').read()
if '--timing' in sys.argv: print('with its log: not for a release')
for word in (os.environ.get('USERNAME', ''), os.path.basename(os.path.expanduser('~')), ':\\Users', '.pdb', 'GOffrier', 'lib360disc\\', '/mnt/'):
    for form in (word.encode(), word.encode('utf-16be')):
        if word and re.search(re.escape(form), image, re.I): sys.exit('in the image: ' + word)
elf = open(OUT + r'\elf.map').read()
if re.search(r'(xbox|posix)_\w+\.o', elf): sys.exit('GPL parts of the runtime were linked')
symbols = {l.split()[1] for l in open(OUT + r'\cdrip.map', errors='replace') if re.match(r'\s*\d{4}:[0-9a-f]{8}\s+\S', l)}
stdio = symbols & set('fopen fopen_s freopen fdopen fclose fread fwrite fgets fgetc getc fputs fputc fseek fseeko ftell fflush setvbuf remove rename printf '
    'fprintf vprintf vfprintf vfscanf fscanf open close read write lseek stat fstat unlink _open _read _write _lseek _close _iob __iob_func stdin stdout stderr'.split())
if stdio: sys.exit('C stdio was linked: ' + ' '.join(sorted(stdio)))
info = run([bin + 'imagexex.exe', '/dump', OUT + r'\cdrip.xex'])
size = int(re.search(r'([0-9A-F]+) image size', info)[1], 16)
print('cdrip.xex: %d KB on disk, %d KB in memory' % (os.path.getsize(OUT + r'\cdrip.xex') // 1024, size // 1024))

if '--package' in sys.argv:
    release = OUT + r'\release'
    shutil.rmtree(release, ignore_errors=True)
    shutil.copytree(HERE + r'\licenses', release + r'\licenses')
    for file in (OUT + r'\cdrip.xex', HERE + r'\NOTICE.txt'): shutil.copy(file, release)
    # to link it again with another FFmpeg
    with zipfile.ZipFile(release + r'\cdrip-objects.zip', 'w', zipfile.ZIP_DEFLATED) as z:
        for file in objects + LIBS + [libopus, bearssl, picolibc, HERE + r'\build.py', HERE + r'\cdrip.def', HERE + r'\xex.xml', os.path.join(HERE, '..', 'codec', 'elf2coff.py')]:
            data = open(file, 'rb').read()
            if (os.environ.get('USERNAME') or '\0').encode() in data: sys.exit('user name in ' + file)
            z.writestr(os.path.basename(file), data)
    print('release: ' + release)
