# Хост-тесты прошивки: make -C tests        (юнит-тесты)
#                      make -C tests stand  (стенд протокола: Python-клиент против настоящего кода прошивки)
CXX ?= g++
CXXFLAGS = -std=c++17 -g -O1 -Wall -fsanitize=address,undefined -fno-sanitize-recover=undefined
DEPS = ../firmware/GyverTwink/evening_fx.h ../firmware/GyverTwink/fx_style.h ../firmware/GyverTwink/window_fx.h host_stubs.h host_env.h $(wildcard ../firmware/GyverTwink/*.ino) ../firmware/GyverTwink/types.h ../firmware/GyverTwink/Timer.h ../firmware/GyverTwink/web_page.h

test: test_firmware
	@if grep -n 'strip->showLeds' $(filter-out ../firmware/GyverTwink/colorder.ino,$(wildcard ../firmware/GyverTwink/*.ino)); then \
	  echo 'ОШИБКА: кадр на ленту выводит ledsShow() (colorder.ino), прямой вызов strip->showLeds обходит порядок цветов'; exit 1; fi
	./test_firmware

# PlatformIO временно создаёт *.ino.cpp рядом со скетчем. Запрещаем
# неявное правило Make, которое пытается собрать из него бинарник поверх *.ino.
$(filter %.ino,$(DEPS)): ;

stand: gt_host
	python3 protocol_stand.py ./gt_host

test_firmware: test_firmware.cpp test_web_cases.h test_scene_cases.h test_sched_cases.h test_guard_cases.h test_coords_cases.h test_vcalib_cases.h test_ota_cases.h minitest.h $(DEPS)
	$(CXX) $(CXXFLAGS) $< -o $@

gt_host: host_server.cpp $(DEPS)
	$(CXX) $(CXXFLAGS) -pthread $< -o $@

clean:
	rm -f test_firmware gt_host

.PHONY: test stand clean
