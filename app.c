/***************************************************************************//**
 * @file app.c
 * @brief Sound alert: mic -> Edge Impulse model -> VCOM + LED  (ban DEBUG)
 ******************************************************************************/
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "sl_bt_api.h"
#include "sl_main_init.h"
#include "app_assert.h"
#include "app.h"
#include "sl_mic.h"
#include "sl_sleeptimer.h"
#include "sl_simple_led_instances.h"
#include "ei_wrapper.h"
#include "gatt_db.h"                      // handle gattdb_alert, gattdb_alert_text

/* ===== HẰNG SỐ ===== */
#define SAMPLE_RATE   16000
#define N_SAMPLES     16000          // 1 giây
#define HISTORY       3
#define THRESHOLD     0.6f
#define COOLDOWN_MS   5000
#define USE_GAIN      1             // 0 = tắt, 1 = bật trừ DC + khuếch đại
#define GAIN          32              // hệ số khuếch đại khi USE_GAIN = 1

/* ===== BIẾN ===== */
static uint8_t  advertising_set_handle = 0xff;
static uint8_t  conn_handle = 0xff;           // 0xff = chưa có điện thoại kết nối
static bool     notify_bin = false;           // app đã bật Notify cho "Alert Packet"
static bool     notify_txt = false;           // app đã bật Notify cho "Alert Text"
static uint32_t alert_seq = 0;                // số thứ tự cảnh báo

/* ===== GỬI CẢNH BÁO QUA BLE ===== */
static void send_alert_ble(int cls, float conf)
{
  // gói 6 byte: [0]=lớp, [1]=độ tin cậy %, [2..5]=số thứ tự (little-endian)
  uint8_t pkt[6];
  alert_seq++;
  pkt[0] = (uint8_t)cls;
  pkt[1] = (uint8_t)(conf * 100.0f);
  pkt[2] = (uint8_t)(alert_seq);
  pkt[3] = (uint8_t)(alert_seq >> 8);
  pkt[4] = (uint8_t)(alert_seq >> 16);
  pkt[5] = (uint8_t)(alert_seq >> 24);

  // chuỗi dễ đọc, vd "glass 82%"
  char txt[20];
  int n = snprintf(txt, sizeof(txt), "%s %d%%", ei_label(cls), (int)(conf * 100.0f));
  if (n < 0) n = 0;
  if (n > (int)sizeof(txt) - 1) n = sizeof(txt) - 1;

  // luôn cập nhật giá trị để app bấm Read cũng thấy
  sl_bt_gatt_server_write_attribute_value(gattdb_alert, 0, sizeof(pkt), pkt);
  sl_bt_gatt_server_write_attribute_value(gattdb_alert_text, 0, (size_t)n, (uint8_t *)txt);

  // đẩy Notify nếu có kết nối và app đã bật
  if (conn_handle != 0xff) {
    if (notify_bin) sl_bt_gatt_server_send_notification(conn_handle, gattdb_alert, sizeof(pkt), pkt);
    if (notify_txt) sl_bt_gatt_server_send_notification(conn_handle, gattdb_alert_text, (size_t)n, (uint8_t *)txt);
  }
  printf("BLE: gui \"%s\" (seq %lu, ket noi=%s)\r\n", txt, (unsigned long)alert_seq,
         (conn_handle != 0xff) ? "co" : "chua");
}
static int16_t  audio[N_SAMPLES];
static bool     mic_ok = false;               // mic init được không
static bool     recording = false;
static float    history[HISTORY][EI_N_CLASSES];
static int      slot = 0;
static int      noise_idx = -1;
static uint32_t last_alert_ms = 0;

/* ===== QUYẾT ĐỊNH: trung bình 3 cửa sổ ===== */
#define SINGLE_THR  0.50f    // 1 cửa sổ rất chắc chắn -> báo ngay (tiếng ngắn: kính vỡ, chó sủa)
#define SILENCE_RMS 30       // rms gốc < 30 -> coi là yên lặng, không chạy model
#define AVG_THR     0.50f    // trung bình 3 cửa sổ -> báo (tiếng kéo dài: còi, chuông, em bé)

#define BABY_THR    0.35f    // ngưỡng riêng cho "baby" (lớp yếu nhất)
static float class_thr[EI_N_CLASSES];   // ngưỡng 1 cửa sổ cho từng lớp, gán trong app_init

