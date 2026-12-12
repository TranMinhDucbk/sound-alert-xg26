#ifndef EI_WRAPPER_H
#define EI_WRAPPER_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {                     // cho phép code C gọi hàm viết bằng C++
#endif

#define EI_N_CLASSES 6           // số lớp của model

size_t      ei_window_samples(void);            // số mẫu 1 cửa sổ (16000)
const char *ei_label(int i);                    // tên lớp thứ i
int         ei_find_label(const char *name);    // số thứ tự lớp theo tên, -1 nếu không có
int         ei_classify(const int16_t *audio,   // vào: 1 giây âm thanh
                        float *probs,           // ra: xác suất 6 lớp
                        int *dsp_ms,            // ra: thời gian tính MFE
                        int *nn_ms);            // ra: thời gian chạy model

#ifdef __cplusplus
}
#endif
#endif