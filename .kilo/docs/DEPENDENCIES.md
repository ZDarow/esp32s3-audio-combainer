# Отчёт по зависимостям, статусу ПО и настройке окружения — Аудиокомбайн на ESP32-S3

**Дата:** 02.12.2026  
**Проект:** ESP32_internet_radio_player  
**ОС:** Linux Mint 22.3 (Zena), x86_64, ядро 7.0.0-44-generic  
**Ресурсы:** 15 GiB RAM, 8 ядер CPU, 77 GiB свободно на диске

---

## 1) Реестр необходимых зависимостей с обоснованием

### Сборка и прошивка ESP32-S3

| Инструмент | Назначение | Обоснование (производительность / безопасность / совместимость) |
|------------|------------|-----------------------------------------------------------------|
| ESP-IDF (release/v5.0+, рекомендуется v5.5 или v6.1) | Основная среда разработки, система сборки CMake/Ninja, компилятор xtensa-esp32s3-elf | Производительность: нативная поддержка Dual-core LX7, DMA, PSRAM. Безопасность: официальные патчи Espressif, подписанные бинарники. Совместимость: единственный официальный фреймворк для ESP32-S3, требуется для ESP-ADF. |
| ESP-ADF (последняя стабильная) | Аудиопайплайн: декодеры MP3/AAC/FLAC/WAV/Ogg, i2s_stream, http_stream, DLNA пример | Производительность: оптимизирован под ESP32 аудио, DMA-кольцевые буферы. Безопасность: поддержка HTTPS/TLS через mbedTLS. Совместимость: требует ESP-IDF v5.0+. |
| esptool | Прошивка чипа через UART | Производительность: быстрая запись flash. Безопасность: проверка контрольных сумм. Совместимость: стандарт Espressif для всех чипов. |
| CMake / Ninja | Система сборки ESP-IDF | Производительность: инкрементальная сборка, параллельная компиляция (8 ядер). Совместимость: требуется ESP-IDF. |
| xtensa-esp32s3-elf / esp32s3-elf toolchain | Кросс-компилятор под ESP32-S3 | Производительность: оптимизация под архитектуру LX7. Совместимость: входит в ESP-IDF. |

### Разработка и отладка

| Инструмент | Назначение | Обоснование |
|------------|------------|-------------|
| Python 3.12+ + pip | Скрипты сборки, esptool, управление окружением | Производительность: быстрые скрипты автоматизации. Безопасность: виртуальные окружения изолируют зависимости. |
| Git 2.43+ | Контроль версий, работа с репозиторием | Безопасность: подписанные коммиты, ветвление. Совместимость: стандарт индустрии. |
| minicom / screen | Serial monitor для отладочного вывода ESP32-S3 | Производительность: реальный просмотр логов. Совместимость: работа с /dev/ttyUSB*. |
| PlatformIO Core (pio) | Альтернативная среда сборки, управление библиотеками | Производительность: unified build, библиотечный менеджер. Совместимость: альтернатива ESP-IDF для Arduino-кода. |
| openocd | JTAG-отладка, пошаговая отладка, анализ зависаний | Производительность: точка останова, анализ состояния памяти. Безопасность: отладка без вывода секретов в логи. |
| tshark / Wireshark | Анализ SSDP, SOAP, GENA, HTTP трафика DLNA | Производительность: фильтрация трафика в реальном времени. Совместимость: проверка DLNA протоколов. |
| dfu-util | Прошивка через DFU режим (альтернатива UART) | Совместимость: поддержка чипов с DFU загрузчиком. |

### Веб-интерфейс и API

| Инструмент | Назначение | Обоснование |
|------------|------------|-------------|
| Node.js + npm | Сборка UI (Vue.js 3 / Vanilla JS), линтинг, тестирование | Производительность: быстрая сборка frontend. Совместимость: ESP-IDF пример restful_server использует Vue.js. |
| curl / wget | Тестирование REST endpoints | Производительность: быстрое проверение API. Безопасность: поддержка HTTPS. |
| JSON Patch валидатор | Проверка диффов состояния (RFC 6902) | Безопасность: валидация операций patch перед применением. |

---

## 2) Статус уже установленного ПО

### ✅ Установлено и готово к использованию