static int decide(const float *p)
{
  memcpy(history[slot], p, sizeof(history[slot]));
  slot = (slot + 1) % HISTORY;

  // luật 1: cửa sổ hiện tại có lớp nguy hiểm >= SINGLE_THR
  for (int c = 0; c < EI_N_CLASSES; c++) {
    if (c != noise_idx && p[c] >= class_thr[c]) return c;   // mỗi lớp 1 ngưỡng
  }

  // luật 2: trung bình 3 cửa sổ >= AVG_THR
  int best = 0;
  float best_avg = 0.0f;
  for (int c = 0; c < EI_N_CLASSES; c++) {
    float sum = 0.0f;
    for (int h = 0; h < HISTORY; h++) sum += history[h][c];
    float avg = sum / HISTORY;
    if (avg > best_avg) { best_avg = avg; best = c; }
  }
  return (best != noise_idx && best_avg >= AVG_THR) ? best : -1;
}

/* ===== KHỞI TẠO ===== */
void app_init(void)
{
  noise_idx = ei_find_label("noise");
  for (int c = 0; c < EI_N_CLASSES; c++) class_thr[c] = SINGLE_THR;   // mặc định 0.5
  int baby_idx = ei_find_label("baby");
  if (baby_idx >= 0) class_thr[baby_idx] = BABY_THR;                  // riêng baby 0.35
  printf("\r\n=== Sound alert (DEBUG) ===\r\n");
  printf("%d lop, cua so %u mau, noise o vi tri %d\r\n",
         EI_N_CLASSES, (unsigned)ei_window_samples(), noise_idx);

  sl_status_t sc = sl_mic_init(SAMPLE_RATE, 1);
  printf("sl_mic_init -> 0x%04lX %s\r\n", (unsigned long)sc,
         (sc == SL_STATUS_OK) ? "(OK)" : "(LOI)");
  mic_ok = (sc == SL_STATUS_OK);

  app_proceed();
}

/* ===== VÒNG LẶP ===== */
void app_process_action(void)
{
  if (!app_is_process_required()) return;
  if (!mic_ok) return;                          // mic hỏng thì không chạy tiếp

  // 1. Bắt đầu thu 1 giây
  if (!recording) {
    sl_status_t sc = sl_mic_get_n_samples(audio, N_SAMPLES);
    if (sc != SL_STATUS_OK) {
      printf("sl_mic_get_n_samples LOI 0x%04lX\r\n", (unsigned long)sc);
      app_proceed();
      return;                                   // không bật recording -> thử lại
    }
    recording = true;
    app_proceed();
    return;
  }

  // 2. Chờ thu đủ
  if (!sl_mic_sample_buffer_ready()) {
    app_proceed();
    return;
  }
  recording = false;

  // 3. DEBUG: đo tín hiệu mic
  int32_t mn = 32767, mx = -32768;
  int64_t sum = 0, sum2 = 0;
  for (int i = 0; i < N_SAMPLES; i++) {
    int32_t v = audio[i];
    if (v < mn) mn = v;
    if (v > mx) mx = v;
    sum  += v;
    sum2 += (int64_t)v * v;
  }
  int32_t mean = (int32_t)(sum / N_SAMPLES);
  int32_t rms  = (int32_t)sqrtf((float)(sum2 / N_SAMPLES));
  printf("MIC min=%ld max=%ld mean=%ld rms=%ld\r\n",
         (long)mn, (long)mx, (long)mean, (long)rms);

  // 3a. CỔNG IM LẶNG: quá yên thì không chạy model, coi như "noise"
  if (rms < SILENCE_RMS) {
    float pn[EI_N_CLASSES] = {0};
    if (noise_idx >= 0) pn[noise_idx] = 1.0f;   // 100% nền
    (void)decide(pn);                           // cập nhật lịch sử để trung bình giảm dần
    sl_led_turn_off(&sl_led_led0);
    printf("(yen lang - bo qua model)\r\n");
    app_proceed();
    return;
  }

#if USE_GAIN
  // 3b. Trừ DC + khuếch đại tự động: đưa đỉnh về ~50% mức tối đa, nhưng không quá GAIN lần
  int32_t peak = (mx - mean > mean - mn) ? (mx - mean) : (mean - mn);   // biên độ lớn nhất
  if (peak < 1) peak = 1;
  int32_t g = 16000 / peak;              // hệ số để đỉnh chạm ~16000
  if (g > GAIN) g = GAIN;                // tiếng nhỏ: không khuếch đại quá GAIN lần
  if (g < 1) g = 1;                      // tiếng to: giữ nguyên
  for (int i = 0; i < N_SAMPLES; i++) {
    int32_t v = ((int32_t)audio[i] - mean) * g;
    if (v >  32767) v =  32767;
    if (v < -32768) v = -32768;
    audio[i] = (int16_t)v;
  }
  printf("gain=%ld ", (long)g);
#endif

  // 4. Chạy model
  float p[EI_N_CLASSES];
  int dsp_ms = 0, nn_ms = 0;
  int err = ei_classify(audio, p, &dsp_ms, &nn_ms);
  if (err != 0) {
    printf("Loi model %d\r\n", err);
    app_proceed();
    return;
  }

  // 5. In xác suất
  for (int i = 0; i < EI_N_CLASSES; i++) {
    printf("%s=%d ", ei_label(i), (int)(p[i] * 100));
  }
  printf("| dsp %d ms, nn %d ms\r\n", dsp_ms, nn_ms);

  // 6. Quyết định + LED
  uint32_t now = sl_sleeptimer_tick_to_ms(sl_sleeptimer_get_tick_count());
  int cls = decide(p);
  if (cls >= 0 && (now - last_alert_ms) > COOLDOWN_MS) {
    last_alert_ms = now;
    printf(">>> CANH BAO: %s <<<\r\n", ei_label(cls));
    send_alert_ble(cls, p[cls]);               // gửi sang điện thoại
    sl_led_turn_on(&sl_led_led0);
  } else if (cls < 0) {
    sl_led_turn_off(&sl_led_led0);
  }

  app_proceed();
}

