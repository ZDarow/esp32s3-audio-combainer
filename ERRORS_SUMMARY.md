# Сводка ошибок проекта ESP32-S3 Audio Combainer

**Дата аудита:** 04.12.2026  
**Этапы:** P0–P5 (P6 не завершён — лимит модели)  
**Вердикт всех этапов:** ТРЕБУЕТ ДОРАБОТКИ

---

## 🔴 КРИТИЧЕСКИЕ БЛОКЕРЫ (нельзя переходить к P6)

| # | Ошибка | Файл / Строка | Этап | Описание |
|---|--------|---------------|------|----------|
| 1 | **PSRAM отключён** | `sdkconfig:1222,2348` | P2 | `CONFIG_SPIRAM is not set`, `CONFIG_ESP32S3_SPIRAM_SUPPORT is not set`. Аудиобуферы (`rb->data`, `mp3_buf`, `samples`) выделяются во внутренней SRAM через `calloc`/`malloc` вместо `heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`. Риск OOM при длительном воспроизведении. |
| 2 | **`audio_player_start()` не реализована** | `main/audio_player.c` | P2 | Функция объявлена в `main/include/audio_player.h:32`, но определения нет. Нет тестового тона 440Hz для верификации I2S (WS=4, BCLK=5, DOUT=6) перед запуском пайплайна. |
| 3 | **Yandex Auth: `device_code` подменён на `user_code`** | `components/yandex_music/src/yandex_auth.c:241` | P5 | При опросе токена (`POST /device/token`) в параметр `device_code` передаётся `s_flow.user_code` (короткий код для пользователя) вместо длинного `device_code` от сервера. Значение `device_code` от сервера никогда не сохраняется. **Авторизация не работает** — токен никогда не придёт. |
| 4 | **Токен в NVS не зашифрован** | `components/yandex_music/src/yandex_token_store.c:76-80,132-138` | P5 | OAuth токен (access_token, refresh_token) сохраняется в NVS открытым текстом. Нет шифрования (AES-256 / ESP-IDF `nvs_encryption`). |
| 5 | **WebSocket broadcast — заглушка** | `components/web_server/src/web_socket.c` | P3 | Функция `web_socket_broadcast()` не отправляет сообщения подключённым клиентам. Веб-интерфейс не получает обновления статуса в реальном времени. |
| 6 | **Нет веб-эндпоинта загрузки OTA** | `components/web_server/`, `components/ota/` | P3 | Нет `POST /api/ota/upload` для загрузки прошивки через веб. OTA не интегрирован с web_server. |
| 7 | **Нет криптографической подписи прошивки** | `components/ota/src/ota_image.c`, `components/ota/src/ota_update.c` | P3 | Проверка только CRC32 целостности. Нет ECDSA/RSA подписи. `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` отключён в sdkconfig. |

---

## 🟠 ВЫСОКАЯ КРИТИЧНОСТЬ

| # | Ошибка | Файл / Строка | Этап |
|---|--------|---------------|------|
| 8 | **transport=raw не реализован** | `yandex_session.c`, `yandex_catalog.c` | P5 | URL с `transport=raw` не обрабатываются — нет прямого потока без HLS/DASH. |
| 9 | **Парсинг API Яндекс — заглушки** | `yandex_session.c:16-18,116-123,160-165`, `yandex_catalog.c:130-133` | P5 | `TODO: parse JSON` — ответы API не парсятся, используется моковые данные. |
| 10 | **secretKey не обрабатывается** | `yandex_session.c`, `yandex_catalog.c` | P5 | Поле `secretKey` из ответа API игнорируется, требуется для расшифровки потока. |
| 11 | **HTTP-код дублируется в 3 файлах** | `yandex_auth.c`, `yandex_session.c`, `yandex_catalog.c` | P5 | Каждый файл имеет свой `http_post_json` / `http_get_json`. Нет общего HTTP-хелпера. |
| 12 | **Домен .net вместо .ru** | `yandex_auth.c`, `yandex_session.c` | P5 | OAuth эндпоинты используют `oauth.yandex.net` вместо `oauth.yandex.ru`. |
| 13 | **Нет captive portal** | `components/wifi_sta/src/wifi_sta.c` | P3 | Нет softAP, DNS-перенаправления, `/generate_204`, fallback при потере WiFi. |
| 14 | **Нет HTTPS / аутентификации / Origin-check** | `components/web_server/` | P3 | Веб-интерфейс открыт без пароля, HTTP, нет проверки Origin для WebSocket. |
| 15 | **Моковые данные в `/api/status`** | `components/web_server/src/web_view_model.c` | P3 | Жёстко заданные значения вместо реальных данных из аудиопайплайна/Яндекс. |

---

## 🟡 СРЕДНЯЯ КРИТИЧНОСТЬ