| Инструмент | Версия | Путь | Статус |
|------------|--------|------|--------|
| Python 3 | 3.12.3 | `/home/mi/pygpsclient/bin/python3` | Установлен (в venv) |
| pip | 26.2.1 | `/home/mi/pygpsclient/bin/pip3` | Установлен |
| Git | 2.43.0 | `/usr/bin/git` | Установлен |
| Node.js | v24.19.0 | `/home/mi/.nvm/versions/node/v24.19.0/bin/node` | Установлен (через nvm) |
| npm | 12.0.2 | `/home/mi/.nvm/versions/node/v24.19.0/bin/npm` | Установлен |
| npx | 12.0.2 |同上 | Установлен |
| Docker | 29.10.1 | `/usr/bin/docker` | Установлен |
| Make | 4.3 | `/usr/bin/make` | Установлен |
| CMake | 3.28.3 | — | Установлен |
| Ninja | 1.11.1 | — | Установлен |
| gcc / g++ | 13.3.0 | — | Установлен (хостовый) |
| curl | 8.5.0 | `/usr/bin/curl` | Установлен |
| wget | 1.21.4 | `/usr/bin/wget` | Установлен |
| esptool | (deprecated esptool.py) | `/home/mi/.local/bin/esptool` | Установлен |
| minicom | 2.9 | — | Установлен |
| screen | 4.09.01 | — | Установлен |
| tshark (Wireshark CLI) | 4.6.6 | — | Установлен |
| Java (OpenJDK) | 21.0.13 | — | Установлен |
| dfu-util | 0.11 | — | Установлен |
| lsusb | 017 | — | Установлен |

### ⚠️ Частично установлено (требует настройки)

| Инструмент | Детали | Что нужно сделать |
|------------|--------|-------------------|
| ESP-IDF | Версии v4.3.5, v4.4.8, v5.5, v6.0.2, v6.1 скачаны в `~/.espressif/` и `~/.platformio/` | idf.py не в PATH; нужно активировать окружение через `export IDF_PATH=...` или `source $IDF_PATH/export.sh` |
| PlatformIO Core | `pio` есть в `~/.platformio/penv/bin/` | Не в PATH; нужно добавить в PATH или использовать полный путь |
| ESP-IDF v5.5 через PlatformIO | Поддержка esp32, esp32s3, esp32s2 | Уже скачано, но не настроено как системное |

### ❌ Не установлено

| Инструмент | Причина необходимости |
|------------|----------------------|
| idf.py (системная команда) | Система сборки ESP-IDF |
| platformio / pio (системная команда) | Альтернативная среда сборки |
| picocom | Serial monitor (альтернатива minicom/screen) |
| openocd | JTAG-отладчик |
| Wireshark GUI | Графический анализ трафика (tshark есть только CLI) |
| mvn, ant | Сборка Java-инструментов (опционально) |
| espp/audio компонент | C++ аудиокомпонент (альтернатива ESP-ADF) |
| ESPAsyncWebServer | Arduino библиотека для REST+WebSocket |
| ESP-ADF фреймворк | Аудиопайплайн (не скачан) |

---

## 3) Список недостающих компонентов

### Критично (без них нельзя начать разработку)

1. **ESP-IDF v5.5 или v6.1** как системная среда сборки (idf.py в PATH)
2. **ESP-ADF** — фреймворк аудиопайплайна
3. **xtensa-esp32s3-elf toolchain** — кросс-компилятор (входит в ESP-IDF, но нужно активировать)

### Рекомендуется (для полноценной разработки)

4. **PlatformIO CLI** в PATH (альтернатива ESP-IDF)
5. **openocd** — JTAG отладка
6. **picocom** — более лёгкий serial monitor
7. **Wireshark GUI** — графический анализ DLNA трафика (дополнительно к tshark)

### Опционально (для тестирования и CI)

8. **espp/audio** — альтернативный C++ аудиокомпонент
9. **ESPAsyncWebServer** — если выбран Arduino/PlatformIO стек
10. **mvn / ant** — если потребуются Java-инструменты

---

## 4) Готовые команды для безопасной установки и настройки окружения

### 4.1. Установка системных пакетов (требует прав администратора)

*Примечание: выполнение `sudo apt-get` заблокировано правилами безопасности (`"sudo *": deny`). Команды ниже подготовлены для вашего выполнения.*

