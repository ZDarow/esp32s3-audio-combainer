# Этап P3 — DLNA-рендерер (MediaRenderer)

## Цель
ESP32-S3 обнаруживается в локальной сети как DLNA MediaRenderer, принимает команды управления воспроизведением (Play, Pause, Stop, SetVolume, SetAVTransportURI) от DLNA-контроллеров (BubbleUPnP, Hi-Fi Cast, foobar2000, Home Assistant) и перенаправляет их в аудиопайплайн.

## Аппаратная и программная база
- ESP32-S3 DevKitC, Wi-Fi 2.4 ГГц
- Аппаратная платформа: ESP32-S3 + PCM5102A + I2S (уже работает)
- ESP-IDF v5.5.6, цель esp32s3
- audio_pipeline (уже реализован: play/pause/stop/set_track/set_volume)

## Подэтапы и чек-лист

### P3.1 — Инфраструктура компонента (3–4 ч)
- [ ] Создать `components/dlna_renderer/` (include/, src/, CMakeLists.txt)
- [ ] Добавить зависимости: esp_http_client, esp_netif, lwip, audio_pipeline
- [ ] Определить UUID устройства, дружественное имя, модель, производитель

### P3.2 — SSDP обнаружение (4–6 ч)
- [ ] UDP сокет на порту 1900, мультикаст 239.255.255.250
- [ ] Ответ на M-SEARCH с ST: urn:schemas-upnp-org:device:MediaRenderer:1
- [ ] NOTIFY alive при запуске, byebye при остановке
- [ ] Парсинг ответов, извлечение Location заголовка

### P3.3 — HTTP сервер описаний (6–8 ч)
- [ ] HTTP сервер на порту 49152 (или динамический)
- [ ] Эндпоинт /description.xml — описание устройства (root device, MediaRenderer)
- [ ] SCPD для AVTransport, RenderingControl, ConnectionManager
- [ ] Эндпоинты /control (SOAP) и /event (GENA подписки)

### P3.4 — SOAP контрольные действия (8–10 ч)
- [ ] AVTransport: SetAVTransportURI(url, DIDL-Lite) → audio_pipeline_set_track()
- [ ] AVTransport: Play → audio_pipeline_play()
- [ ] AVTransport: Pause → audio_pipeline_pause()
- [ ] AVTransport: Stop → audio_pipeline_stop()
- [ ] AVTransport: Seek → audio_pipeline_seek()
- [ ] AVTransport: GetPositionInfo → audio_pipeline_get_position()
- [ ] AVTransport: GetTransportInfo → состояние проигрывателя
- [ ] RenderingControl: SetVolume → audio_pipeline_set_volume()
- [ ] RenderingControl: SetMute → цифровая тишина
- [ ] RenderingControl: GetVolume → audio_pipeline_get_volume()
- [ ] ConnectionManager: GetProtocolInfo → поддерживаемые форматы

### P3.5 — DIDL-Lite метаданные (4–6 ч)
- [ ] Парсинг входящих DIDL-Lite от контрольной точки
- [ ] Генерация исходящих метаданных (трек, альбом, исполнитель, обложка)
- [ ] Извлечение URL потока из DIDL-Lite ресурса

### P3.6 — GENA события / LastChange (4–6 ч)
- [ ] SUBSCRIBE / UNSUBSCRIBE на AVTransport и RenderingControl
- [ ] Отправка LastChange уведомлений при изменении состояния
- [ ] Ограничение частоты (не более 5 событий в секунду)

### P3.7 — Интеграция с аудиопайплайном (4–6 ч)
- [ ] Соединить DLNA_set_track → audio_pipeline_set_track()
- [ ] Соединить DLNA_play/pause/stop → audio_pipeline_*()
- [ ] Соединить DLNA_set_volume → audio_pipeline_set_volume()
- [ ] Обработка событий пайплайна → LastChange уведомления

### P3.8 — Тестирование и отладка (6–8 ч)
- [ ] Обнаружение через BubbleUPnP / Hi-Fi Cast / foobar2000
- [ ] Управление воспроизведением через контроллер
- [ ] Изменение громкости через контроллер
- [ ] Смена трека через контроллер
- [ ] Стресс-тест: длительное воспроизведение, обрыв и восстановление (30+ мин)

## Критерии завершения P3
- [ ] Устройство обнаруживается DLNA-сканером в локальной сети
- [ ] Контроллер может включать/выключать воспроизведение
- [ ] Контроллер может менять громкость
- [ ] Контроллер может выбирать трек (URL)
- [ ] Аудио воспроизводится через PCM5102A после команд DLNA

## Ресурсы и ссылки
- жradio/components/dlna/ — эталонная реализация (SSDP, SOAP, DIDL-Lite, GENA)
- Radio Browser (radio-browser.info) — источники потоков для тестирования
- UPnP Device Architecture 1.1 — спецификация протокола

## Ограничения
- Flash 16 МБ, PSRAM 8 МБ
- Нет Bluetooth (только Wi-Fi)
- Нет экрана (управление только через DLNA/Web)
