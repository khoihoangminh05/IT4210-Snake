# SNAKE GAME TRÊN STM32F429I-DISCOVERY

Bài tập lớn môn **Hệ nhúng (IT4210)**, Trường CNTT&TT, ĐH Bách khoa Hà Nội. Đề tài số 23: **Snake**.

![Ảnh các màn hình](docs/screens/sheet_0.png)

## GIỚI THIỆU

**Đề bài:** Trò chơi Snake. Người chơi dùng joystick để điều khiển hướng đi của con rắn. Khi rắn chạm cạnh màn hình, loa và/hoặc động cơ rung được kích hoạt.

**Mục tiêu sản phẩm:** một máy chơi game cầm tay hoàn chỉnh trên kit STM32F429I-DISC1:
- hình ảnh mượt, phản hồi tức thì;
- âm thanh và rung theo từng sự kiện;
- lưu điểm cao khi mất điện;
- CPU tự ngủ khi rảnh (Sleep) và có màn hình chẩn đoán phần cứng.

**Hướng tiếp cận:**
- **Joystick analog 2 trục** đọc bằng ADC1 + DMA vòng (CPU không phải chờ chuyển đổi). Tín hiệu được lọc trung bình, có vùng chết (dead zone) và trễ (hysteresis) để không bị nhảy hướng.
- **Kiến trúc FreeRTOS 4 task** giao tiếp bằng message queue. Logic game, đọc input, phát âm thanh/rung và ghi Flash chạy song song, không task nào làm khựng task khác.
- **Lõi game viết bằng C thuần** (`snake_engine.c`), tách khỏi phần cứng nên kiểm thử tự động được trên PC.
- **Đồ hoạ tự viết** trên LTDC + DMA2D với double buffer trong SDRAM, đổi buffer đúng lúc quét dọc (v-blank) nên không bị xé hình. Toàn bộ UI cũng chạy được trên PC để chụp màn hình.

**Sản phẩm – tính năng:**
1. **Gameplay:**
   - Lưới 19×22 ô; rắn di chuyển mượt (nội suy giữa 2 ô), có mắt và lưỡi.
   - Mồi thường và mồi thưởng (bonus) có thời hạn; tốc độ tăng dần.
   - 4 chế độ chơi:
     - *Classic*: đâm cạnh màn hình là thua (đúng yêu cầu đề);
     - *Obstacles*: thêm vật cản, bố cục thay đổi theo độ khó;
     - *Wrap*: đi qua cạnh màn hình thì xuất hiện ở cạnh đối diện, chỉ thua khi tự cắn thân;
     - *Campaign*: 5 màn (Open Box → Corners → Corridor → Mill → Fortress), ăn đủ 6–10 mồi thì qua màn (+50 điểm), màn sau nhanh hơn.
   - 3 mức độ khó: Easy / Normal / Hard.
2. **Phản hồi theo yêu cầu đề:**
   - Khi **đâm cạnh màn hình**: còi kêu, motor rung mạnh, LED đỏ sáng, khung viền chớp đỏ và màn hình rung.
   - Khi **sắp đâm tường** (cận tường): viền nháy cam, kèm tiếng "tích" và rung nhẹ.
   - Mỗi sự kiện có giai điệu riêng: ăn mồi, kỷ lục mới, đếm ngược…
3. **Nhiều cách điều khiển:**
   - Joystick (chính).
   - Nghiêng/lắc kit (con quay hồi chuyển trên kit).
   - Vuốt hoặc chạm màn hình cảm ứng.
   - Bàn phím PC qua UART.
4. **Lưu trữ:**
   - **Top 3 điểm cao riêng cho từng chế độ** và cài đặt nằm ở Flash nội (không mất khi rút điện). Kiểu ghi nối tiếp (append-log) có CRC, chống mòn Flash.
5. **Năng lượng:** không có việc gì làm thì CPU ngủ (Sleep, lệnh WFI); % CPU được đo và hiển thị. Nhóm không dùng Standby vì máy chơi game không chơi nữa thì tắt nguồn.
6. **Giao diện:**
   - 7 theme: *Neon*, *Nokia*, *Forest*, *Cyber*, *Lava*, *Ocean*, *Amber*.
   - Màn hình **Diagnostics**: ADC joystick trực tiếp, gyro, touch, heap/stack FreeRTOS, % CPU, FPS, số lần khởi động, nút test loa và motor.