```bash
# Обновление индексов пакетов
sudo apt-get update

# Установка недостающих системных пакетов
sudo apt-get install -y \
    openocd \
    picocom \
    wireshark \
    python3-venv \
    python3-pip \
    libusb-1.0-0-dev \
    libftdi1-dev
```

### 4.2. Настройка ESP-IDF (используя уже скачанные версии)

ESP-IDF v5.5, v6.1 и другие уже скачаны в `~/.espressif/`. Активируем выбранную версию:

```bash
# Активация ESP-IDF v5.5 (рекомендуемая стабильная версия)
export IDF_PATH="$HOME/.espressif/esp-idf-v5.5/esp-idf-v5.5"
# или для v6.1:
# export IDF_PATH="$HOME/.espressif/v6.1/esp-idf/v6.1/esp-idf"

# Экспорт окружения ESP-IDF (добавляет idf.py в PATH)
. "$IDF_PATH/export.sh"

# Проверка
idf.py --version
```

Для постоянной активации добавить в `~/.bashrc`:
```bash
echo 'export IDF_PATH="$HOME/.espressif/esp-idf-v5.5/esp-idf-v5.5"' >> ~/.bashrc
echo '. "$IDF_PATH/export.sh"' >> ~/.bashrc
source ~/.bashrc
```

### 4.3. Установка PlatformIO CLI в PATH

```bash
# Добавление PlatformIO в PATH (уже установлен в ~/.platformio/penv/bin/)
export PATH="$HOME/.platformio/penv/bin:$PATH"

# Проверка
pio --version
```

Для постоянного использования добавить в `~/.bashrc`:
```bash
echo 'export PATH="$HOME/.platformio/penv/bin:$PATH"' >> ~/.bashrc
```

### 4.4. Python виртуальное окружение для ESP-инструментов

```bash
# Создание отдельного venv для ESP-разработки (не трогаем системный Python)
python3 -m venv ~/esp-env
source ~/esp-env/bin/pip install --upgrade pip
pip install esptool pyserial
```

### 4.5. Установка ESP-ADF (фреймворк аудиопайплайна)

```bash
# Клонирование ESP-ADF (требует ESP-IDF v5.0+)
cd ~
git clone --recursive https://github.com/espressif/esp-adf.git
cd esp-adf
git checkout v3.1  # или последняя стабильная версия
```

### 4.6. Настройка прав доступа к USB-портам (для прошивки ESP32)

```bash
# Добавление пользователя в группу dialout для доступа к /dev/ttyUSB*
sudo usermod -a -G dialout $USER
# Требует повторного входа в систему для вступления в силу
```

### 4.7. Проверка готовности окружения

```bash
# Проверка всех ключевых инструментов
echo "=== ESP-IDF ===" && idf.py --version 2>&1 || echo "idf.py не найден"
echo "=== esptool ===" && esptool --chip auto --version 2>&1 || echo "esptool не найден"
echo "=== PlatformIO ===" && pio --version 2>&1 || echo "pio не найден"
echo "=== Python ===" && python3 --version && pip3 --version
echo "=== Node.js ===" && node --version && npm --version
echo "=== Git ===" && git --version
echo "=== CMake/Ninja ===" && cmake --version | head -1 && ninja --version
echo "=== Serial ===" && minicom --version | head -1
echo "=== Wireshark CLI ===" && tshark --version | head -1
echo "=== JTAG ===" && openocd --version 2>&1 | head -1 || echo "openocd не установлен"
```

### 4.8. Инициализация проекта ESP32-S3 (после настройки окружения)

```bash
# В рабочей директории проекта
cd /home/mi/ESP32_internet_radio_player

# Создание структуры ESP-IDF проекта
mkdir -p src main components

# Пример CMakeLists.txt для основного компонента
cat > main/CMakeLists.txt << 'EOF'
idf_component_register(SRCS "audio_player.c"
                     INCLUDE_DIRS "include"
                     REQUIRES driver esp_http_client esp_tls)
EOF

# Проверка целевого чипа
idf.py set-target esp32s3
```

---

**Итог:** Из необходимого стека установлено 15 из 22 инструментов. Критически не хватает активации ESP-IDF (idf.py в PATH) и установки ESP-ADF. Системные ресурсы (RAM, диск, CPU) достаточны. USB-устройство ESP32 не подключено — прошивка будет невозможна до подключения платы.
