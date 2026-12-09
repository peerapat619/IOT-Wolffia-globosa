#pragma once
// =====================================================================
//  KhaiPum IoT — ไฟล์ตั้งค่า (แก้ไขเฉพาะไฟล์นี้ก่อนอัปโหลด)
// =====================================================================

// ---------- WiFi ----------
#define WIFI_SSID        "YOUR_WIFI_SSID"
#define WIFI_PASS        "YOUR_WIFI_PASSWORD"
#define HOSTNAME         "khaipum"          // เข้าเว็บได้ที่ http://khaipum.local
// ถ้าต่อ WiFi ไม่ได้ ESP32 จะเปิด Access Point สำรองให้เข้า http://192.168.4.1
#define AP_SSID          "KhaiPum-Setup"
#define AP_PASS          "khaipum1234"      // อย่างน้อย 8 ตัวอักษร

// ---------- Telegram แจ้งเตือน (ปล่อยว่าง "" = ปิด) ----------
#define TG_BOT_TOKEN     ""                 // เช่น "123456789:AA...."
#define TG_CHAT_ID       ""                 // เช่น "987654321"
#define DAILY_REPORT_HOUR 8                 // ส่งสรุปรายวันเวลา 08:00 (-1 = ปิด)

// ---------- เวลา ----------
#define TZ_INFO          "<+07>-7"          // เวลาประเทศไทย UTC+7
#define NTP_SERVER       "pool.ntp.org"

// ---------- ขา GPIO ----------
#define PIN_DS18B20      4    // อุณหภูมิน้ำ (OneWire, ต่อ R 4.7k ขึ้น 3.3V)
#define PIN_DHT          13   // อุณหภูมิ/ความชื้นอากาศ DHT22
#define PIN_PH           34   // pH analog (ADC1, ผ่านตัวแบ่งแรงดัน 10k/20k)
#define PIN_TDS          35   // TDS analog (ADC1)
#define PIN_TDS_POWER    23   // จ่ายไฟให้ TDS เฉพาะตอนวัด (-1 = จ่ายไฟตลอด)
#define PIN_FLOAT        27   // ลูกลอยวัดระดับน้ำ (ต่อลง GND, ใช้ pull-up ภายใน)
#define PIN_I2C_SDA      21   // BH1750
#define PIN_I2C_SCL      22

#define PIN_RELAY_AIR    26   // ปั๊มลม
#define PIN_RELAY_CIRC   25   // ปั๊มน้ำหมุนเวียน
#define PIN_RELAY_LED    33   // ไฟ LED ปลูกพืช
#define PIN_RELAY_FILL   32   // ปั๊มเติมน้ำจากถังสำรอง
#define PIN_RELAY_FAN    19   // พัดลมระบายความร้อน (-1 = ไม่ใช้)

#define RELAY_ACTIVE_LOW true // โมดูลรีเลย์ส่วนใหญ่ทำงานเมื่อสั่ง LOW

// ลูกลอย: ค่าที่อ่านได้ "เมื่อน้ำต่ำ" (ขึ้นกับการติดตั้งลูกลอยหงาย/คว่ำ)
// HIGH = สวิตช์เปิดวงจรเมื่อน้ำต่ำ, LOW = สวิตช์ต่อลง GND เมื่อน้ำต่ำ
#define FLOAT_LOW_LEVEL  HIGH
#define FLOAT_DEBOUNCE_MS 2000

// ---------- การสอบเทียบ pH (ดูวิธีใน README) ----------
#define PH_DIVIDER_RATIO 0.6667f  // R2/(R1+R2) = 20k/(10k+20k)
#define PH_CAL_V7        2.50f    // แรงดัน (V) ที่ปลายโพรบเมื่อจุ่ม buffer pH 7.00 (หรือ 6.86)
#define PH_CAL_V4        3.05f    // แรงดัน (V) ที่ปลายโพรบเมื่อจุ่ม buffer pH 4.00
#define PH_CAL_PH7       7.00f    // ใส่ 6.86 ถ้าใช้ buffer 6.86

// ---------- การสอบเทียบ TDS ----------
#define TDS_K            1.00f    // ตัวคูณปรับค่า (เทียบกับน้ำยามาตรฐาน / ปากกา TDS)
#define TDS_WARMUP_MS    200

// ---------- เกณฑ์สภาพน้ำที่เหมาะกับไข่ผำ ----------
#define WATER_TEMP_MIN   20.0f
#define WATER_TEMP_MAX   32.0f
#define PH_MIN           6.0f
#define PH_MAX           7.5f
#define TDS_MIN          100.0f   // ppm — ต่ำกว่านี้ธาตุอาหารเริ่มหมด
#define TDS_MAX          700.0f   // ppm — สูงกว่านี้ปุ๋ยเข้มเกิน/น้ำเสีย

// ---------- ตารางควบคุมอัตโนมัติ ----------
#define LED_ON_HOUR      6        // เปิดไฟ 06:00
#define LED_OFF_HOUR     20       // ปิดไฟ 20:00 (รวม 14 ชม./วัน)

#define AIR_ON_MIN       15       // ปั๊มลม เปิด 15 นาที
#define AIR_OFF_MIN      15       //        ปิด 15 นาที (0 = เปิดตลอด)

#define CIRC_PERIOD_MIN  60       // ปั๊มหมุนเวียน ทำงานทุก 60 นาที
#define CIRC_ON_MIN      5        //               ครั้งละ 5 นาที

#define FILL_MAX_SEC          90  // เติมน้ำได้นานสุดต่อครั้ง (กันน้ำล้น/ปั๊มแห้ง)
#define FILL_MIN_INTERVAL_MIN 10  // เว้นช่วงระหว่างการเติมแต่ละครั้ง
#define WATER_LOW_ALERT_MIN   15  // น้ำต่ำค้างเกินนี้ให้แจ้งเตือน

#define FAN_ON_TEMP      30.0f    // น้ำร้อนถึงนี้ เปิดพัดลม
#define FAN_OFF_TEMP     28.0f    // เย็นลงถึงนี้ ปิดพัดลม

// ---------- อื่น ๆ ----------
#define SENSOR_INTERVAL_MS     5000
#define ALERT_COOLDOWN_MIN     30      // แจ้งเตือนเรื่องเดิมซ้ำได้ทุก 30 นาที
#define ALERT_STARTUP_DELAY_MS 60000   // รอเซนเซอร์นิ่ง 1 นาทีหลังเปิดเครื่อง