## TÁC GIẢ

- Tên nhóm: **Snake – IT4210**
- Thành viên trong nhóm:

| STT | Họ tên | MSSV | Công việc |
|--:|--|--|--|
| 1 | Nguyễn Đình Đăng Dương | 20230022 | Cấu hình CubeMX và clock, kiến trúc FreeRTOS, tích hợp hệ thống, đo đạc và gỡ lỗi trên kit |
| 2 | Hoàng Minh Khôi | 20230042 | Phần cứng và nối dây, đọc joystick (ADC + DMA), nút bấm và ngắt EXTI, còi và motor rung (PWM) |
| 3 | Nguyễn Ngọc Toàn | 20230073 | Lõi game và máy trạng thái, lưu điểm cao vào Flash, kiểm thử tự động |
| 4 | Nguyễn Thanh Tú | 20230075 | Đồ hoạ (LTDC + DMA2D), giao diện và 7 theme, chế độ Wrap / Campaign, tinh chỉnh motor và điều khiển nghiêng |

### Phân chia công việc chi tiết

**Nguyễn Đình Đăng Dương – Hệ thống và tích hợp**
- Cấu hình chip bằng CubeMX (`IT4210-Snake.ioc`): cây clock 180 MHz, chọn chân, mức ưu tiên ngắt NVIC, TIM6 làm timebase cho HAL.
- Thiết kế kiến trúc FreeRTOS: 4 task, 3 hàng đợi, mức ưu tiên và kích thước stack (`Core/Src/freertos.c`, `Core/Inc/FreeRTOSConfig.h`).
- Viết lớp tích hợp: khởi động ứng dụng, tạo đối tượng RTOS, vòng lặp gameTask, lớp `port` nối lõi game với phần cứng (`App/Src/app_tasks.c`).
- Log UART và lệnh điều khiển từ PC (`log.c`); đo % CPU, nguyên nhân reset, số lần khởi động (`power.c`); màn hình Diagnostics.
- Đo FPS, CPU, heap trên kit thật; gỡ các lỗi phần cứng (jumper CN4, xung đột DMA giữa SDRAM và ADC, pixel clock sai gây 131 FPS).

**Hoàng Minh Khôi – Phần cứng, đầu vào và phản hồi**
- Chọn linh kiện, lắp mạch, lập bảng nối dây và quy ước màu dây; chọn chân không trùng với LCD, SDRAM, cảm ứng, gyro của kit.
- Đọc joystick: ADC1 quét 2 kênh + DMA vòng, trung bình mẫu, hiệu chỉnh tâm, vùng chết có trễ (`input.c`).
- Nút SW và B1: ngắt EXTI đánh thức inputTask, chống dội 30 ms, phân biệt bấm ngắn và nhấn giữ; đọc cảm ứng (I2C) và gyro (SPI).
- Còi và motor: PWM trên TIM3 (đổi tần số để phát nốt) và TIM4 (đổi duty để chỉnh lực rung), các mẫu âm thanh và rung, LED báo (`feedback.c`).
- Nạp và kiểm tra trên kit: hướng joystick, còi active-low, rung khi đâm tường.

**Nguyễn Ngọc Toàn – Lõi game, lưu trữ và kiểm thử**
- Luật chơi thuần C, không phụ thuộc phần cứng: di chuyển, ăn mồi, mồi thưởng, va chạm, tăng tốc theo thời gian thật (`snake_engine.c`).
- Máy trạng thái ứng dụng: splash, menu, đếm ngược, chơi, tạm dừng, game over, bảng điểm, cài đặt (`app_core.c`).
- Lưu điểm cao và cài đặt vào Flash sector 23: ghi nối tiếp, CRC32 phần cứng, an toàn khi mất điện giữa chừng (`storage.c`).
- Bộ kiểm thử tự động chạy trên PC (285 phép thử) và chương trình tự chụp ảnh màn hình (`tests/`).

