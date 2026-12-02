name: Pull Request Template
description: Шаблон для Pull Request
title: "[PR]: "
labels: ["pull-request"]
body:
  - type: markdown
    attributes:
      value: |
        Спасибо за ваш вклад! Пожалуйста, заполните форму ниже перед отправкой Pull Request.

  - type: checkboxes
    id: checks
    attributes:
      label: Проверки перед отправкой
      description: |
        Пожалуйста, подтвердите, что вы выполнили следующие проверки:
      options:
        - label: Я прочитал [CONTRIBUTING.md](CONTRIBUTING.md)
          required: true
        - label: Я прочитал [Кодекс поведения](CODE_OF_CONDUCT.md)
          required: true
        - label: Мой код следует стилю проекта
          required: true
        - label: Я добавил соответствующие тесты (если применимо)
          required: false
        - label: Я обновил документацию (если применимо)
          required: false

  - type: textarea
    id: description
    attributes:
      label: Описание изменений
      description: Чёткое и краткое описание того, что вы изменили и почему.
      placeholder: Опишите ваши изменения...
    validations:
      required: true

  - type: textarea
    id: related-issues
    attributes:
      label: Связанные Issues
      description: Укажите номера связанных Issues (например, #123).
      placeholder: "#123"
    validations:
      required: false

  - type: textarea
    id: testing
    attributes:
      label: Как тестировать
      description: Опишите, как можно проверить ваши изменения.
      placeholder: Опишите шаги для тестирования...
    validations:
      required: false
