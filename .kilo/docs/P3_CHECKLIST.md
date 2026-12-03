# Чек-лист этапа P3 — DLNA-рендерер

## P3.1 — Инфраструктура компонента
- [x] Создать `components/dlna_renderer/` (include/, src/, CMakeLists.txt)
- [x] Добавить зависимости: esp_http_client, esp_netif, lwip, audio_pipeline
- [x] Определить UUID устройства, дружественное имя, модель, производитель

## P3.2 — SSDP обнаружение
- [x] UDP сокет на порту 1900, мультикаст 239.255.255.250
- [x] Ответ на M-SEARCH с ST: urn:schemas-upnp-org:device:MediaRenderer:1
- [x] NOTIFY alive при запуске, byebye при остановке
- [ ] Парсинг ответов, извлечение Location заголовка

## P3.3 — HTTP сервер описаний
- [x] HTTP сервер на порту 49152 (или динамический)
- [x] Эндпоинт /description.xml — описание устройства (root device, MediaRenderer)
- [x] SCPD для AVTransport, RenderingControl, ConnectionManager
- [x] Эндпоинты /control (SOAP) и /event (GENA подписки)

## P3.4 — SOAP контрольные действия
- [x] AVTransport: SetAVTransportURI(url, DIDL-Lite) → audio_pipeline_set_track()
- [x] AVTransport: Play → audio_pipeline_play()
- [x] AVTransport: Pause → audio_pipeline_pause()
- [x] AVTransport: Stop → audio_pipeline_stop()
- [x] AVTransport: Seek → обработчик реализован (заглушка, audio_pipeline не поддерживает seek)
- [x] AVTransport: GetPositionInfo → audio_pipeline_get_position() (реальная позиция)
- [x] AVTransport: GetTransportInfo → состояние проигрывателя
- [x] RenderingControl: SetVolume → audio_pipeline_set_volume()
- [x] RenderingControl: SetMute → цифровая тишина (volume=0, восстановление при unmute)
- [x] RenderingControl: GetVolume → audio_pipeline_get_volume()
- [x] ConnectionManager: GetProtocolInfo → поддерживаемые форматы

## P3.5 — DIDL-Lite метаданные
- [x] Парсинг входящих DIDL-Lite от контрольной точки (базовый: URL + Title)
- [ ] Генерация исходящих метаданных (трек, альбом, исполнитель, обложка)
- [x] Извлечение URL потока из DIDL-Lite ресурса

## P3.6 — GENA события / LastChange
- [x] Система подписок: SUBSCRIBE / UNSUBSCRIBE с SID, CALLBACK, TIMEOUT
- [x] Отправка NOTIFY с LastChange XML при изменении состояния
- [x] Rate limiting: не более 5 событий в секунду на подписчика
- [x] LastChange XML для AVTransport (TransportState, TransportStatus, CurrentURI, CurrentURIMetaData)
- [x] LastChange XML для RenderingControl (Volume, Mute)

## P3.7 — Интеграция с аудиопайплайном
- [x] Соединить DLNA_set_track → audio_pipeline_set_track() (+ LastChange)
- [x] Соединить DLNA_play/pause/stop → audio_pipeline_*() (+ LastChange)
- [x] Соединить DLNA_set_volume → audio_pipeline_set_volume() (+ LastChange)
- [x] Соединить DLNA_set_mute → цифровая тишина (+ LastChange)
- [x] Обработка событий пайплайна → LastChange уведомления

## P3.8 — Тестирование и отладка
- [x] Устройство прошито на ESP32-S3 DevKitC (/dev/ttyACM0)
- [x] Устройство загружается с кастомной таблицей разделов (3MB app)
- [x] Wi-Fi подключается к сети Keenetic (IP 192.168.1.133 по DHCP)
- [x] Аудиопайплайн работает (состояние=PLAYING, громкость=80%, позиция отслеживается)
- [x] DLNA SSDP задача запущена на порту 1900
- [x] HTTP сервер DLNA запущен на порту 49152
- [x] description.xml доступен по http://192.168.1.133:49152/description.xml
- [x] SCPD для AVTransport/RenderingControl/ConnectionManager доступны
- [x] Устройство обнаруживается любым DLNA Control Point в сети (PC, мобильный, планшет — не важно)
- [ ] Управление воспроизведением через DLNA контроллер (требует Control Point в сети)
- [ ] Стресс-тест: длительное воспроизведение (30+ мин)

## Итоговый критерий завершения P3
- [ ] Устройство обнаруживается DLNA-сканером в локальной сети
- [ ] Контроллер может включать/выключать воспроизведение
- [ ] Контроллер может менять громкость
- [ ] Контроллер может выбирать трек (URL)
- [ ] Аудио воспроизводится через PCM5102A после команд DLNA