/* ===== BLE: giữ nguyên từ mẫu SoC Empty ===== */
void sl_bt_on_event(sl_bt_msg_t *evt)
{
  sl_status_t sc;

  switch (SL_BT_MSG_ID(evt->header)) {
    case sl_bt_evt_system_boot_id:
      sc = sl_bt_advertiser_create_set(&advertising_set_handle);
      app_assert_status(sc);
      sc = sl_bt_legacy_advertiser_generate_data(advertising_set_handle,
                                                 sl_bt_advertiser_general_discoverable);
      app_assert_status(sc);
      sc = sl_bt_advertiser_set_timing(advertising_set_handle, 160, 160, 0, 0);
      app_assert_status(sc);
      sc = sl_bt_legacy_advertiser_start(advertising_set_handle,
                                         sl_bt_legacy_advertiser_connectable);
      app_assert_status(sc);
      break;

    case sl_bt_evt_connection_opened_id:
      conn_handle = evt->data.evt_connection_opened.connection;   // nhớ kết nối
      printf("BLE: dien thoai da ket noi\r\n");
      break;

    // app bật/tắt Notify (ghi vào CCCD)
    case sl_bt_evt_gatt_server_characteristic_status_id:
      if (evt->data.evt_gatt_server_characteristic_status.status_flags
          == sl_bt_gatt_server_client_config) {
        bool on = (evt->data.evt_gatt_server_characteristic_status.client_config_flags
                   & sl_bt_gatt_notification) != 0;
        uint16_t ch = evt->data.evt_gatt_server_characteristic_status.characteristic;
        if (ch == gattdb_alert)      notify_bin = on;
        if (ch == gattdb_alert_text) notify_txt = on;
        printf("BLE: notify %s = %d\r\n", (ch == gattdb_alert) ? "packet" : "text", on);
      }
      break;

    case sl_bt_evt_connection_closed_id:
      conn_handle = 0xff;                      // mất kết nối: xoá trạng thái
      notify_bin = false;
      notify_txt = false;
      printf("BLE: mat ket noi, quang ba lai\r\n");
      sc = sl_bt_legacy_advertiser_generate_data(advertising_set_handle,
                                                 sl_bt_advertiser_general_discoverable);
      app_assert_status(sc);
      sc = sl_bt_legacy_advertiser_start(advertising_set_handle,
                                         sl_bt_legacy_advertiser_connectable);
      app_assert_status(sc);
      break;

    default:
      break;
  }
}