"""Exercise the real C emitters and NVRTC. Run from an MSVC developer shell.

python tests/gpu_codegen/test_double_literals.py --nvrtc <nvrtc.dll> --output <new-dir>
Use --source <old-msxgpu.c> for a red run against an unfixed source snapshot.
"""
import argparse
import ast
import ctypes
import json
import math
import os
from pathlib import Path
import subprocess


HARNESS = r'''
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <float.h>
#include <math.h>
#include "msxtypes.h"
#define GPU_MAX_STACK 128
MSXproject MSX;
typedef struct { char *value; char *deriv; } GpuExprPair;
'''
MAIN = r'''
static void emit(FILE *f, int id, MathExpr *expr) {
    char *v = emitCudaExprValue(expr, 0);
    GpuExprPair p;
    if (!v || emitCudaExprPair(expr, 1, 0, &p)) exit(2);
    fprintf(f, "__device__ double v%d(double *c){return %s;}\n", id, v);
    fprintf(f, "__device__ double p%d(double *c){return %s;}\n", id, p.value);
    fprintf(f, "__device__ double d%d(double *c){return %s;}\n", id, p.deriv);
    free(v); free(p.value); free(p.deriv);
}
int main(int argc, char **argv) {
    double values[] = {0.0, -0.0, 1.0, 10.0, -14.0, 0.1, 1e-14,
                       1e-300, DBL_MIN, DBL_MAX, 4.9406564584124654e-324};
    MathExpr n[5] = {0};
    FILE *f = fopen(argv[1], "a");
    int i, bad = 0;
    if (!f) return 2;
    MSX.Nobjects[SPECIES] = 1;
    for (i = 0; i < sizeof(values)/sizeof(values[0]); ++i) {
        char *v; double back; GpuExprPair p;
        n[0].opcode = 7; n[0].fvalue = values[i];
        v = emitCudaExprValue(n, 0);
        if (!v || emitCudaExprPair(n, 1, 0, &p)) return 2;
        back = strtod(v, NULL);
        if (memcmp(&back, &values[i], sizeof(double)) || strcmp(v, p.value) ||
            !(strchr(v, '.') || strchr(v, 'e') || strchr(v, 'E'))) ++bad;
        free(v); free(p.value); free(p.deriv);
    }
    /* RPN: 10 ^ (-14), 10 ^ (-10), log(10), 1/298, 10^c[1]. */
    n[0].opcode = 7; n[0].fvalue = 10; n[0].next = n+1;
    n[1].opcode = 7; n[1].fvalue = 14; n[1].next = n+2;
    n[2].opcode = 9; n[2].next = n+3; n[3].opcode = 31;
    emit(f, 0, n); n[1].fvalue = 10; emit(f, 1, n);
    n[1].opcode = 17; n[1].next = NULL; emit(f, 2, n);
    n[0].fvalue = 1; n[1].opcode = 7; n[1].fvalue = 298;
    n[1].next = n+2; n[2].opcode = 6; n[2].next = NULL; emit(f, 3, n);
    n[0].fvalue = 10; n[1].opcode = 8; n[1].ivar = 1;
    n[2].opcode = 31; emit(f, 4, n);
    n[2].next = n+3; n[3].opcode = 7; n[3].fvalue = 298;
    n[3].next = n+4; n[4].opcode = 6; emit(f, 5, n);
    fclose(f);
    printf("%d\n", bad);
    return 0;
}
'''


