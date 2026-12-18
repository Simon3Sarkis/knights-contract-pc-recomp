"""Print printable strings (>= N chars) with their guest address: strings.py <bin> [N] [base hex]"""
import re, sys
d = open(sys.argv[1], 'rb').read(); n = int(sys.argv[2]) if len(sys.argv) > 2 else 5
base = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x82000000
for m in re.finditer(rb'[\x20-\x7e]{%d,}' % n, d):
    print(f"{base + m.start():08X} {m.group().decode()}")