| # | Ошибка | Файл / Строка | Этап |
|---|--------|---------------|------|
| 16 | **GPIO маппинг I2S не задокументирован** | `main/include/audio_player.h:9-12` vs §1.4 эталона | P2 | Пины WS=4, BCLK=5, DOUT=6 не совпадают с эталоном и не имеют обоснования в коде. |
| 17 | **Ошибки `i2s_channel_write` не переинициализируют канал** | `audio_pipeline.c:1039-1041` | P2 | Только логируются, не приводят к остановке/переинициализации I2S канала. |
| 18 | **session/feedback и session/tracks — один URL** | `yandex_session.c`, `yandex_catalog.c` | P5 | Разные API эндпоинты используют одинаковый базовый URL. |
| 19 | **Нет проверки HTTP статус-кодов** | `yandex_auth.c`, `yandex_session.c`, `yandex_catalog.c` | P5 | Ответы сервера не проверяются на 4xx/5xx. |
| 20 | **Переподключение WiFi — 5 попыток без экспоненциальной задержки** | `wifi_sta.c` | P3 | Фиксированная задержка, нет backoff. |
| 21 | **Статические файлы без кэширования** | `web_server` | P3 | Нет Last-Modified, ETag, Cache-Control заголовков. |
| 22 | **SSE не реализован** | `web_server` | P3 | Только WebSocket `/ws`, Server-Sent Events отсутствуют. |
| 23 | **DLNA: нет проверки совместимости с эталоном** | `dlna_renderer/` | P1 | SSDP/SOAP/GENA реализованы, но соответствие §1.3 не верифицировано. |

---

## 🟢 НИЗКАЯ КРИТИЧНОСТЬ

| # | Ошибка | Файл / Строка | Этап |
|---|--------|---------------|------|
| 24 | `esp_log_timestamp` вместо монотонного времени | `yandex_auth.c`, `yandex_session.c` | P5 |
| 25 | Опрос токена каждую 1с вместо `interval_ms` от сервера | `yandex_auth.c` | P5 |
| 26 | Нет User-Agent / Accept заголовков в HTTP запросах | `yandex_*.c` | P5 |
| 27 | Нет retry логики для HTTP запросов | `yandex_*.c` | P5 |
| 28 | `json_find_string` не используется (свой парсинг) | `yandex_auth_json.c` | P5 |
| 29 | Стек задач 4096 байт может быть мал для TLS | `audio_player.c:86-142` | P5 |
| 30 | Нет `scope` в запросе авторизации | `yandex_auth.c` | P5 |
| 31 | Нет обработки HTTP 429 (rate limit) | `yandex_*.c` | P5 |
| 32 | Внутренние буферы (`read_buf`, `meta_buf`) имеют fallback на SRAM | `audio_pipeline.c:484-532` | P2 |
| 33 | `APPROVED_PLAN.md:65` заявляет «PSRAM 8 МБ достаточны», но PSRAM выключен | `APPROVED_PLAN.md` | P2 |
| 34 | Нумерация этапов в APPROVED_PLAN не совпадает с запросами аудита | `APPROVED_PLAN.md` | P3 |

---

## 📁 Файлы отчётов аудита

```
.auditor/kilo/runs/
├── 2026-12-04_P0_povtornyj_audit.md       # Окружение, SDK
├── 2026-12-04_P1_zhlezo_i2s_kodek.md      # Железо, I2S, PCM5102A
├── 2026-12-04_P2_i2s_audio_pipeline.md    # I2S, аудио-пайплайн, PSRAM
├── 2026-12-04_P3_web_ota.md               # Web-сервер, OTA, WiFi STA
├── 2026-12-04_P4_yandex_muzyka.md         # Яндекс.Музыка (ранний аудит)
└── 2026-12-04_P5_yandex_music.md          # Яндекс.Музыка — полный цикл
```

---

## ✅ План исправлений (приоритет)

1. **Включить PSRAM** в `sdkconfig` (`CONFIG_SPIRAM=y`, `CONFIG_ESP32S3_SPIRAM_SUPPORT=y`)
2. **Реализовать `audio_player_start()`** с I2S init (WS=4, BCLK=5, DOUT=6) и 440Hz синусом
3. **Исправить `device_code` в `yandex_auth.c:241`** — сохранить `device_code` от сервера, использовать при опросе
4. **Добавить шифрование токена в NVS** (AES-256 / `nvs_encryption`)
5. **Реализовать `transport=raw`** и парсинг JSON через cJSON (убрать заглушки)
6. **Вынести HTTP-хелперы** в общий модуль (`components/yandex_music/src/yandex_http.c`)
7. **Исправить домены** на `.ru`
8. **Реализовать WebSocket broadcast**, веб-OTA, подпись прошивки (ECDSA), anti-rollback
9. **Добавить captive portal**, HTTPS, аутентификацию, Origin-check
10. **Задокументировать GPIO маппинг** и обосновать отклонение от эталона

---

*Сгенерировано автоматически на основе аудитов P0–P5. P6 не завершён из-за лимита модели.*