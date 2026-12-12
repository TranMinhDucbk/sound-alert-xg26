# 🔊 Sound Alert – Cảnh báo âm thanh nguy hiểm trong nhà bằng TinyML trên EFR32MG26

> Project môn IoT – FPT. Kit **Silicon Labs xG26 Dev Kit (BRD2608A)** tự nghe âm thanh,
> chạy model AI **ngay trên chip** để nhận diện tiếng **kính vỡ, em bé khóc, còi, đồng hồ báo thức, chó sủa**,
> rồi cảnh báo qua **LED**, **cổng COM ảo** và **Bluetooth Low Energy** sang điện thoại.
> Không cần Internet, không gửi âm thanh thô ra ngoài.

📄 **Danh sách video dùng để test và kết quả từng video:** [Google Doc](https://docs.google.com/document/d/1bf4Q5e8BNpBlmXIkdXemycOsvPzPmJo2K6oZ-h_YStY/edit?usp=sharing)

---

## ✨ Điểm nổi bật

- **AI chạy hoàn toàn trên chip** (Cortex-M33 78 MHz): mỗi cửa sổ 1 giây xử lý trong khoảng 233 ms
  (tính MFE 216 ms + chạy model 17 ms). Model chỉ cần khoảng 15 KB RAM và 43 KB flash.
- **Dùng bộ tăng tốc MVP** của EFR32MG26 cho model int8. Thư viện Edge Impulse đã được vá
  để chạy với Simplicity SDK 2026.6.2 (xem [Thay đổi thư viện](#-thay-đổi-so-với-thư-viện-edge-impulse-gốc)).
- **Xử lý tín hiệu trên thiết bị** để bù chênh lệch giữa dữ liệu train và micro thật:
  khuếch đại tự động, cổng im lặng, luật quyết định nhiều cửa sổ, ngưỡng riêng cho từng lớp.
- **Cảnh báo qua BLE** với service tự định nghĩa: một gói nhị phân cho gateway
  và một chuỗi chữ để đọc ngay trên app Simplicity Connect.
- **Nhận đúng 16/20 video (80%) trên kit thật**, không báo nhầm khi nói chuyện hay gõ phím.

---

## 🧭 Kiến trúc

```
Micro I2S ICS-43434 (16 kHz)
      │  1 giây = 16 000 mẫu
      ▼
Trừ DC + khuếch đại tự động (×1…×32)
      │
      ▼
Cổng im lặng ── RMS < 30 ──► coi là "nền", bỏ qua model
      │
      ▼
MFE (99 × 40) ──► CNN 1D int8 (MVP) ──► xác suất 6 lớp
      │
      ▼
Luật quyết định (1 cửa sổ ≥ ngưỡng của lớp  HOẶC  trung bình 3 cửa sổ ≥ 0.5) + cooldown 5 s
      │
      ├──► LED0 sáng
      ├──► VCOM: ">>> CANH BAO: glass <<<"
      └──► BLE Notify: "glass 90%"
```

---

## 🧰 Phần cứng & công cụ

| Thành phần | Chi tiết |
| --- | --- |
| Kit | xG26 Dev Kit BRD2608A, chip EFR32MG26B510F3200IM68 (Cortex-M33 78 MHz, 3200 kB flash, 512 kB RAM, MVP, Secure Vault High) |
| Micro | ICS-43434, giao tiếp I2S, cấp nguồn qua chân PC08 |
| IDE / SDK | Simplicity Studio 6, Simplicity SDK 2026.6.2, Silicon Labs AI/ML 3.0.2 |
| Train model | Edge Impulse, xuất dạng *Simplicity Studio Component* |
| App điện thoại | Simplicity Connect (iOS/Android) |

---

## 📊 Dữ liệu

- **Nguồn:** [ESC-50](https://github.com/karolpiczak/ESC-50): 2000 đoạn âm thanh 5 s, 44.1 kHz, 50 lớp, chia sẵn 5 fold.
  ESC-50 dùng giấy phép CC BY-NC 3.0 nên **repo không kèm dữ liệu**; chạy `tools/prepare.py` để tạo lại.
- **6 lớp:**

| Nhãn | Lấy từ category ESC-50 |
| --- | --- |
| `glass` | glass_breaking |
| `baby` | crying_baby |
| `siren` | siren |
| `alarm` | clock_alarm |
| `dog` | dog |
| `noise` (nền) | rain, wind, keyboard_typing, footsteps, vacuum_cleaner, clock_tick, door_wood_knock, washing_machine |

- **Tiền xử lý (`tools/prepare.py`):**
  1. Đổi tần số lấy mẫu từ 44.1 kHz xuống 16 kHz.
  2. Cắt thành cửa sổ 1 s, mỗi cửa sổ trượt 0.5 s.
  3. Với 5 lớp nguy hiểm, bỏ các cửa sổ quá yên (RMS < 50% RMS của cả file), để đoạn im lặng không bị gán nhãn sai.
  4. **Cân bằng lớp:** ban đầu lớp nhiều nhất gấp 27 lần lớp ít nhất (noise 2880, glass 106). Lấy ngẫu nhiên 15% lớp nền
     và trượt dày hơn (0.25 s) cho lớp kính vỡ, còn chênh khoảng 2.2 lần.
  5. Chia train/test **theo fold** (fold 5 làm tập test), để các đoạn cắt từ cùng một file gốc không nằm ở cả hai tập.

| alarm | baby | dog | glass | noise | siren | Tổng |
| --- | --- | --- | --- | --- | --- | --- |
| 328 | 267 | 264 | 194 | 431 | 332 | 1816 |

Sau khi tải lên Edge Impulse: **1424 mẫu train / 377 mẫu test (79/21)**, tổng khoảng 30 phút âm thanh.

---

## 🧠 Train model (Edge Impulse)

| Khối | Cấu hình |
| --- | --- |
| Time series | Cửa sổ 1000 ms, 16 kHz, zero-pad |
| Xử lý | **Audio (MFE)**: khung 20 ms, bước 10 ms, 40 dải Mel, noise floor −52 dB, ra **99 × 40 = 3960 đặc trưng** |
| Mạng | **CNN 1D**: Reshape (40 cột) → Conv1D 8 filter → Dropout 0.25 → Conv1D 16 filter → Dropout 0.25 → Flatten → 6 lớp |
| Train | Learning rate 0.001, 300 epoch, batch 64, validation 20%, auto-weight classes |
| Augmentation | Add noise: Low, Mask time bands: Low, Mask frequency bands: Low, Warp time axis |

MFE (Mel-Filterbank Energy) biến 1 giây âm thanh thành một "ảnh phổ" với trục thời gian và trục tần số.
Các dải Mel dày ở tần thấp và thưa ở tần cao, giống cách tai người nghe.

![Cấu hình và kết quả train](docs/images/training.png)

### Quá trình chọn tham số

| Lần | Thay đổi | Accuracy (validation) |
| --- | --- | --- |
| 1 | Mặc định: CNN 1D, learning rate 0.005, 100 epoch | 62.5% |
| 2 | CNN 2D, auto-weight classes, 200 epoch | 52.6% |
| 3 | **CNN 1D, learning rate 0.001, 300 epoch, auto-weight, augmentation nhẹ** | **75.8%** ✅ |

Learning rate là yếu tố ảnh hưởng lớn nhất. Với 0.005, kết quả nhảy mạnh giữa các lần train
(lớp siren tụt từ 61% xuống 3%), dấu hiệu train không ổn định.

### Kết quả

| Tập | Accuracy |
| --- | --- |
| Validation (20% tách ra từ tập train) | 75.8% |
| **Test (ESC-50 fold 5, 377 mẫu chưa từng thấy)** | **61.8%** |

![Kết quả trên tập test](docs/images/test_confusion.png)

- Lớp mạnh nhất: `alarm` (75%), `siren` (66%), `dog` (66%), `glass` (62%). Lớp yếu nhất: `baby` (44%).
- Lỗi chủ yếu là nhầm giữa "có sự cố" và "nền" (ví dụ `glass` → `noise` 38%). Các lớp nguy hiểm ít khi bị nhầm sang nhau.
- Validation cao hơn test vì các cửa sổ cắt từ cùng một file gốc (chồng nhau 50%) có thể nằm ở cả train lẫn validation.
  Tập test gồm file gốc khác hẳn nên phản ánh độ chính xác thật đúng hơn.

### Hiệu năng trên chip (int8, EON Compiler)

| | Ước lượng của Edge Impulse | Đo thực tế trên kit |
| --- | --- | --- |
| Thời gian chạy model | 4 ms | **17 ms** (MVP) |
| Thời gian tính MFE | – | **216 ms** |
| RAM | 14.8 KB | – |
| Flash | 42.7 KB | – |

---

## 🔧 Xử lý trên thiết bị (`app.c`)

| Vấn đề gặp khi chạy thật | Cách xử lý |
| --- | --- |
| Micro trên kit cho tín hiệu rất nhỏ (RMS khoảng 10, nhỏ hơn dữ liệu ESC-50 khoảng 40–50 dB), làm ảnh phổ phẳng và model ra kết quả đứng yên | **Trừ DC + khuếch đại tự động**: hệ số = 16000 / biên độ đỉnh, giới hạn từ ×1 đến ×32 |
| Khuếch đại cả tiếng xì của micro, khiến phòng yên bị nhận nhầm thành `glass` | **Cổng im lặng**: RMS gốc < 30 thì không chạy model |
| Tiếng kính vỡ chỉ dài khoảng 1 s, bị luật trung bình 3 cửa sổ làm mất | Báo khi **1 cửa sổ ≥ ngưỡng** *hoặc* **trung bình 3 cửa sổ ≥ 0.5** |
| Lớp `baby` yếu nhất | **Ngưỡng riêng** 0.35 (các lớp khác 0.5) |
| Một sự cố bị báo nhiều lần liên tiếp | **Cooldown 5 s** |

Ví dụ log VCOM:

```
MIC min=-1829 max=1835 mean=0 rms=171
gain=7 alarm=0 baby=11 dog=0 glass=82 noise=6 siren=0 | dsp 217 ms, nn 17 ms
>>> CANH BAO: glass <<<
BLE: gui "glass 82%" (seq 1, ket noi=co)
```

---

## 📡 Bluetooth Low Energy

Tên thiết bị: **SoundAlert**, service `8b4f0001-6c2e-4d1a-9f3b-2a7e5c1d0b01`

| Characteristic | UUID | Quyền | Nội dung |
| --- | --- | --- | --- |
| Alert Packet | `8b4f0002-6c2e-4d1a-9f3b-2a7e5c1d0b01` | Read, Notify | 6 byte: `[0]` lớp, `[1]` độ tin cậy %, `[2..5]` số thứ tự (little-endian) |
| Alert Text | `8b4f0003-6c2e-4d1a-9f3b-2a7e5c1d0b01` | Read, Notify | Chuỗi dễ đọc, ví dụ `glass 90%` |

**Xem cảnh báo trên điện thoại:**

1. Mở Simplicity Connect → Scan → chọn **SoundAlert** → Connect.
2. Mở service `8B4F0001…`.
3. Bật **Notify** ở characteristic `8B4F0003`.
4. Phát âm thanh gần kit.

<img src="docs/images/ble_app.png" alt="Cảnh báo hiện trên Simplicity Connect" width="320">

---

## ✅ Kết quả test trên kit thật

**Điều kiện test:** phát video YouTube qua loa laptop, kit cách loa 5–10 cm, phòng yên.
Link từng video và kết quả: [Google Doc](https://docs.google.com/document/d/1bf4Q5e8BNpBlmXIkdXemycOsvPzPmJo2K6oZ-h_YStY/edit?usp=sharing)

| Lớp | Số video test | Nhận đúng | Tỉ lệ | Ghi chú |
| --- | --- | --- | --- | --- |
| glass (kính vỡ) | 6 | 4 | 67% | Nhận tốt tiếng kính vỡ rõ |
| baby (em bé khóc) | 5 | 4 | 80% | Ngưỡng riêng 0.35; 1 video bị nhầm sang siren |
| siren (còi) | 3 | 3 | 100% | Còi cảnh sát, cứu hoả, cứu thương; giảm khi lẫn tạp âm nền |
| alarm (đồng hồ báo thức) | 3 | 2 | 67% | 1 video bị nhầm sang baby |
| dog (chó sủa) | 3 | 3 | 100% | |
| **Tổng** | **20** | **16** | **80%** | |
| Nói chuyện, gõ phím | – | – | – | Không báo nhầm |

Kết quả trên kit (80%) cao hơn trên tập test (61.8%) vì video test là âm rõ, ít tạp âm,
và hệ thống quyết định dựa trên nhiều cửa sổ với ngưỡng riêng cho từng lớp.
Trên Edge Impulse, mỗi cửa sổ 1 giây được chấm điểm riêng lẻ.

**Hạn chế:**

- Mỗi lớp chỉ có 40 file gốc trong ESC-50.
- Lớp `siren` giảm độ chính xác khi lẫn tạp âm nền, vì dữ liệu train chủ yếu là âm sạch.
- Cửa sổ đầu tiên của âm kéo dài đôi khi bị nhầm (`baby` ↔ `siren`, `alarm` → `baby`); các cửa sổ sau thường tự đúng.
- Chỉ test qua một loa laptop, số video còn ít, nên kết quả mang tính minh hoạ.

**Hướng phát triển:**

- Trộn tiếng ồn nền vào dữ liệu train; bổ sung dữ liệu từ UrbanSound8K và Freesound.
- Thu âm trực tiếp bằng micro của kit để giảm chênh lệch giữa dữ liệu train và thiết bị.
- Thu âm liên tục (bộ đệm ping-pong) để không bỏ lỡ âm ngắn trong lúc model đang chạy.
- Viết gateway Python (bleak) chuyển cảnh báo BLE sang MQTT, rồi tới Telegram hoặc dashboard.

---

## 🛠 Cách build

1. Cài **Simplicity Studio 6**, **Simplicity SDK 2026.6.2** và gói **AI/ML 3.0.2**.
2. Vào *Preferences → SDKs*, chọn SDK, bấm **Add Extension**, trỏ tới thư mục `edge_impulse_extension/` rồi chọn **Trust**.
3. Import project bằng file `sound_alert.slcp` và để Studio generate.
4. Build rồi Flash. Mở VCOM (115200) để xem log; dùng Simplicity Connect để nhận cảnh báo.

### 🩹 Thay đổi so với thư viện Edge Impulse gốc

| File | Thay đổi | Lý do |
| --- | --- | --- |
| `edge_impulse_extension.slce` | `gecko_sdk 4.0.2` → `simplicity_sdk 2026.6.2` | Để gắn được extension vào SDK mới |
| `edge-impulse-sdk/tensorflow/lite/micro/kernels/fully_connected.cc` (dòng 1059, 1063) | `sli_shape_t` → `sli_nn_shape_t` | Silicon Labs đã đổi tên kiểu này trong AI/ML 3.0.2; cần sửa để bật tăng tốc MVP |

---

## 📁 Cấu trúc repo

```
app.c                     Vòng lặp chính: thu âm, xử lý tín hiệu, chạy model, quyết định, BLE
ei_wrapper.h / .cpp       Cầu nối giữa code C và thư viện Edge Impulse (C++)
config/                   Cấu hình component; cấu hình GATT ở btconf/gatt_configuration.btconf
edge_impulse_extension/   Model + thư viện Edge Impulse (SDK extension, đã vá)
tools/prepare.py          Script tạo dữ liệu từ ESC-50
docs/images/              Ảnh minh hoạ cho README
sound_alert.slcp          File project Simplicity Studio
```

---

## 🙏 Tham khảo

- K. J. Piczak, *ESC: Dataset for Environmental Sound Classification*, ACM Multimedia 2015.
- Edge Impulse SDK, TensorFlow Lite Micro, CMSIS-NN.
- Silicon Labs Simplicity SDK và gói AI/ML.

**Tác giả:** Trần Minh Đức
