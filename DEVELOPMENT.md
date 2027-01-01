# Сборка GyverTwink

[HTTP API](docs/WEB_API.md) · [UDP](docs/UDP_protocol.txt) · [Тесты](tests/README.md) · [Проверка на плате](docs/HARDWARE_CHECKLIST.md) · [Android](docs/ANDROID_APP.md)

## ESP8266

Из корня репозитория выполните `pio run -e d1_mini -e nodemcuv2`. Готовые файлы лежат в `.pio/build/<окружение>/firmware.bin`. После правок в `web/` перед сборкой выполните `python3 tools/gen_web.py`.

Для рабочих сборок используется ядро ESP8266 2.7.x. На 3.x наблюдались вспышки светодиодов. Профиль `d1_mini_core3` предназначен только для проверки компиляции.

Настройки в начале [`GyverTwink.ino`](firmware/GyverTwink/GyverTwink.ino):

| Параметр | Что это |
|---|---|
| `LED_PIN`, `BTN_PIN`, `BTN_TOUCH` | пин ленты, пин кнопки, сенсорная ли кнопка |
| `LED_TYPE` | чип ленты. Порядок цветов ленты задаётся не в коде, а в веб-интерфейсе (вкладка «Управление», «Порядок цветов ленты»; по умолчанию GRB) |
| `LED_MAX` | максимум светодиодов (1000; координаты после 500-го хранятся отдельным блоком EEPROM, `XY_BASE` менять нельзя) |
| `POWER_LIMIT_MA` | лимит тока по умолчанию, мА; 0 — выключен |
| `GT_AP_SSID`, `GT_AP_PASS` | имя и запасной пароль точки доступа |

PlatformIO сам скачает FastLED 3.5.0, остальные библиотеки лежат в [`libraries/`](libraries/).
В Arduino IDE скетч тоже можно открыть (папка `firmware/GyverTwink`): установи FastLED **3.5.0** через менеджер библиотек,
а содержимое [`libraries/`](libraries/) скопируй в папку библиотек Arduino. Этот способ в репозитории не проверяется автоматически.

## Видеопревью

Для генерации нужны g++, Pillow, fontconfig и FFmpeg с libx264. Кадры рассчитаны на синтетической карте из 100 точек до цветокоррекции и ограничения яркости.

```sh
python3 tools/window_preview.py /tmp/window.mp4
python3 tools/window_preview.py /tmp/studio.mp4 --studio
python3 tools/window_preview.py /tmp/evening.mp4 --evening
```

## Галерея

После `pio run -e d1_mini` выполните `python3 tools/gallery.py ../GyverTwink-54.mp4`. Нужны Linux, Node.js, g++, Pillow с WebP, Noto Sans, fontconfig и FFmpeg с libx264. Путь к исходникам FastLED 3.5.0 можно задать через `--fastled /путь/к/FastLED/src`.

Генератор запускает каждый режим в отдельном процессе на модели из 100 светодиодов. Он использует функции эффектов прошивки и палитры и шум FastLED. Девять анимаций записываются в `docs/gallery/`. Полный MP4 хранится в ветке `media`.

## Совместимость

- Объявляйте типы из сигнатур функций скетча в `types.h`, чтобы они были доступны прототипам Arduino. При изменениях формата EEPROM и сцен запускайте `python3 tests/check_layout.py` и проверяйте чтение старых сцен.
- После изменения страницы обновите `web_page.h` и проверьте его командой `python3 tools/gen_web.py --check`. Правила запросов описаны в [HTTP API](docs/WEB_API.md).
- При изменениях UDP проверяйте поиск в Android и повторы команд через `make -C tests stand`. Задержка ответа на поиск зависит от адреса платы, чтобы несколько контроллеров не отвечали одновременно.
- В локальных копиях EEManager и SimplePortal изменены адресация памяти и настройка пароля точки доступа. При обновлении библиотек сохраните эти изменения.
