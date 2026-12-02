#!/usr/bin/env bash
# Прошивка проекта на ESP32-S3
# Использование: ./scripts/flash.sh [port]
#   port: /dev/ttyACM0 (по умолчанию)

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
PORT="${1:-/dev/ttyACM0}"

export IDF_PATH="${IDF_PATH:-$HOME/.espressif/release-v5.5/esp-idf}"

if [ ! -d "$IDF_PATH" ]; then
    echo "ОШИБКА: IDF_PATH не найден: $IDF_PATH"
    exit 1
fi

# shellcheck source=/dev/null
. "$IDF_PATH/export.sh"

cd "$PROJECT_DIR"

echo "=== Прошивка на порт: $PORT ==="
idf.py -p "$PORT" -D "CMAKE_TOOLCHAIN_FILE=$IDF_PATH/tools/cmake/toolchain-esp32s3.cmake" -D "IDF_TARGET=esp32s3" flash

echo "=== Прошивка завершена ==="
