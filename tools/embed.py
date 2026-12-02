#!/usr/bin/env python3
# tools/embed.py — incrusta un binario como array C: embed.py <in> <out.h> [nombre]
import sys
data = open(sys.argv[1], "rb").read()
name = sys.argv[3] if len(sys.argv) > 3 else "g_res"
with open(sys.argv[2], "w") as f:
    f.write("#pragma once\n#include <cstddef>\n")
    f.write(f"static const unsigned char {name}[] = {{")
    f.write(",".join(str(b) for b in data))
    f.write("};\n")
    f.write(f"static const unsigned {name}_len = sizeof({name});\n")
