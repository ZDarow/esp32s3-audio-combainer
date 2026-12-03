# План интеграции решений из jradio

## Фаза 1 — Фонд: безопасность и устойчивость (неделя 1)
- [ ] 1.1 audio_source_manager: перечисление источников, start/stop/active
- [ ] 1.2 start_optional(): graceful degradation для некритических компонентов
- [ ] 1.3 secure_zero(): обнуление буферов паролей и токенов после использования

## Фаза 2 — Оптимизация аудиопотока (неделя 1-2)
- [ ] 2.1 radio_prebuffer: адаптивный предбуфер с time-based budget
- [ ] 2.2 icy_metadata: парсинг ICY заголовков с автоопределением кодировки

## Фаза 3 — P4: Яндекс.Музыка (2-3 недели)
- [ ] 3.1 OAuth Device Flow: yandex_auth_flow, yandex_auth_json, yandex_auth
- [ ] 3.2 Yandex токен: yandex_token_store в LittleFS/NVS
- [ ] 3.3 Yandex сессия: yandex_session, rotor API, треки
- [ ] 3.4 Yandex каталог: станции, выбор и воспроизведение
- [ ] 3.5 Интеграция с audio_source_manager: AUDIO_SOURCE_YANDEX

## Фаза 4 — P5: Веб-интерфейс с WebSocket (2-3 недели)
- [ ] 4.1 Web view model: web_view_snapshot_changes, сравнение снэпшотов
- [ ] 4.2 WebSocket секции: CAPABILITIES, PLAYER, LIST, WIFI, SETTINGS
- [ ] 4.3 Diff-обновления: отправка только изменённых секций
- [ ] 4.4 Безопасность веб-UI: secure_zero, валидация имён файлов, лимит клиентов

## Фаза 5 — OTA с rollback (1-2 недели)
- [ ] 5.1 Два OTA слота: ota_0, ota_1, otadata в partitions.csv
- [ ] 5.2 ota_update: запись в неактивный слот, подтверждение после загрузки
- [ ] 5.3 ota_image: проверка магической метки JRD1, чипа, дисплея
- [ ] 5.4 ota_tar: потоковый парсинг tar-архива веб-ассетов
- [ ] 5.5 ota_update_confirm_after_boot(): откат при неподтверждении за 30 сек

## Фаза 6 — Надёжность и бэкап (1 неделя)
- [ ] 6.1 system_health: watermaki для стека задач и кучи
- [ ] 6.2 config_archive: ZIP архив настроек с CRC32 проверкой
- [ ] 6.3 Восстановление настроек: отдельные записи или весь архив

## Зависимости между задачами
- 1.1 перед 3.5 (менеджер источников нужен для Yandex)
- 1.2 перед 4.1 (graceful degradation для веб-сервера)
- 2.1 перед 3.3 (предбуфер нужен для стабильного потока Яндекс)
- 4.1 перед 4.3 (view model нужна для diff-обновлений)
- 5.1 перед 5.2 (слоты нужны для записи OTA)

## Критические решения
- Токен Яндекс: LittleFS + NVS fallback
- Смена источника: audio_source_manager_t с start/stop
- Предбуфер: radio_prebuffer с time-based budget
- Тестирование на хосте: чистая логика без ESP-IDF