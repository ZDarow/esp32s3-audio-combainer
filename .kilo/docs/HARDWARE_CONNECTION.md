# Подключение аппаратного обеспечения — P1

## Устройство
ESP32-S3 DevKitC (QFN56, ревизия v0.2) + PCM5102A (I2S DAC)

## Схема подключения

| ESP32-S3 GPIO | PCM5102A | Назначение | Цвет провода | Примечание |
|---------------|----------|------------|--------------|------------|
| 3V3 | VIN | Питание 3.3 В | Красный | Питание DAC |
| G | GND | Земля | Чёрный | Общая земля |
| GPIO4 | LCK | LRCK / Word Select (I2S WS) | Белый | Выбор канала L/R |
| GPIO5 | BCK | Bit Clock (I2S BCLK) | Белый | Тактовый битовый сигнал |
| GPIO6 | DIN | Data In (I2S TX, ESP → DAC) | Белый | Аудиоданные на DAC |
| — | SCK | Не подключён (NC) | — | Внутренний генератор тактов PCM5102A |

## Важные замечания

1. **SCK не подключать к GND** — PCM5102A имеет внутренний генератор тактовой частоты. Замыкание SCK на землю выведет DAC из строя.
2. **PCM5102A не имеет I2C интерфейса** — настройка кодек через I2C не требуется. Громкость регулируется только программно (цифровой gain).
3. **GPIO маппинг в коде** — GPIO4=WS, GPIO5=BCLK, GPIO6=DOUT, MCLK=NC.

## Настройка I2S в коде (ESP-IDF v5.5.6)

```c
i2s_std_config_t std_cfg = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(44100),
    .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
        .mclk = GPIO_NUM_NC,
        .bclk = GPIO_NUM_5,
        .ws   = GPIO_NUM_4,
        .dout = GPIO_NUM_6,
        .din  = GPIO_NUM_NC,
        .invert_flags = {
            .mclk_inv = false,
            .bclk_inv = false,
            .ws_inv = false,
        },
    },
};
```

## Проверка чипа

```
esptool flash-id
Chip type: ESP32-S3 (QFN56) (revision v0.2)
Features: Wi-Fi, BT 5 (LE), Dual Core + LP Core, 240MHz, Embedded PSRAM 8MB
Flash: 16MB, quad, 3.3V
Port: /dev/ttyACM0
```

## Статус P1

| Подпункт | Описание | Статус |
|----------|----------|--------|
| P1.1 | Выбор аппаратного стека | ✅ |
| P1.2 | Схема подключения I2S | ✅ |
| P1.3 | Инициализация I2S драйвера | 🔄 |
| P1.4 | Настройка кодек через I2C | ⏭️ не требуется (PCM5102A без I2C) |
| P1.5 | Первое звуковое выведание | ⏳ |
