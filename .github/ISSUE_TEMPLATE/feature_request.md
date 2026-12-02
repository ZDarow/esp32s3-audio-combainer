name: Feature Request
description: Предложить новую функцию или улучшение
title: "[Feature]: "
labels: ["enhancement"]
body:
  - type: markdown
    attributes:
      value: |
        Спасибо за ваше предложение! Пожалуйста, заполните форму ниже.

  - type: textarea
    id: description
    attributes:
      label: Описание предложения
      description: Чёткое и краткое описание предлагаемой функции или улучшения.
      placeholder: Опишите вашу идею...
    validations:
      required: true

  - type: textarea
    id: motivation
    attributes:
      label: Мотивация
      description: Какую проблему решает это предложение? Почему это важно для проекта?
    validations:
      required: true

  - type: textarea
    id: alternatives
    attributes:
      label: Альтернативы
      description: Опишите любые альтернативные решения, которые вы рассматривали.
    validations:
      required: false

  - type: dropdown
    id: section
    attributes:
      label: Раздел отчёта
      description: К какому разделу относится предложение?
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
