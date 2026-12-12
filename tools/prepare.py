# ===== PHẦN 1: IMPORT =====
import random
import os                          # tạo thư mục, ghép đường dẫn
import numpy as np                 # xử lý mảng số
import pandas as pd                # đọc file CSV
import soundfile as sf             # đọc/ghi file .wav
from scipy.signal import resample_poly   # đổi tần số lấy mẫu

random.seed(42)
# ===== PHẦN 2: CẤU HÌNH =====
RAW  = r"raw\ESC-50-master"        # thư mục ESC-50 sau khi giải nén
OUT  = r"data"                     # thư mục xuất
SR   = 16000                       # tần số đích: 16 kHz
WIN  = SR * 1                      # cửa sổ 1 giây = 16000 mẫu
HOP  = SR // 2                     # trượt 0.5 giây
TEST_FOLD = 5                      # fold 5 làm tập test (20%)

MAP = {                            # category ESC-50 -> nhãn của bạn
    "glass_breaking": "glass", "crying_baby": "baby", "siren": "siren",
    "clock_alarm": "alarm", "dog": "dog",
    "rain": "noise", "wind": "noise", "keyboard_typing": "noise",
    "footsteps": "noise", "vacuum_cleaner": "noise", "clock_tick": "noise",
    "door_wood_knock": "noise", "washing_machine": "noise",
}

# ===== PHẦN 3: HÀM PHỤ =====
def rms(x):                        # năng lượng trung bình của đoạn tín hiệu
    return np.sqrt(np.mean(x ** 2))

# ===== PHẦN 4: XỬ LÝ TỪNG FILE =====
meta = pd.read_csv(os.path.join(RAW, "meta", "esc50.csv"))   # đọc bảng meta
meta = meta[meta.category.isin(MAP)]                         # chỉ giữ các category cần

count = {}                                                   # đếm số mẫu mỗi nhãn
for _, row in meta.iterrows():                               # duyệt từng dòng
    label = MAP[row.category]
    split = "testing" if row.fold == TEST_FOLD else "training"
    os.makedirs(os.path.join(OUT, split), exist_ok=True)

    x, sr = sf.read(os.path.join(RAW, "audio", row.filename))  # đọc wav 44.1 kHz
    x = resample_poly(x, 160, 441)                           # 44100 * 160/441 = 16000 Hz
    peak = rms(x)                                            # mức năng lượng cả file

    step = HOP // 2 if label == "glass" else HOP      # glass trượt 0.25 s, lớp khác 0.5 s
    for i, start in enumerate(range(0, len(x) - WIN + 1, step)):
        seg = x[start:start + WIN]
        if label == "noise" and random.random() > 0.15:   # random() cho số 0..1; > 0.15 thì bỏ (~85%)
            continue
        # lớp sự kiện: bỏ cửa sổ quá yên (năng lượng < 50% trung bình file)
        if label != "noise" and rms(seg) < 0.5 * peak:
            continue
        name = f"{label}.{row.filename[:-4]}_{i}.wav"        # "glass.1-xxx-A_3.wav"
        sf.write(os.path.join(OUT, split, name),
                 (seg * 32767).astype(np.int16), SR)         # lưu int16, 16 kHz
        count[label] = count.get(label, 0) + 1

# ===== PHẦN 5: BÁO CÁO =====
for k, v in sorted(count.items()):
    print(f"{k:6s}: {v} mẫu")