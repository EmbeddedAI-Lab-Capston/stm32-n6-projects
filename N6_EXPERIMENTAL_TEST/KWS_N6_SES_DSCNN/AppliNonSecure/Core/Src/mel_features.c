/*
 * mel_features.c — Full mel-spectrogram preprocessing for KWS on STM32H7
 *
 * Pipeline (matches training notebook):
 *   I2S 32 kHz stereo → decimate-by-2 L channel → 16 kHz mono PCM (int16)
 *   → 101 frames × (Hann-window 400 → zero-pad 512 → RFFT → power spectrum
 *     → 40-band mel filterbank) → power_to_dB(ref=max, top_db=80)
 *   → global CMVN → INT8 quantize (scale=0.021685, zp=-45)
 *   → int8_t[101][40] ready for DS-CNN
 *
 * No external libraries required — FFT is self-contained Cooley-Tukey radix-2.
 */

#include "mel_features.h"
#include "mel_coeffs.h"   /* mel_filterbank, hann_window, cmvn_mean/std, quant params */
#include <string.h>
#include <math.h>
#include <stdint.h>

/* DEBUG — extern UART print from main.c (non-static) */
extern void uart_print(const char *fmt, ...);
static uint32_t g_mel_compute_call = 0;
/* Tiny helper for float printing: int10*100 + frac */
static inline int _f2i_hundredths(float x) {
    /* multiply by 100 with rounding, cast int. Output as scaled int. */
    if (x >= 0.0f) return (int)(x * 100.0f + 0.5f);
    else           return (int)(x * 100.0f - 0.5f);
}

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---------- constants ------------------------------------------------------- */
#define PCM_1SEC      16000U   /* target 16 kHz mono samples per window          */
#define FFT_N         512U     /* RFFT size                                       */
#define FFT_HALF      256U     /* FFT_N / 2                                       */
#define WIN_OFFSET    56U      /* (FFT_N - MEL_WIN_LEN) / 2 = (512-400)/2        */

/* ---------- static buffers (BSS → RAM_D1, ~59 KB total) -------------------- */
static int16_t pcm_16k[PCM_1SEC];           /* accumulated 16 kHz L-channel PCM */
static uint32_t pcm_fill = 0;               /* samples written so far            */

static float mel_spec[MEL_N_FRAMES][MEL_N_MELS];
static int8_t mel_out[MEL_N_FRAMES][MEL_N_MELS];

/* Pre-computed twiddle factors for N=512 DFT: w_k = exp(-j*2pi*k/N) */
static float twid_cos[FFT_HALF];
static float twid_sin[FFT_HALF];

/* Working buffers for compute_mel (static to avoid 5 KB stack spike) */
static float fft_re[FFT_N];
static float fft_im[FFT_N];
static float power[FFT_N / 2 + 1];   /* 257 bins */

#define DWT_CYCCNT  (*(volatile uint32_t *)0xE0001004U)
static uint32_t last_preproc_cycles = 0;

uint32_t mel_features_last_preproc_cycles(void) { return last_preproc_cycles; }

