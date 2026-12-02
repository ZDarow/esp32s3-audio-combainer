name: Bug Report
description: Сообщить об ошибке в отчёте или документации
title: "[Bug]: "
labels: ["bug"]
body:
  - type: markdown
    attributes:
      value: |
        Спасибо за сообщение об ошибке! Пожалуйста, заполните форму ниже.

  - type: textarea
    id: description
    attributes:
      label: Описание ошибки
      description: Чёткое и краткое описание того, в чём заключается ошибка.
      placeholder: Опишите проблему...
    validations:
      required: true

  - type: textarea
    id: steps
    attributes:
      label: Шаги для воспроизведения
      description: |
        1. Перейдите на '...'
        2. Нажмите на '....'
        3. Прокрутите вниз до '....'
        4. Увидите ошибку
      placeholder: |
        1.
        2.
        3.
    validations:
      required: true

  - type: textarea
    id: expected
    attributes:
      label: Ожидаемое поведение
      description: Чёткое и краткое описание того, что вы ожидали увидеть.
    validations:
      required: true

  - type: textarea
    id: actual
    attributes:
      label: Фактическое поведение
      description: Чёткое и краткое описание того, что происходит на самом деле.
    validations:
      required: true

  - type: dropdown
    id: section
    attributes:
      label: Раздел отчёта
      description: В каком разделе отчёта найдена ошибка?
      options:
        - Аппаратный стек и схемотехника
        - Библиотеки для стриминга
        - Интеграция с DLNA и Яндекс.Музыкой
        - Схема обмена данными UI
        - Безопасность REST/WebSocket API
        - Рекомендуемая архитектура и план реализации
        - Инструменты разработки, проверки и отладки
        - Другое
    validations:
      required: true

  - type: input
    id: version
    attributes:
      label: Версия документа
      description: Какая версия отчёта содержит ошибку?
      placeholder: "0.1.0"
    validations:
      required: true
