# Инструкция по работе с проектом ESP32_internet_radio_player на сервере

## 1. Подключение к серверу

```bash
ssh radio@79.137.199.80
```

- Пользователь: `radio`
- Аутентификация: по SSH-ключу (пароль не требуется)
- Sudo: без пароля (`sudo <команда>`)

## 2. Рабочая директория проекта

```
/home/radio/ESP32_internet_radio_player/
```

## 3. Активация окружения ESP-IDF

ESP-IDF v5.5.6 установлен в `/opt/esp/esp-idf-v5.5.6`.

Перед каждой сессией работы активируйте окружение:

```bash
cd /home/radio/ESP32_internet_radio_player
. /opt/esp/esp-idf-v5.5.6/export.sh
```

## 4. Сборка проекта

```bash
cd /home/radio/ESP32_internet_radio_player
. /opt/esp/esp-idf-v5.5.6/export.sh
idf.py set-target esp32s3
idf.py build
```

Результат сборки:
- `build/audio_combainer.elf` — исполняемый файл
- `build/audio_combainer.bin` — бинарный образ для прошивки

## 5. Прошивка устройства

Если ESP32-S3 подключён к серверу через USB:

```bash
. /opt/esp/esp-idf-v5.5.6/export.sh
idf.py -p /dev/ttyUSB0 flash
```

Или вручную через esptool:

```bash
python -m esptool --chip esp32s3 -b 460800 --before default_reset --after hard_reset write_flash \
  --flash_mode dio --flash_size 16MB --flash_freq 80m \
  0x0 build/bootloader/bootloader.bin \
  0x8000 build/partition_table/partition-table.bin \
  0x10000 build/audio_combainer.bin
```

## 6. Мониторинг порта

```bash
. /opt/esp/esp-idf-v5.5.6/export.sh
idf.py -p /dev/ttyUSB0 monitor
```

## 7. Очистка сборки

```bash
idf.py fullclean
# или
rm -rf build
```

## 8. Архив проекта

Полная копия исходников проекта (без артефактов сборки):

```
/home/radio/ESP32_internet_radio_player.tar.gz
```

## 9. Резервная копия

```
/home/radio/project_archive/
```

## 10. Полезные команды

| Команда | Описание |
|---------|----------|
| `idf.py menuconfig` | Интерактивная настройка проекта |
| `idf.py build` | Сборка проекта |
| `idf.py clean` | Очистка объектных файлов |
| `idf.py fullclean` | Полная очистка build/ |
| `idf.py flash` | Прошивка устройства |
| `idf.py monitor` | Мониторинг последовательного порта |
| `idf.py size` | Размер прошивки по разделам |

## 11. Версии

- ESP-IDF: **5.5.6** (в `/opt/esp/esp-idf-v5.5.6`)
- Целевой чип: **ESP32-S3**
- Python: 3.12.3
- ОС сервера: Ubuntu 24.04 LTS

## 12. Структура проекта

```
ESP32_internet_radio_player/
├── main/                 # Основной код приложения
│   ├── audio_player.c
│   └── include/
├── components/           # Компоненты ESP-IDF
│   ├── audio_pipeline/
│   ├── audio_source/
│   ├── dlna_renderer/
│   ├── ota/
│   ├── web_server/
│   ├── wifi_sta/
│   └── yandex_music/
├── scripts/              # Скрипты сборки и прошивки
│   ├── build.sh
│   ├── flash.sh
│   └── monitor.sh
├── partitions.csv        # Таблица разделов флеш-памяти
├── sdkconfig.defaults    # Конфигурация Kconfig по умолчанию
├── CMakeLists.txt        # Файл сборки CMake
└── README.md             # Описание проекта
```

## 13. Контакты

- Сервер: `79.137.199.80`
- Пользователь: `radio`
- SSH-ключ: `~/.ssh/id_ed25519` (на локальной машине)