**Nguyễn Thanh Tú – Đồ hoạ, giao diện và chế độ chơi**
- Màn hình: double buffer trong SDRAM, đổi bộ đệm ở v-blank qua ngắt LTDC, tô và chép khối bằng DMA2D (`display.c`).
- Thư viện vẽ và toàn bộ giao diện các màn hình (`gfx.c`, `ui.c`).
- 7 theme màu: Neon, Nokia, Forest, Cyber, Lava, Ocean, Amber (`theme.c`).
- Chế độ Wrap (xuyên tường) và Campaign (5 màn), bảng top 3 riêng cho từng chế độ.
- Tinh chỉnh mức rung tối thiểu của motor và chiều điều khiển bằng nghiêng kit.

**Cả nhóm:** thống nhất đề tài và kiến trúc, chạy thử trên kit, viết báo cáo, làm slide và quay video demo.

## MÔI TRƯỜNG HOẠT ĐỘNG

**Kit chính:** STM32F429I-DISC1. Trên kit có sẵn:
- MCU STM32F429ZIT6: Cortex-M4F chạy 180 MHz, 2 MB Flash, 256 KB RAM;
- màn hình TFT 2.4" 240×320 (ILI9341) có cảm ứng điện trở (STMPE811);
- SDRAM 8 MB;
- con quay hồi chuyển I3G4250D / L3GD20;
- nút USER (B1), LED LD3 (xanh lá) và LD4 (đỏ);
- ST-LINK/V2-B để nạp, debug và cổng COM ảo.

**Phần mềm:**
- STM32CubeIDE 2.0 và STM32CubeMX (file `IT4210-Snake.ioc`);
- STM32Cube FW_F4 V1.28.1: HAL, BSP STM32F429I-Discovery, FreeRTOS (CMSIS-RTOS v2);
- terminal UART (Hercules, PuTTY…) 115200 8N1.

**Linh kiện (Bill of materials):**

| STT | Tên linh kiện | Ý nghĩa | Giá tham khảo |
|--:|--|--|--:|
| 1 | Kit STM32F429I-DISC1 | Vi điều khiển, màn hình, cảm ứng, gyro | (mượn của lab) |
| 2 | Module joystick KY-023 (2 trục + nút nhấn) | Điều khiển hướng đi | 15–25k |
| 3 | Module còi thụ động MH-FMD (3 chân VCC / I/O / GND, kích mức thấp), cấp 3 V | Phát âm thanh / giai điệu (PWM) | 5–15k |
| 4 | Module motor rung (3 chân IN / VCC / GND: động cơ rung + transistor + diode), hoặc motor rung 1027 + 2N2222/S8050 + diode 1N4148 + R 1 kΩ | Rung khi va chạm | 15–30k |
| 5 | Dây cắm (jumper) đực–cái / cái–cái, breadboard mini | Nối dây | 20–40k |
| 6 | Cáp USB Mini-B (thường đi kèm kit) | Cấp nguồn, nạp code | – |
| | **Tổng (ngoài kit)** | | **≈ 60–110k VNĐ** |

> Lưu ý: dùng **còi thụ động**, không dùng còi chủ động. Còi chủ động chỉ kêu 1 tần số cố định nên không phát được giai điệu (nếu lỡ mua còi chủ động thì đặt `BUZZER_PASSIVE 0`). Module MH-FMD kêu khi chân I/O ở mức 0, nên VCC phải cấp **3 V** (cấp 5 V thì chân GPIO 3.3 V không tắt được còi); `BUZZER_ACTIVE_LOW 1` đảo PWM cho đúng.

## SƠ ĐỒ SCHEMATIC

| STM32F429 (chân) | Chức năng trong MCU | Module ngoại vi |
|--|--|--|
| **PC3** | ADC1_IN13 | Joystick **VRx** |
| **PA5** | ADC1_IN5 | Joystick **VRy** |
| **PG2** | GPIO vào, kéo lên, EXTI2 sườn xuống | Joystick **SW** (nút nhấn cần) |
| **3V** | – | Joystick **+5V/VCC** (cấp **3 V**, KHÔNG cấp 5 V, vì ADC chỉ đo được tối đa 3.3 V) |
| **GND** | – | Joystick GND, buzzer GND, motor GND |
| **PB4** | TIM3_CH1 PWM (tần số = nốt nhạc) | **Buzzer** (+), hoặc chân I/O của module buzzer |
| **PB7** | TIM4_CH2 PWM 20 kHz (duty = lực rung) | Chân **IN** của module motor (hoặc qua R 1 kΩ vào cực B của transistor) |
| **5V** | – | VCC module motor (motor ăn dòng ~80 mA, không lấy trực tiếp từ chân GPIO) |
| PA0 | Nút USER B1, EXTI0 | (trên kit) Chọn / tạm dừng / tiếp tục |
| PG13 / PG14 | GPIO ra | (trên kit) LED LD3 xanh lá / LD4 đỏ |
| PA9 / PA10 | USART1 TX / RX | (trên kit) cổng COM ảo của ST-LINK |

