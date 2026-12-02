# История изменений

## [Unreleased]

### Добавлено
- Исчерпывающий технический отчёт по аудиокомбайну на ESP32-S3
- Аппаратный стек: ESP32-S3, I2S, кодеки (ES8388, ES8311, PCM5102A), усилители (PAM8403, NS4150B, MAX98357A)
- Программный стек: ESP-ADF, espp/audio, ESPAsyncWebServer, ESP-IDF I2S driver
- Интеграция с DLNA (SSDP, SOAP, DIDL-Lite, GENA) и Яндекс.Музыкой (неофициальный API)
- Схема обмена данными UI: REST API, WebSocket с JSON Patch (RFC 6902)
- Раздел безопасности REST/WebSocket API
- Раздел инструментов разработки, проверки и отладки

### Изменено
- Исправлены критичные фактические ошибки после аудита (INMP441 интерфейс, M5Stack Tab5 MCU, BLE-аудиовход, ESPAsyncWebServer MessagePack, DLNA роль, LastChange, список кодеков, Яндекс secretKey, распиновка, ES8388 частота)
- Уточнена роль DLNA: MediaRenderer базовая, Control Point опционально
- Добавлено описание автоматического переподключения при обрыве потока
- Добавлено использование HTTPS/TLS для REST/WebSocket API

## [0.1.0] - 2026-12-02

### Добавлено
- Первая версия отчёта по аудиокомбайну на ESP32-S3
- Документация проекта в .kilo/docs/ (APPROVED_PLAN.md, WORK_LOG.md, PROBLEMS.md, DECISIONS.md)
