"""H5 verification: feed KWS_N6_FINAL test vectors directly to .tflite via TF Lite Python.
If TFlite reference output matches expected_argmax for all 6 -> test vectors are correct,
  meaning the on-device 2/6 fail is a STEdgeAI 4.0.0 numerical bug.
If reference output mismatches -> test vectors were generated incorrectly (different model).
"""
import re
import sys
import numpy as np
import tensorflow as tf

TFLITE = r"d:\kodlama\Stm32Workplace\KWS_Ses_H7\models\kws_tcresnet_direct_int8.tflite"
VECTORS_H = r"d:\kodlama\Stm32Workplace\kws_npu_test_vectors.h"
LABELS = ["yes","no","up","down","left","right","on","off","stop","go","_unknown_","_silence_"]
EXPECTED = [0, 3, 4, 8, 9, 10]

def parse_test_inputs(path):
    """Parse 6 int8 arrays of shape [101][40] from C header."""
    txt = open(path).read()
    vectors = []
    for k in range(6):
        # match 'static const int8_t test_input_K[101][40] = { ...numbers... };'
        pat = rf"test_input_{k}\s*\[\s*101\s*\]\s*\[\s*40\s*\]\s*=\s*\{{(.*?)\}}\s*;"
        m = re.search(pat, txt, re.DOTALL)
        if not m:
            raise RuntimeError(f"test_input_{k} not found")
        body = m.group(1)
        nums = re.findall(r"-?\d+", body)
        arr = np.array([int(x) for x in nums], dtype=np.int8)
        if arr.size != 101 * 40:
            raise RuntimeError(f"test_input_{k} has {arr.size} ints, expected {101*40}")
        vectors.append(arr.reshape(101, 40))
    return vectors

def main():
    print(f"Loading: {TFLITE}")
    interp = tf.lite.Interpreter(model_path=TFLITE)
    interp.allocate_tensors()
    in_d = interp.get_input_details()[0]
    out_d = interp.get_output_details()[0]
    print(f"Input  shape={in_d['shape']} dtype={in_d['dtype']} quant={in_d['quantization']}")
    print(f"Output shape={out_d['shape']} dtype={out_d['dtype']} quant={out_d['quantization']}")

    in_scale, in_zp = in_d['quantization']
    out_scale, out_zp = out_d['quantization']
    print(f"TFlite IN  scale={in_scale} zp={in_zp}  | hex(scale)=0x{np.float32(in_scale).view(np.uint32):08x}")
    print(f"TFlite OUT scale={out_scale} zp={out_zp}  | hex(scale)=0x{np.float32(out_scale).view(np.uint32):08x}")

    print(f"\nParsing test vectors from {VECTORS_H}")
    vectors = parse_test_inputs(VECTORS_H)
    print(f"Parsed {len(vectors)} vectors, each {vectors[0].shape}\n")

    print("=== TFlite reference inference ===")
    pass_cnt = 0
    for k, mel in enumerate(vectors):
        # Try multiple reshapes - model expects [1, 101, 40] or [1, 101, 40, 1]?
        target_shape = tuple(in_d['shape'])
        # Flatten then reshape to target
        x = mel.flatten().reshape(target_shape)
        interp.set_tensor(in_d['index'], x)
        interp.invoke()
        out = interp.get_tensor(out_d['index'])
        out_flat = out.flatten()
        am = int(np.argmax(out_flat))
        ok = (am == EXPECTED[k])
        if ok: pass_cnt += 1
        # print top 3
        top3 = np.argsort(-out_flat)[:3]
        topstr = ", ".join(f"{LABELS[i]}({out_flat[i]})" for i in top3)
        print(f"T{k}: input first 4=[{mel[0,0]},{mel[0,1]},{mel[0,2]},{mel[0,3]}]")
        print(f"     argmax={am} ({LABELS[am]})  expected={EXPECTED[k]} ({LABELS[EXPECTED[k]]})  {'PASS' if ok else 'FAIL'}")
        print(f"     top3: {topstr}")
        print(f"     out[12]={list(out_flat)}")
        print()
    print(f"=== SUMMARY: {pass_cnt}/6 PASS ===")
    return 0 if pass_cnt == 6 else 1

if __name__ == "__main__":
    sys.exit(main())
