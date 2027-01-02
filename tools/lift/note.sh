#!/bin/bash
# note.sh <folder with powerpc64-ps3-elf-as>: note.S as words for the converter (note.inc)
cd "$(dirname "$0")"; T=$(mktemp -d); "$1/powerpc64-ps3-elf-as" -a64 -mregnames -mcell -maltivec -o $T/o note.S || exit 1
"$1/powerpc64-ps3-elf-objcopy" -O binary -j .text $T/o $T/b
python3 -I -c "
import struct,sys; b=open(sys.argv[1],'rb').read(); print('// made of note.S by note.sh'); print('static const uint32_t NOTE_CODE[] = {%s};' % ', '.join('0x%08Xu' % w for w in struct.unpack('>%dI' % (len(b)//4), b)))" $T/b > note.inc; "$1/powerpc64-ps3-elf-objdump" -d $T/o | tail -n +7
