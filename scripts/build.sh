#!/usr/bin/env bash
# Сборка проекта ESP32-S3 Audio Combainer
# Использование: ./scripts/build.sh [target]
#   target: esp32s3 (по умолчанию)

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
TARGET="${1:-esp32s3}"

export IDF_PATH="${IDF_PATH:-$HOME/.espressif/release-v5.5/esp-idf}"

if [ ! -d "$IDF_PATH" ]; then
    echo "ОШИБКА: IDF_PATH не найден: $IDF_PATH"
    echo "Установите ESP-IDF или задайте IDF_PATH вручную."
    exit 1
fi

# Активация окружения ESP-IDF
# shellcheck source=/dev/null
. "$IDF_PATH/export.sh"

cd "$PROJECT_DIR"

echo "=== Сборка проекта для целевого чипа: $TARGET ==="
idf.py set-target "$TARGET"
idf.py -D "CMAKE_TOOLCHAIN_FILE=$IDF_PATH/tools/cmake/toolchain-${TARGET}.cmake" -D "IDF_TARGET=$TARGET" build

echo "=== Сборка завершена ==="
