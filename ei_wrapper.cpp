#include <string.h>
#include "ei_wrapper.h"
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"

static const int16_t *g_audio;            // bộ đệm âm thanh đang xử lý

// Edge Impulse gọi hàm này để lấy từng đoạn dữ liệu dạng float
static int get_data(size_t offset, size_t length, float *out)
{
  numpy::int16_to_float(&g_audio[offset], out, length);
  return 0;
}

extern "C" size_t ei_window_samples(void)
{
  return EI_CLASSIFIER_RAW_SAMPLE_COUNT;
}

extern "C" const char *ei_label(int i)
{
  return ei_classifier_inferencing_categories[i];
}

extern "C" int ei_find_label(const char *name)
{
  for (int i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
    if (strcmp(ei_classifier_inferencing_categories[i], name) == 0) return i;
  }
  return -1;
}

extern "C" int ei_classify(const int16_t *audio, float *probs, int *dsp_ms, int *nn_ms)
{
  g_audio = audio;
  signal_t s;
  s.total_length = EI_CLASSIFIER_RAW_SAMPLE_COUNT;
  s.get_data = &get_data;

  ei_impulse_result_t r = { 0 };
  EI_IMPULSE_ERROR e = run_classifier(&s, &r, false);   // MFE + model (MVP)
  if (e != EI_IMPULSE_OK) return (int)e;

  for (int i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
    probs[i] = r.classification[i].value;              // xác suất 0..1
  }
  *dsp_ms = r.timing.dsp;
  *nn_ms  = r.timing.classification;
  return 0;
}