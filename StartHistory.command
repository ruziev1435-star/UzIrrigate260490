#!/bin/bash
# OpenAI ChatGPT assisted with this macOS USB serial launcher.
set -e
cd "$(dirname "$0")"

if [ "$#" -eq 1 ]; then
  port="$1"
else
  shopt -s nullglob
  ports=(/dev/cu.usbserial* /dev/cu.usbmodem* /dev/cu.wchusbserial*)
  if [ "${#ports[@]}" -eq 0 ]; then
    echo "No Arduino USB serial port found. Connect the Uno and try again." >&2
    exit 1
  fi
  if [ "${#ports[@]}" -ne 1 ]; then
    echo "More than one USB serial port found. In Arduino IDE, check Tools > Port." >&2
    printf '%s\n' "${ports[@]}" >&2
    exit 1
  fi
  port="${ports[0]}"
fi

if [ ! -c "$port" ]; then
  echo "Serial device not found: $port" >&2
  exit 1
fi

logger_build=$(mktemp -d "${TMPDIR:-/tmp}/irrigation-logger.XXXXXXXX")
trap 'rm -f "$logger_build/logger"; rmdir "$logger_build"' EXIT
clang++ -std=c++17 -Wall -Wextra HistoryLogger.cpp -o "$logger_build/logger"

echo "Opening $port at 9600 baud. Close Arduino Serial Monitor while logging."
exec 3<> "$port"
stty raw -echo cs8 -parenb -cstopb clocal 9600 <&3
"$logger_build/logger" --serial <&3 >&3