/* ---------- Cooley-Tukey radix-2 DIT FFT (in-place, N=512) ----------------- */
static void fft512_inplace(float *re, float *im)
{
    /* Bit-reversal permutation */
    for (uint32_t i = 1, j = 0; i < FFT_N; i++) {
        uint32_t bit = FFT_N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            float t;
            t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    /* Butterfly stages */
    for (uint32_t len = 2; len <= FFT_N; len <<= 1) {
        uint32_t step = FFT_N / len;
        for (uint32_t i = 0; i < FFT_N; i += len) {
            for (uint32_t j = 0; j < len / 2; j++) {
                uint32_t k   = j * step;
                float wr = twid_cos[k], wi = twid_sin[k];
                float ur = re[i + j],         ui = im[i + j];
                float vr = re[i + j + len/2] * wr - im[i + j + len/2] * wi;
                float vi = re[i + j + len/2] * wi + im[i + j + len/2] * wr;
                re[i + j]           = ur + vr;  im[i + j]           = ui + vi;
                re[i + j + len / 2] = ur - vr;  im[i + j + len / 2] = ui - vi;
            }
        }
    }
}

/* Quantization parameters — set by mel_features_init() */
static float   quant_scale = DSCNN_INPUT_SCALE;
static int32_t quant_zp    = DSCNN_INPUT_ZP;

/* ---------- compute full mel feature tensor from pcm_16k[] ----------------- */
static void compute_mel(void)
{
    g_mel_compute_call++;
    int diag = (g_mel_compute_call <= 3);  /* ilk 3 compute_mel detay diag */

    /* DEBUG: PCM stats — input audio level mantikli mi? */
    if (diag) {
        int16_t pmin = pcm_16k[0], pmax = pcm_16k[0];
        int32_t psum_abs = 0;
        for (uint32_t i = 0; i < PCM_1SEC; i++) {
            int16_t v = pcm_16k[i];
            if (v < pmin) pmin = v;
            if (v > pmax) pmax = v;
            psum_abs += (v < 0) ? -v : v;
        }
        uart_print("[MEL%lu] pcm16k min=%d max=%d meanAbs=%ld first8=[%d,%d,%d,%d,%d,%d,%d,%d]\r\n",
                   (unsigned long)g_mel_compute_call, (int)pmin, (int)pmax,
                   (long)(psum_abs / PCM_1SEC),
                   (int)pcm_16k[0], (int)pcm_16k[1], (int)pcm_16k[2], (int)pcm_16k[3],
                   (int)pcm_16k[4], (int)pcm_16k[5], (int)pcm_16k[6], (int)pcm_16k[7]);
    }

    /* 1) Mel spectrogram: 101 frames */
    for (int t = 0; t < MEL_N_FRAMES; t++) {
        /* librosa center=True: frame center at t*hop in original signal.
           Window start in original-signal coordinates: t*hop - win_len/2 */
        int start = t * (int)MEL_HOP_LEN - (int)(MEL_WIN_LEN / 2);

        /* Build zero-padded windowed frame [0]*56 + windowed[400] + [0]*56 */
        memset(fft_re, 0, sizeof(fft_re));
        memset(fft_im, 0, sizeof(fft_im));
        for (int i = 0; i < (int)MEL_WIN_LEN; i++) {
            int idx = start + i;
            float s = (idx >= 0 && idx < (int)PCM_1SEC) ? (float)pcm_16k[idx] : 0.0f;
            fft_re[WIN_OFFSET + i] = s * hann_window[i];
        }

        fft512_inplace(fft_re, fft_im);

        /* One-sided power spectrum: bins 0 .. 256 */
        for (uint32_t k = 0; k <= FFT_HALF; k++) {
            power[k] = fft_re[k] * fft_re[k] + fft_im[k] * fft_im[k];
        }

        /* Mel filterbank: dot-product with 40 triangular filters */
        for (int m = 0; m < MEL_N_MELS; m++) {
            float v = 0.0f;
            for (uint32_t k = 0; k <= FFT_HALF; k++) {
                v += mel_filterbank[m][k] * power[k];
            }
            mel_spec[t][m] = v;
        }
    }

    /* DEBUG: mel_spec power stats (post-FFT-filterbank, pre-dB) */
    if (diag) {
        float pmin = mel_spec[0][0], pmax = mel_spec[0][0];
        double psum = 0.0;
        for (int t = 0; t < MEL_N_FRAMES; t++)
            for (int m = 0; m < MEL_N_MELS; m++) {
                float v = mel_spec[t][m];
                if (v < pmin) pmin = v;
                if (v > pmax) pmax = v;
                psum += v;
            }
        float pmean = (float)(psum / (MEL_N_FRAMES * MEL_N_MELS));
        uart_print("[MEL%lu] power min=%d.x max=%d.x mean=%d.x (x100 scaled)\r\n",
                   (unsigned long)g_mel_compute_call,
                   _f2i_hundredths(pmin), _f2i_hundredths(pmax),
                   _f2i_hundredths(pmean));
        uart_print("[MEL%lu] power frame0 first6=[%d,%d,%d,%d,%d,%d] (x100)\r\n",
                   (unsigned long)g_mel_compute_call,
                   _f2i_hundredths(mel_spec[0][0]), _f2i_hundredths(mel_spec[0][1]),
                   _f2i_hundredths(mel_spec[0][2]), _f2i_hundredths(mel_spec[0][3]),
                   _f2i_hundredths(mel_spec[0][4]), _f2i_hundredths(mel_spec[0][5]));
    }

    /* 2) power_to_dB(ref=np.max, top_db=80) — matches librosa */
    float global_max = 1e-10f;
    for (int t = 0; t < MEL_N_FRAMES; t++)
        for (int m = 0; m < MEL_N_MELS; m++)
            if (mel_spec[t][m] > global_max) global_max = mel_spec[t][m];

    float ref_db = 10.0f * log10f(global_max + 1e-10f);
    for (int t = 0; t < MEL_N_FRAMES; t++) {
        for (int m = 0; m < MEL_N_MELS; m++) {
            float db = 10.0f * log10f(mel_spec[t][m] + 1e-10f) - ref_db;
            if (db < -80.0f) db = -80.0f;
            mel_spec[t][m] = db;
        }
    }

    /* DEBUG: mel_spec dB stats (post-dB, pre-CMVN) */
    if (diag) {
        float dmin = mel_spec[0][0], dmax = mel_spec[0][0];
        double dsum = 0.0;
        for (int t = 0; t < MEL_N_FRAMES; t++)
            for (int m = 0; m < MEL_N_MELS; m++) {
                float v = mel_spec[t][m];
                if (v < dmin) dmin = v;
                if (v > dmax) dmax = v;
                dsum += v;
            }
        float dmean = (float)(dsum / (MEL_N_FRAMES * MEL_N_MELS));
        uart_print("[MEL%lu] dB globMax=%d.x min=%d.x max=%d.x mean=%d.x (x100)\r\n",
                   (unsigned long)g_mel_compute_call,
                   _f2i_hundredths(10.0f * log10f(global_max + 1e-10f)),
                   _f2i_hundredths(dmin), _f2i_hundredths(dmax),
                   _f2i_hundredths(dmean));
    }

    /* 3) Global CMVN: (x - mean) / std, per mel band */
    for (int t = 0; t < MEL_N_FRAMES; t++)
        for (int m = 0; m < MEL_N_MELS; m++)
            mel_spec[t][m] = (mel_spec[t][m] - cmvn_mean[m]) / cmvn_std[m];

    /* DEBUG: mel_spec stats post-CMVN (TC-ResNet bekledigi float aralik ~[-1.8, 3.7]) */
    if (diag) {
        float cmin = mel_spec[0][0], cmax = mel_spec[0][0];
        double csum = 0.0;
        for (int t = 0; t < MEL_N_FRAMES; t++)
            for (int m = 0; m < MEL_N_MELS; m++) {
                float v = mel_spec[t][m];
                if (v < cmin) cmin = v;
                if (v > cmax) cmax = v;
                csum += v;
            }
        float cmean = (float)(csum / (MEL_N_FRAMES * MEL_N_MELS));
        uart_print("[MEL%lu] cmvn min=%d.x max=%d.x mean=%d.x (x100, expect ~[-180,370])\r\n",
                   (unsigned long)g_mel_compute_call,
                   _f2i_hundredths(cmin), _f2i_hundredths(cmax),
                   _f2i_hundredths(cmean));
    }

    /* 4) INT8 quantize: round(x / scale) + zero_point, clamped to [-128, 127] */
    for (int t = 0; t < MEL_N_FRAMES; t++) {
        for (int m = 0; m < MEL_N_MELS; m++) {
            int32_t q = (int32_t)roundf(mel_spec[t][m] / quant_scale) + quant_zp;
            if (q >  127) q =  127;
            if (q < -128) q = -128;
            mel_out[t][m] = (int8_t)q;
        }
    }

    /* DEBUG: mel_out (INT8) stats — bu degerler NPU input olacak */
    if (diag) {
        int8_t qmin = mel_out[0][0], qmax = mel_out[0][0];
        int32_t qsum = 0;
        int32_t clip_lo = 0, clip_hi = 0;
        for (int t = 0; t < MEL_N_FRAMES; t++)
            for (int m = 0; m < MEL_N_MELS; m++) {
                int8_t v = mel_out[t][m];
                if (v < qmin) qmin = v;
                if (v > qmax) qmax = v;
                qsum += v;
                if (v == -128) clip_lo++;
                if (v == 127)  clip_hi++;
            }
        uart_print("[MEL%lu] q min=%d max=%d mean=%d clipLo=%ld clipHi=%ld (scale=%d.x zp=%d)\r\n",
                   (unsigned long)g_mel_compute_call,
                   (int)qmin, (int)qmax, (int)(qsum / (MEL_N_FRAMES * MEL_N_MELS)),
                   (long)clip_lo, (long)clip_hi,
                   _f2i_hundredths(quant_scale * 1000.0f), (int)quant_zp);
    }
}

/* ---------- public API ------------------------------------------------------ */

void mel_features_init(MelModel model)
{
    switch (model) {
        case MEL_MODEL_DNN:
            quant_scale = DNN_INPUT_SCALE;
            quant_zp    = DNN_INPUT_ZP;
            break;
        case MEL_MODEL_TCRESNET:
            quant_scale = TCRESNET_INPUT_SCALE;
            quant_zp    = TCRESNET_INPUT_ZP;
            break;
        default: /* MEL_MODEL_DSCNN */
            quant_scale = DSCNN_INPUT_SCALE;
            quant_zp    = DSCNN_INPUT_ZP;
            break;
    }
    /* Pre-compute twiddle factors once */
    for (uint32_t k = 0; k < FFT_HALF; k++) {
        float angle = -2.0f * (float)M_PI * (float)k / (float)FFT_N;
        twid_cos[k] = cosf(angle);
        twid_sin[k] = sinf(angle);
    }
    pcm_fill = 0;
}

int mel_features_push(const int32_t *dma_half, uint32_t n_int32)
{
    static uint32_t push_call_n = 0;
    push_call_n++;
    /*
     * DMA is at 32 kHz stereo: dma_half = [L0, R0, L1, R1, ...].
     * Decimate-by-2: take every other L sample (stride 4 in int32 array)
     * to produce 800 samples at 16 kHz per call (n_int32=3200 → 3200/4=800).
     * Need 20 calls to fill 16000 samples (1 second).
     *
     * DCache was already invalidated by process_half() in main.c.
     */
    /* DEBUG: H7 paterni — DC offset, AC RMS, clip count (int64 overflow-safe).
       OR trick (s = sL|sR) KALDIRILDI — N6'da sR != 0, OR bozuk sonuc. */
    int32_t dbg_first_sL = 0, dbg_first_sR = 0;
    int32_t dbg_max_abs_L = 0, dbg_max_abs_R = 0;
    int64_t dbg_sum_L = 0, dbg_sum_R = 0;       /* DC component (signed sum) */
    int64_t dbg_sum_sq_L = 0, dbg_sum_sq_R = 0; /* RMS (sum of squares, int64) */
    int32_t dbg_clip_L = 0, dbg_clip_R = 0;     /* H7 clip threshold = 2M */
    uint32_t dbg_cnt = 0;
    for (uint32_t i = 0; i < n_int32 && pcm_fill < PCM_1SEC; i += 4) {
        /* Data LSB-aligned bits[23:0], bit23 sign — H7 ile aynı extraction. */
        int32_t sL = (dma_half[i+0] << 8) >> 8;
        int32_t sR = (dma_half[i+1] << 8) >> 8;
        /* TEST: hangi kanal mantikli sinyal veriyor? sL ve sR ayri test edilebilir.
           sL = L kanali (SEL=GND ise data burada)
           sR = R kanali (SEL=VDD ise data burada)
           Su an sL kullaniliyor; sR test etmek icin asagidaki satiri swap et. */
        int32_t s  = sL;
        /* int32_t s  = sR; */  /* sR test icin — sL hep satured ise dene */
        /* int32_t s  = (sL + sR) / 2; */  /* average test */
        int16_t s16 = (int16_t)(s >> 8);          /* scale 24-bit → 16-bit */
        pcm_16k[pcm_fill++] = s16;
        if (dbg_cnt == 0) { dbg_first_sL = sL; dbg_first_sR = sR; }
        int32_t aL = (sL < 0) ? -sL : sL;
        int32_t aR = (sR < 0) ? -sR : sR;
        if (aL > dbg_max_abs_L) dbg_max_abs_L = aL;
        if (aR > dbg_max_abs_R) dbg_max_abs_R = aR;
        dbg_sum_L += sL;
        dbg_sum_R += sR;
        dbg_sum_sq_L += (int64_t)sL * (int64_t)sL;
        dbg_sum_sq_R += (int64_t)sR * (int64_t)sR;
        if (aL > 2000000) dbg_clip_L++;
        if (aR > 2000000) dbg_clip_R++;
        dbg_cnt++;
    }
    /* Her 5 push'ta bir kez stats bas (UART flood kontrolu) */
    if ((push_call_n % 5) == 0 && dbg_cnt > 0) {
        /* DC offset (mean) */
        int32_t dc_L = (int32_t)(dbg_sum_L / (int64_t)dbg_cnt);
        int32_t dc_R = (int32_t)(dbg_sum_R / (int64_t)dbg_cnt);
        /* AC variance: E[X²] - E[X]² */
        int64_t var_L = (dbg_sum_sq_L / (int64_t)dbg_cnt) - ((int64_t)dc_L * (int64_t)dc_L);
        int64_t var_R = (dbg_sum_sq_R / (int64_t)dbg_cnt) - ((int64_t)dc_R * (int64_t)dc_R);
        if (var_L < 0) var_L = 0;
        if (var_R < 0) var_R = 0;
        /* Integer sqrt via Newton-Raphson (variance -> stddev = acRMS) */
        uint32_t acRMS_L = 0, acRMS_R = 0;
        if (var_L > 0) {
            uint64_t x = (uint64_t)var_L; uint64_t r = x;
            for (int j=0; j<20; j++) { if (r==0) break; r = (r + x/r) / 2; }
            acRMS_L = (uint32_t)r;
        }
        if (var_R > 0) {
            uint64_t x = (uint64_t)var_R; uint64_t r = x;
            for (int j=0; j<20; j++) { if (r==0) break; r = (r + x/r) / 2; }
            acRMS_R = (uint32_t)r;
        }
        uart_print("[PUSH%lu] L: dc=%ld acRMS=%lu maxAbs=%ld clip=%ld/%lu | R: dc=%ld acRMS=%lu maxAbs=%ld clip=%ld\r\n",
                   (unsigned long)push_call_n,
                   (long)dc_L, (unsigned long)acRMS_L, (long)dbg_max_abs_L,
                   (long)dbg_clip_L, (unsigned long)dbg_cnt,
                   (long)dc_R, (unsigned long)acRMS_R, (long)dbg_max_abs_R, (long)dbg_clip_R);
        uart_print("[PUSH%lu] firstSamples L=%ld R=%ld\r\n",
                   (unsigned long)push_call_n, (long)dbg_first_sL, (long)dbg_first_sR);
    }

    if (pcm_fill >= PCM_1SEC) {
        uart_print("[PUSH%lu] FULL -> compute_mel call_n=%lu\r\n",
                   (unsigned long)push_call_n, (unsigned long)(g_mel_compute_call + 1));
        uint32_t t0 = DWT_CYCCNT;
        compute_mel();
        last_preproc_cycles = DWT_CYCCNT - t0;
        pcm_fill = 0;
        return 1;
    }
    return 0;
}

void mel_features_get(int8_t out[MEL_N_FRAMES][MEL_N_MELS])
{
    memcpy(out, mel_out, sizeof(mel_out));
}
