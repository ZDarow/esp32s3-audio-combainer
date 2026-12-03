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
- [ ] HTTP сервер на порту 49152 (или динамический)
- [ ] Эндпоинт /description.xml — описание устройства (root device, MediaRenderer)
- [ ] SCPD для AVTransport, RenderingControl, ConnectionManager
- [ ] Эндпоинты /control (SOAP) и /event (GENA подписки)

## P3.4 — SOAP контрольные действия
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

## P3.5 — DIDL-Lite метаданные
- [ ] Парсинг входящих DIDL-Lite от контрольной точки
- [ ] Генерация исходящих метаданных (трек, альбом, исполнитель, обложка)
- [ ] Извлечение URL потока из DIDL-Lite ресурса

## P3.6 — GENA события / LastChange
- [ ] SUBSCRIBE / UNSUBSCRIBE на AVTransport и RenderingControl
- [ ] Отправка LastChange уведомлений при изменении состояния
- [ ] Ограничение частоты (не более 5 событий в секунду)

## P3.7 — Интеграция с аудиопайплайном
- [ ] Соединить DLNA_set_track → audio_pipeline_set_track()
- [ ] Соединить DLNA_play/pause/stop → audio_pipeline_*()
- [ ] Соединить DLNA_set_volume → audio_pipeline_set_volume()
- [ ] Обработка событий пайплайна → LastChange уведомления

## P3.8 — Тестирование и отладка
- [ ] Обнаружение через BubbleUPnP / Hi-Fi Cast / foobar2000
- [ ] Управление воспроизведением через контроллер
- [ ] Изменение громкости через контроллер
- [ ] Смена трека через контроллер
- [ ] Стресс-тест: длительное воспроизведение, обрыв и восстановление (30+ мин)

## Итоговый критерий завершения P3
- [ ] Устройство обнаруживается DLNA-сканером в локальной сети
- [ ] Контроллер может включать/выключать воспроизведение
- [ ] Контроллер может менять громкость
- [ ] Контроллер может выбирать трек (URL)
- [ ] Аудио воспроизводится через PCM5102A после команд DLNA