### Quy ước màu dây

Cả nhóm dùng chung bảng màu dưới đây. Nhìn màu là biết dây nào đi đâu, lắp lại hay kiểm tra chập đều nhanh. Quan trọng nhất là **không bao giờ nhầm 3V với 5V**.

| Màu dây | Tín hiệu | Từ (module) | Đến (kit) |
|--|--|--|--|
| ⚫ **Đen** | GND (mass chung) | GND của joystick, buzzer, motor | **GND** |
| 🔴 **Đỏ** | Nguồn **3V** | +5V/VCC joystick, VCC buzzer | **3V** |
| 🟠 **Cam** | Nguồn **5V** (chỉ cho motor) | VCC module motor | **5V** |
| 🟡 **Vàng** | Trục X joystick (analog) | VRx | **PC3** |
| 🟢 **Xanh lá** | Trục Y joystick (analog) | VRy | **PA5** |
| ⚪ **Trắng** | Nút nhấn joystick | SW | **PG2** |
| 🔵 **Xanh dương** | PWM còi | I/O buzzer | **PB4** |
| 🟣 **Tím** | PWM motor rung | IN module motor | **PB7** |

Nguyên tắc:
- **Đỏ = 3V, cam = 5V.** Không dùng dây đỏ cho 5V. Khi dùng breadboard thì dán nhãn "3V" và "5V" lên 2 đường nguồn.
- **Rút USB trước khi cắm hoặc rút dây.**
- Hết dây đúng màu thì dùng màu khác, nhưng dán băng dính ghi tên tín hiệu lên 2 đầu dây.
- **Jumper trên kit**: CN4 phải có 2 jumper (chân 1-2 và 3-4); JP3 (IDD) phải có jumper. Xem mục "Vấn đề gặp phải" bên dưới.

Các chân trên đã được đối chiếu để **không trùng** với chân mà kit đang dùng cho LCD, SDRAM, touch và gyro. Riêng PG2 là FMC_A12 nhưng SDRAM trên kit chỉ dùng A0–A11, nên PG2 dùng tự do được.

Mạch motor rung khi không dùng module (bắt buộc có diode chống dòng ngược):

```
 5V ──┬──────────────┐
      │            (motor)
   1N4148 (K ở 5V)   │
      └──────────────┤
                     C
 PB7 ──[1kΩ]──── B  2N2222 / S8050
                     E
 GND ────────────────┘
```

Motor rung ERM cần khoảng 60–70 % công suất mới thắng được ma sát tĩnh để bắt đầu quay. Vì vậy `out_motor()` quy đổi mọi mức rung khác 0 (1–100 %) sang khoảng `MOTOR_MIN_DUTY`–100 % (mặc định 68 %, chỉnh trong `app_config.h`). Nhờ đó cả những rung nhẹ như khi ăn mồi cũng chắc chắn làm motor quay.

Quy ước hướng joystick: nếu gạt mà rắn đi ngược hướng, xem giá trị ADC trực tiếp trên màn hình **Diagnostics**, rồi sửa `JOY_INVERT_X / JOY_INVERT_Y / JOY_SWAP_XY` trong `App/Inc/app_config.h`.

## TÍCH HỢP HỆ THỐNG

### Phần cứng

