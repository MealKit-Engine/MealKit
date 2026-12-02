/* MealKit build configuration for Opus 1.5.2 (floating point, no SIMD, no DNN, no custom modes).
   The same plain C code runs on every platform. Both encoder and decoder are built:
   the voice module needs the encoder, so only .opus music is left out (docs/DECISIONS.md 2026-12-02). */
#ifndef MEALKIT_OPUS_CONFIG_H
#define MEALKIT_OPUS_CONFIG_H
#define OPUS_BUILD 1
#define USE_ALLOCA 1
#define HAVE_LRINTF 1
#define HAVE_LRINT 1
#define PACKAGE_VERSION "1.5.2"
#endif
