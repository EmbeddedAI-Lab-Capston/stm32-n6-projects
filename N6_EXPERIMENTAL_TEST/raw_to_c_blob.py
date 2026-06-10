"""Convert ATON raw weight blob to C array source + header.
Usage: python raw_to_c_blob.py <input.raw> <pool_name> <output_dir>
  pool_name: e.g. AXISRAM5  -> generates npu_weights_blob_axisram5.{c,h}
  output_dir: dir to place .c (and Inc/ for .h)
The header defines NPU_WEIGHTS_<POOL>_BASE/_SIZE; the .c implements load().
Base addresses are pool-specific (AXISRAM4=0x34270000, AXISRAM5=0x342E0000, AXISRAM6=0x34350000).
"""
import os, sys

POOL_BASE = {
    'AXISRAM3': 0x34200000,
    'AXISRAM4': 0x34270000,
    'AXISRAM5': 0x342E0000,
    'AXISRAM6': 0x34350000,
}

def main():
    if len(sys.argv) < 4:
        print(__doc__); sys.exit(2)
    raw_path, pool_name, out_dir = sys.argv[1], sys.argv[2].upper(), sys.argv[3]
    if pool_name not in POOL_BASE:
        print(f"unknown pool {pool_name}; pick from {list(POOL_BASE)}"); sys.exit(2)
    with open(raw_path, 'rb') as f:
        data = f.read()
    sz = len(data)
    base = POOL_BASE[pool_name]
    suffix = pool_name.lower()
    SUFFIX = pool_name.upper()

    src_dir = os.path.join(out_dir, 'Core', 'Src')
    inc_dir = os.path.join(out_dir, 'Core', 'Inc')
    os.makedirs(src_dir, exist_ok=True)
    os.makedirs(inc_dir, exist_ok=True)

    h_path = os.path.join(inc_dir, f'npu_weights_blob_{suffix}.h')
    c_path = os.path.join(src_dir, f'npu_weights_blob_{suffix}.c')

    h_body = f"""#ifndef NPU_WEIGHTS_BLOB_{SUFFIX}_H
#define NPU_WEIGHTS_BLOB_{SUFFIX}_H
#include <stdint.h>
#define NPU_WEIGHTS_{SUFFIX}_BASE   0x{base:08X}UL
#define NPU_WEIGHTS_{SUFFIX}_SIZE   {sz}U
extern const uint8_t npu_weights_{suffix}[NPU_WEIGHTS_{SUFFIX}_SIZE];
void npu_weights_{suffix}_load(void);
#endif
"""
    with open(h_path, 'w') as f:
        f.write(h_body)

    c_head = f"""/* AUTO-GENERATED from {os.path.basename(raw_path)} ({sz} bytes, pool={pool_name}) */
#include <stdint.h>
#include <string.h>
#include "npu_weights_blob_{suffix}.h"
#include "mcu_cache.h"

void npu_weights_{suffix}_load(void) {{
    memcpy((void *)NPU_WEIGHTS_{SUFFIX}_BASE, npu_weights_{suffix}, NPU_WEIGHTS_{SUFFIX}_SIZE);
    const uint32_t start = (uint32_t)NPU_WEIGHTS_{SUFFIX}_BASE;
    const uint32_t end   = start + ((NPU_WEIGHTS_{SUFFIX}_SIZE + 31U) & ~31U);
    mcu_cache_clean_range(start, end);
    __asm volatile ("dsb" ::: "memory");
}}

const uint8_t npu_weights_{suffix}[NPU_WEIGHTS_{SUFFIX}_SIZE] __attribute__((aligned(32))) = {{
"""
    rows = []
    for i in range(0, sz, 16):
        row = ','.join(f"0x{b:02x}" for b in data[i:i+16])
        rows.append('    ' + row + ',')
    c_tail = '\n'.join(rows) + '\n};\n'
    with open(c_path, 'w') as f:
        f.write(c_head + c_tail)

    print(f"wrote {h_path}")
    print(f"wrote {c_path}")
    print(f"size={sz} base=0x{base:08X} pool={pool_name}")

if __name__ == '__main__':
    main()