| Thành phần | Vai trò |
|--|--|
| Joystick (ADC1 + DMA2 Stream0 vòng) | Thiết bị vào chính: 2 kênh được chuyển đổi liên tục và DMA tự chép vào RAM |
| Nút SW (PG2) và B1 (PA0), ngắt EXTI | Chọn, tạm dừng. Ngắt đánh thức InputTask ngay lập tức; chống dội làm bằng phần mềm |
| Màn hình TFT (LTDC + DMA2D + SDRAM) | LTDC tự quét frame buffer trong SDRAM ra màn hình; DMA2D tô và chép khối ảnh thay CPU |
| Cảm ứng STMPE811 (I2C3) | Chạm vào menu, vuốt để đổi hướng, nút trên HUD |
| Gyro I3G4250D/L3GD20 (SPI5) | Chế độ điều khiển bằng cách lắc/nghiêng kit |
| Buzzer (TIM3 PWM) và motor (TIM4 PWM) | Âm thanh nhiều tần số; rung có thể chỉnh lực |
| RNG (bộ sinh số ngẫu nhiên phần cứng) | Vị trí mồi ngẫu nhiên thật |
| CRC (phần cứng) | Kiểm tra toàn vẹn bản ghi trong Flash |
| Flash sector 23, RTC backup registers | Lưu điểm cao, cài đặt, bộ đếm số lần khởi động |
| USART1 | Ghi log (telemetry) và điều khiển bằng bàn phím PC |

### Phần mềm

Các task FreeRTOS chạy trên MCU:

| Task | Ưu tiên | Chu kỳ / kích hoạt | Nhiệm vụ |
|--|--|--|--|
| `inputTask` | AboveNormal | 10 ms, hoặc ngay khi có ngắt EXTI | Đọc joystick, nút, touch, gyro; gửi `InputEvent` |
| `feedbackTask` | AboveNormal | Khi có tin trong queue | Phát mẫu âm thanh/rung/LED theo độ ưu tiên |
| `gameTask` | Normal | ~60 FPS, đồng bộ v-blank | Máy trạng thái ứng dụng, lõi game, vẽ khung hình |
| `storageTask` | BelowNormal | Khi có yêu cầu lưu | Ghi Flash (thao tác chậm, ~ms đến s) |
| Idle (+ hook) | thấp nhất | Khi không có việc | `WFI`: CPU ngủ (Sleep); đo % CPU |

Luồng dữ liệu giữa các task:

```
 Joystick/ADC-DMA ┐
 Nút (EXTI) ──────┤                  g_inputQueue
 Touch (I2C3) ────┼──► inputTask ───────────────────┐
 Gyro (SPI5) ─────┘                                 ▼
 UART RX (ngắt) ──────────────────────────────►  gameTask ──► LTDC/DMA2D ──► LCD
                                                 │      │
                              g_feedbackQueue    │      │  g_storageQueue
                     feedbackTask ◄──────────────┘      └──────► storageTask ──► Flash
                     (TIM3 buzzer, TIM4 motor, LED)
```

Cấu trúc mã nguồn (mọi code do nhóm viết nằm trong `App/`; code do CubeMX sinh ra chỉ được thêm lời gọi trong các vùng `USER CODE`):

| File | Nội dung | Chạy trên |
|--|--|--|
| `App/Src/snake_engine.c` | Luật chơi: di chuyển, va chạm, mồi, bonus, vật cản, tăng tốc, chế độ Wrap và Campaign | MCU + PC (test) |
| `App/Src/app_core.c` | Máy trạng thái: Splash → Menu → Countdown → Play → Pause / Crash → GameOver, Scores, Diag | MCU + PC |
| `App/Src/ui.c`, `gfx.c`, `theme.c` | Vẽ toàn bộ giao diện vào frame buffer RGB565; bảng màu 7 theme | MCU + PC |
| `App/Src/display.c` | LTDC double buffer, đổi buffer ở v-blank, tăng tốc bằng DMA2D | MCU |
| `App/Src/input.c` | Joystick, nút, touch, gyro | MCU |
| `App/Src/feedback.c` | Bảng mẫu âm thanh và rung | MCU |
| `App/Src/storage.c` | Bản ghi Flash và backup register | MCU |
| `App/Src/power.c` | Nguyên nhân reset, backup register, đo % CPU | MCU |
| `App/Src/log.c` | UART TX dạng ring buffer (không chặn), phím điều khiển từ PC | MCU |
| `App/Src/app_tasks.c` | Tạo queue, gameTask, lớp `port_*` nối lõi game với phần cứng | MCU |
| `tests/` | Unit test lõi game và bộ mô phỏng render màn hình trên PC | PC |

