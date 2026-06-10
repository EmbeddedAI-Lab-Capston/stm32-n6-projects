"""Run DS-CNN .tflite with same 6 mel test vectors. Output is reference."""
import re, sys
import numpy as np
import tensorflow as tf

TFLITE = r"d:\kodlama\Stm32Workplace\KWS_Ses_H7\models\kws_dscnn_direct_int8.tflite"
VECTORS_H = r"d:\kodlama\Stm32Workplace\kws_npu_test_vectors.h"
LABELS = ["yes","no","up","down","left","right","on","off","stop","go","_unknown_","_silence_"]
EXPECTED_TCRESNET = [0, 3, 4, 8, 9, 10]

def parse(path):
    txt = open(path).read()
    out = []
    for k in range(6):
        m = re.search(rf"test_input_{k}\s*\[\s*101\s*\]\s*\[\s*40\s*\]\s*=\s*\{{(.*?)\}}\s*;", txt, re.DOTALL)
        nums = re.findall(r"-?\d+", m.group(1))
        out.append(np.array([int(x) for x in nums], dtype=np.int8).reshape(101, 40))
    return out

interp = tf.lite.Interpreter(model_path=TFLITE)
interp.allocate_tensors()
in_d = interp.get_input_details()[0]
out_d = interp.get_output_details()[0]
print(f"DS-CNN Input  shape={in_d['shape']} dtype={in_d['dtype']} quant={in_d['quantization']}")
print(f"DS-CNN Output shape={out_d['shape']} dtype={out_d['dtype']} quant={out_d['quantization']}")
print(f"Hex(in_scale) = 0x{np.float32(in_d['quantization'][0]).view(np.uint32):08x}")
print()

vectors = parse(VECTORS_H)
pass_cnt = 0
for k, mel in enumerate(vectors):
    x = mel.flatten().reshape(tuple(in_d['shape']))
    interp.set_tensor(in_d['index'], x)
    interp.invoke()
    out = interp.get_tensor(out_d['index']).flatten()
    am = int(np.argmax(out))
    ok = (am == EXPECTED_TCRESNET[k])
    if ok: pass_cnt += 1
    top3 = np.argsort(-out)[:3]
    topstr = ", ".join(f"{LABELS[i]}({int(out[i])})" for i in top3)
    print(f"T{k}: argmax={am} ({LABELS[am]}) tcresnet-exp={EXPECTED_TCRESNET[k]} ({LABELS[EXPECTED_TCRESNET[k]]}) {'PASS' if ok else 'FAIL'}")
    print(f"     top3: {topstr}")
    print(f"     out12: {list(int(v) for v in out)}")
    print()
print(f"=== DS-CNN with TC-ResNet test vectors: {pass_cnt}/6 match TC-ResNet expected ===")
