#!/usr/bin/env bash
# Build the display probe once its C source and iOS 6.1 SDK are available.
set -euo pipefail

if [[ $# != 3 ]]; then
    echo "usage: $0 source.c iPhoneOS6.1.sdk output" >&2
    exit 2
fi
: "${ARMV7_AS_CLANG:?set the pinned Clang path used to assemble ARMv7 Mach-O}"
: "${ARMV7_LD64:?set the pinned ld64 path with iOS ARMv7 support}"

source=$1
sdk=$2
output=$3
test -f "$source"
test -d "$sdk"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/j7-iomfb-client.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

# Keep the C probe freestanding. Its entry point is main and its only
# external functions are the two local assembly wrappers defined below.
zig cc -target arm-freestanding-eabi -mcpu=cortex_a8 -O2 -g0 \
    -ffreestanding -fno-builtin -fno-stack-protector \
    -Xclang -triple -Xclang armv7-apple-ios6.1 \
    -S "$source" -o "$tmp/client.s"

cat > "$tmp/imports.s" <<'ASM'
.section __TEXT,__text,regular,pure_instructions
.arm
.p2align 2
.globl _probe_dlopen
_probe_dlopen:
    ldr ip, Ldlopen_address
Ldlopen_add:
    add ip, pc, ip
    ldr ip, [ip]
    bx ip
Ldlopen_address:
    .long Ldlopen_pointer - (Ldlopen_add + 8)

.globl _probe_dlsym
_probe_dlsym:
    ldr ip, Ldlsym_address
Ldlsym_add:
    add ip, pc, ip
    ldr ip, [ip]
    bx ip
Ldlsym_address:
    .long Ldlsym_pointer - (Ldlsym_add + 8)

.non_lazy_symbol_pointer
.p2align 2
Ldlopen_pointer:
    .indirect_symbol _dlopen
    .long 0
Ldlsym_pointer:
    .indirect_symbol _dlsym
    .long 0
ASM

"$ARMV7_AS_CLANG" -target armv7-apple-ios6.1 -c "$tmp/client.s" -o "$tmp/client.o"
"$ARMV7_AS_CLANG" -target armv7-apple-ios6.1 -c "$tmp/imports.s" -o "$tmp/imports.o"
"$ARMV7_LD64" -arch armv7 -ios_version_min 6.1 -syslibroot "$sdk" \
    -no_pie -e _main "$tmp/client.o" "$tmp/imports.o" -lSystem -o "$tmp/client"

codesign --force --sign - "$tmp/client"
codesign --verify --strict "$tmp/client"
python3 - "$tmp/client" <<'PY'
import pathlib
import struct
import sys

binary = pathlib.Path(sys.argv[1]).read_bytes()
magic, cpu, subtype, kind, ncmds, command_bytes, _ = struct.unpack_from("<7I", binary)
assert (magic, cpu, subtype & 0x00ffffff, kind) == (0xfeedface, 12, 9, 2)
offset = 28
libraries = []
dylinker = None
version = None
entry = None
symbols = None
for _ in range(ncmds):
    command, size = struct.unpack_from("<II", binary, offset)
    assert size >= 8 and offset + size <= 28 + command_bytes
    if command in (0xc, 0xe, 0x80000018, 0x8000001f, 0x80000023):
        start = offset + struct.unpack_from("<I", binary, offset + 8)[0]
        name = binary[start:binary.index(b"\0", start, offset + size)].decode()
        if command == 0xe:
            dylinker = name
        else:
            libraries.append(name)
    elif command == 0x25:
        version = struct.unpack_from("<I", binary, offset + 8)[0]
    elif command == 0x80000028:
        entry = struct.unpack_from("<Q", binary, offset + 8)[0]
    elif command == 2:
        symbols = struct.unpack_from("<4I", binary, offset + 8)
    offset += size

assert dylinker == "/usr/lib/dyld" and libraries == ["/usr/lib/libSystem.B.dylib"]
assert version == 0x60100 and entry is not None and 0 < entry < len(binary)
symoff, nsyms, stroff, strsize = symbols
imports = set()
for i in range(nsyms):
    index, kind, _, _, _ = struct.unpack_from("<IBBHI", binary, symoff + i * 12)
    if kind == 1:  # N_UNDF | N_EXT
        assert index < strsize
        start = stroff + index
        imports.add(binary[start:binary.index(b"\0", start, stroff + strsize)])
assert imports == {b"_dlopen", b"_dlsym"}, imports
print("Verified ARMv7 iOS 6.1 executable, LC_MAIN and two libSystem imports")
PY
cp "$tmp/client" "$output"