**Vì sao không dùng TouchGFX?** Kế hoạch ban đầu dự kiến dùng TouchGFX. Nhóm chuyển sang tự viết thư viện đồ hoạ nhỏ trên BSP + DMA2D vì:
- toàn bộ mã nằm trong một project CubeIDE, build được bằng dòng lệnh, không phụ thuộc TouchGFX Designer;
- hiệu ứng động của rắn (nội suy, đổi màu, rung khung hình) vẽ trực tiếp dễ hơn;
- cùng một mã UI chạy được trên PC để kiểm thử và chụp ảnh;
- hiểu rõ từng tầng: LTDC, DMA2D, frame buffer, đồng bộ v-blank.

**Tiết kiệm năng lượng (chương 6):** FreeRTOS gọi `vApplicationIdleHook` khi không task nào sẵn sàng. Hook thực hiện `__WFI()`, lõi CPU dừng clock cho tới ngắt kế tiếp (tick, LTDC, EXTI…). % CPU được đo bằng bộ đếm chu kỳ DWT->CYCCNT. Khi chơi, CPU chỉ bận khoảng 30–37 %, phần còn lại là ngủ.

Bản đầu có thêm chế độ **Standby** (tự vào sau 60 s không thao tác, lưu ván vào Backup SRAM, đánh thức bằng B1). Nhóm đã bỏ chế độ này: kit cắm nguồn USB, không chơi nữa thì rút điện, nên Standby chỉ làm code phức tạp mà không có lợi thực tế.

**Lưu trữ bền vững:** sector 23 (128 KB, ở bank 2) chứa chuỗi bản ghi 120 byte `{magic, seq, settings, top3 × 4 chế độ, CRC32}`.
- Mỗi lần lưu, bản ghi mới được ghi vào **ô trống kế tiếp**. Chỉ khi đầy (~1090 lần lưu) mới xoá sector, nên Flash rất lâu mòn.
- Khi khởi động, chương trình đọc bản ghi hợp lệ cuối cùng.
- Flash 2 bank cho phép xoá bank 2 trong khi chương trình vẫn chạy ở bank 1.

## ĐẶC TẢ HÀM

```C
/**
 * Khởi tạo một ván chơi mới.
 * @param g      trạng thái ván chơi (thân rắn dạng ring buffer, bitmap ô bị chiếm)
 * @param mode   MODE_CLASSIC / MODE_OBSTACLES / MODE_WRAP / MODE_CAMPAIGN
 * @param level  LEVEL_EASY/NORMAL/HARD: tốc độ ban đầu và bố cục vật cản
 * @param rnd    hàm sinh số ngẫu nhiên (trên kit: bộ RNG phần cứng; trên PC: giả ngẫu nhiên)
 * @param ctx    tham số truyền cho rnd
 */
void snake_init(SnakeGame *g, GameMode mode, Level level, SnakeRandFn rnd, void *ctx);

/**
 * Yêu cầu đổi hướng. Có hàng đợi 2 bước để bấm nhanh "lên rồi trái" vẫn ăn.
 * Từ chối quay đầu 180° và hướng trùng với hướng cuối trong hàng đợi.
 * @return 1 nếu được nhận, 0 nếu bị từ chối
 */
int snake_set_dir(SnakeGame *g, Dir d);

/**
 * Cho thời gian trôi; khi đủ step_ms thì rắn đi 1 ô.
 * @param elapsed_ms thời gian từ lần gọi trước
 * @return bitmask sự kiện SNK_EVT_* (ATE_FOOD, NEAR_WALL, DIED, WON, STAGE_CLEAR...)
 */
uint32_t snake_update(SnakeGame *g, uint32_t elapsed_ms);

/** Gửi một sự kiện phản hồi (còi/rung/LED) sang FeedbackTask, không chờ. */
void port_feedback(FeedbackEvent e);

/**
 * Thêm điểm vào top 3 của chế độ `mode` (mỗi chế độ một bảng riêng).
 * @return thứ hạng 0..2 nếu lọt top, -1 nếu không
 */
int hs_insert(HighScores *hs, uint32_t score, uint16_t length, uint8_t level, uint8_t mode);

/** Lưu cài đặt + top 3: ghi ngay vào backup register, còn Flash do StorageTask ghi sau. */
void port_save(const Settings *s, const HighScores *hs);

/** Đổi frame buffer ở lần quét dọc kế tiếp; chặn tối đa 1 khung hình (~15 ms). */
void display_swap(void);
```