def run(args, cwd):
    p = subprocess.run(args, cwd=str(cwd), stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT)
    if p.returncode:
        raise RuntimeError(p.stdout.decode(errors='replace'))
    return p.stdout.decode(errors='replace')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--source', type=Path, default=Path(__file__).resolve().parents[2] / 'src/solver/msxgpu.c')
    ap.add_argument('--nvrtc', required=True, type=Path)
    ap.add_argument('--output', required=True, type=Path)
    args = ap.parse_args()
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    source = args.source.resolve()
    text = source.read_text(encoding='utf-8')
    # Extract actual implementations, without rewriting their format strings.
    last = text[text.index('static int lastIndex('):text.index('static void setGpuError(')]
    emitters = text[text.index('static char *gpuStrDup('):text.index('static int appendSpecializedEvalProg(')]
    (out / 'emitter.c').write_text(HARNESS + last + emitters + MAIN, encoding='utf-8')
    common = ['cl', '/nologo', '/O2', '/D_CRT_SECURE_NO_WARNINGS', '/I' + str(source.parent)]
    (out / 'emitter_build.log').write_text(run(common + ['emitter.c', '/Fe:emitter.exe'], out))
    helpers = ''.join(ast.literal_eval(line) for line in text.splitlines()
                      if any(line.startswith('"__device__ double ' + name + '(')
                             for name in ('d_pow', 'd_safe_mul', 'd_sgn', 'd_step')))
    cuda = out / 'generated.cu'
    cuda.write_text(helpers, encoding='utf-8')
    bad = int(run([str(out / 'emitter.exe'), str(cuda)], out).strip())
    dll_dir = os.add_dll_directory(str(args.nvrtc.resolve().parent))
    lib = ctypes.CDLL(str(args.nvrtc.resolve()))
    lib.nvrtcCreateProgram.argtypes = [ctypes.POINTER(ctypes.c_void_p), ctypes.c_char_p,
        ctypes.c_char_p, ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p]
    lib.nvrtcCompileProgram.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.POINTER(ctypes.c_char_p)]
    lib.nvrtcGetProgramLogSize.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_size_t)]
    lib.nvrtcGetProgramLog.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    lib.nvrtcDestroyProgram.argtypes = [ctypes.POINTER(ctypes.c_void_p)]
    prog = ctypes.c_void_p()
    assert lib.nvrtcCreateProgram(ctypes.byref(prog), cuda.read_bytes(), b'generated.cu', 0, None, None) == 0
    try:
        opts = (ctypes.c_char_p * 1)(b'--std=c++11')
        rc = lib.nvrtcCompileProgram(prog, 1, opts)
        size = ctypes.c_size_t()
        assert lib.nvrtcGetProgramLogSize(prog, ctypes.byref(size)) == 0
        log = ctypes.create_string_buffer(size.value or 1)
        assert lib.nvrtcGetProgramLog(prog, log) == 0
        (out / 'nvrtc.log').write_bytes(log.value)
    finally:
        lib.nvrtcDestroyProgram(ctypes.byref(prog))
        dll_dir.close()
    report = dict(source=str(source), literal_cases=11, bad_literals=bad, nvrtc_result=rc)
    (out / 'result.json').write_text(json.dumps(report, indent=2))
    assert rc == 0 and bad == 0, report
    # Evaluate exactly the emitted expressions with the host double math API.
    host = '#include <stdio.h>\n#include <math.h>\n#define __device__\n' + cuda.read_text()
    host += 'int main(void){double c[2]={0,2};\n'
    for i in range(6):
        host += ('printf("%.17g %.17g %.17g\\n",v' + str(i) +
                 '(c),p' + str(i) + '(c),d' + str(i) + '(c));\n')
    (out / 'evaluate.c').write_text(host + 'return 0;}\n')
    (out / 'evaluate_build.log').write_text(run(common + ['evaluate.c', '/Fe:evaluate.exe'], out))
    actual = [list(map(float, row.split())) for row in run([str(out / 'evaluate.exe')], out).splitlines()]
    expected = [(1e-14, 0), (1e-10, 0), (math.log(10), 0), (1 / 298, 0),
                (100, 100 * math.log(10)), (100 / 298, 100 * math.log(10) / 298)]
    for (v, p, d), (ev, ed) in zip(actual, expected):
        assert math.isclose(v, ev, rel_tol=2e-15) and v == p
        assert math.isclose(d, ed, rel_tol=2e-15, abs_tol=1e-300)
    assert len(actual) == len(expected)
    report.update(status='PASS', expression_cases=6, actual=actual)
    (out / 'result.json').write_text(json.dumps(report, indent=2))
    print(json.dumps(report))


if __name__ == '__main__':
    main()