Cách điều khiển:

| Thao tác | Menu | Đang chơi | Pause / Game over |
|--|--|--|--|
| Gạt joystick | Di chuyển mục chọn (giữ để lặp), trái/phải đổi giá trị | Đổi hướng rắn | Chọn mục |
| Nhấn cần joystick (SW) | Chọn | Tạm dừng | Chọn |
| Nút B1 | Chọn | Tạm dừng | Tiếp tục |
| Màn High scores | Gạt trái/phải: đổi chế độ; giữ SW 1 s rồi nhấn SW: xoá điểm chế độ đó | | |
| Chạm / vuốt màn hình | Chạm vào mục | Vuốt hoặc chạm cạnh đầu rắn để đổi hướng; nút loa/pause trên HUD | Chạm vào mục |
| Phím UART | `w a s d` / mũi tên, `space` = SW, `b` = B1, `i` = thông tin hệ thống, `X` = xoá toàn bộ điểm | | |

## KẾT QUẢ

### Kiểm thử tự động (trên PC)

```
make -C tests          # 19 test, 285 phép kiểm tra lõi game: PASS 100%
make -C tests screens  # chạy chính mã UI, xuất ảnh mọi màn hình ra tests/screens/
```

Các trường hợp được kiểm thử:
- ăn mồi thì dài thêm;
- đâm 4 cạnh tường, tự cắn thân, đâm vật cản;
- chặn quay đầu 180°, hàng đợi 2 hướng;
- cảnh báo cận tường chỉ báo 1 lần;
- bonus hết hạn, tăng tốc, thắng khi đầy lưới;
- chế độ Wrap đi xuyên 4 cạnh, Campaign qua màn và thắng sau màn 5;
- mồi không bao giờ xuất hiện trên thân rắn hay vật cản;
- phát hiện trạng thái ván chơi bị hỏng (`snake_validate`).

### Ảnh màn hình

Ảnh được render bằng **chính mã nguồn chạy trên kit**, qua bộ mô phỏng `tests/render_screens.c`.

| | | | |
|--|--|--|--|
| ![](docs/screens/01_splash.png) Khởi động | ![](docs/screens/02_menu.png) Menu chính | ![](docs/screens/03_countdown.png) Đếm ngược | ![](docs/screens/04_play.png) Đang chơi (Neon) |
| ![](docs/screens/05_play_bonus.png) Mồi thưởng + thanh thời gian | ![](docs/screens/06_near_wall.png) Cảnh báo cận tường (viền cam) | ![](docs/screens/08_crash.png) Đâm tường: viền đỏ, rung khung + còi + motor | ![](docs/screens/10_gameover.png) Game over, kỷ lục |
| ![](docs/screens/07_pause.png) Tạm dừng | ![](docs/screens/11_scores.png) Top 3 (Classic) | ![](docs/screens/22_scores_wrap.png) Top 3 riêng chế độ Wrap | ![](docs/screens/12_diag.png) Diagnostics |
| ![](docs/screens/13_play_wrap.png) Chế độ Wrap (theme Cyber, viền nét đứt) | ![](docs/screens/14_campaign_stage_clear.png) Campaign: qua màn 2 | ![](docs/screens/18_play_campaign.png) Campaign (theme Forest) | ![](docs/screens/15_menu_nokia.png) Menu theme Nokia |
| ![](docs/screens/16_play_nokia_obstacles.png) Theme Nokia + vật cản | ![](docs/screens/17_play_neon_obstacles.png) Chế độ vật cản (Hard) | ![](docs/screens/19_theme_lava.png) Theme Lava | ![](docs/screens/20_theme_ocean.png) Theme Ocean |

### Trên kit thật

*(Nhóm bổ sung ảnh chụp mạch và video demo tại đây.)*

Các tính năng đã kiểm tra trên kit thật (kit STM32F429I-DISC1 + joystick KY-023 + module còi MH-FMD + module motor rung):

| Hạng mục | Kết quả |
|--|--|
| Joystick 4 hướng, nút SW, nút B1 | Đúng hướng, tâm đo được (2021, 2029) / 4095 |
| **Đâm cạnh màn hình** | **Còi kêu + motor rung + LED đỏ + viền chớp đỏ** |
| Còi phát giai điệu (nút BUZZER ở Diagnostics) | 8 nốt Đô → Đô cao, nghe rõ cao độ khác nhau |
| Motor rung nhẹ khi ăn mồi / cận tường | Quay được nhờ `MOTOR_MIN_DUTY` |
| Gyro (điều khiển bằng nghiêng kit) | Nhận chip I3G4250D (ID 0xD3) |
| Lưu điểm cao qua reset / rút điện | Giữ nguyên (đọc lại từ Flash) |
| Log UART khi còi/motor đang chạy | Sạch, không nhiễu |

| Hạng mục đo | Kết quả |
|--|--|
| Kích thước firmware (-Og) | ~90 KB Flash, ~57 KB RAM tĩnh (gồm heap FreeRTOS 40 KB) |
| FPS | 66 (khớp tần số quét của LCD ở clock điểm ảnh 6 MHz) |
| % CPU khi chơi / ở menu | ~30–37 % / ~38 % (phần còn lại CPU ngủ bằng WFI) |
| Heap FreeRTOS còn trống | ~26 KB / 40 KB |
| Dòng tiêu thụ khi chơi / ở menu (đo qua jumper JP3 IDD) | *(mA)* |

### Vấn đề gặp phải khi chạy trên kit thật và cách khắc phục

| Hiện tượng | Nguyên nhân | Cách sửa |
|--|--|--|
| Không nạp được code, ST-LINK báo *"Unable to get core ID"* | Jumper **CN4** cắm sai (1 jumper nối chân 2-3), làm đứt đường SWCLK/SWDIO | CN4 phải có **2 jumper: chân 1-2 và 3-4** |
| Joystick đọc luôn bằng 0, rắn không đổi hướng (nút bấm vẫn chạy) | BSP SDRAM (được `BSP_LCD_Init` gọi) cấu hình lại **DMA2 Stream0** sang kiểu memory-to-memory. Đây cũng là stream CubeMX giao cho ADC1 | `input_init_hw()` gọi lại `HAL_DMA_DeInit/HAL_DMA_Init(&hdma_adc1)` sau khi khởi tạo LCD (phát hiện bằng cách đọc trực tiếp thanh ghi `ADC1->DR` = 2019, còn `DMA2_Stream0->CR` thì đã bị đổi) |
| FPS = 131 thay vì ~65 | BSP tính PLLSAI cho đầu vào PLL 1 MHz (PLLM = 8), project dùng PLLM = 4 (2 MHz), nên clock điểm ảnh bị gấp đôi (12 MHz) | `display_init()` tính lại `PLLSAIN` theo PLLM thực tế, ra đúng 6 MHz |
| Motor rung không quay khi rung nhẹ (ăn mồi, cận tường) | Motor ERM cần ~60–70 % công suất mới khởi động được; mức 25–55 % chỉ làm motor kêu rè | `out_motor()` quy đổi mức rung khác 0 sang 68–100 % (`MOTOR_MIN_DUTY`) |
| % CPU luôn bằng 0 | Sau WFI, ngắt và việc chuyển task chạy *trước* khi idle hook đọc lại CYCCNT, nên thời gian chạy của gameTask bị tính nhầm là thời gian ngủ | Tắt PRIMASK quanh lệnh WFI: CPU vẫn thức dậy khi có ngắt, nhưng ngắt chỉ được phục vụ sau khi đã đo xong |

### Build và nạp

1. Mở STM32CubeIDE, chọn **File → Import → Existing Projects into Workspace**, chọn thư mục `IT4210-Snake`.
2. **Build** (Ctrl+B), rồi **Run/Debug** qua ST-LINK.
3. Mở terminal COM của ST-LINK ở 115200 baud để xem log.

Nếu sửa file `.ioc` bằng CubeMX thì chỉ cần **GENERATE CODE**. Code của nhóm nằm ở `App/` và trong các vùng `USER CODE`, nên không bị xoá.
