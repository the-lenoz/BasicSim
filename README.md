# TOY ISA 2

Интерпретатор TOY ISA 2 v1.2 на C++23. Поддерживает `CLZ`, `LI`, `SYSCALL`, `ST`, `STP`, `BNE`, `BEQ`, `SELC`, `ST!`, `J`, `SSAT`, `LD`, `SBIT`, `ADD` и `ADDI`.

## Сборка и запуск

Нужны CMake 3.24 или новее и компилятор со стандартной библиотекой C++23, включая `std::expected`. Сборка и тесты запускаются из каталога проекта.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Готовый образ находится в `examples/fib_10.bin`. Программа Фибоначчи передаёт `F(10)` в гостевой `exit`, поэтому её результат виден в коде процесса.

```sh
status=0
./build/toyisa examples/fib_10.bin || status=$?
test "$status" -eq 55
```

Чтобы выполнить тот же образ без кэша, передайте `--cache=off` после имени файла. По умолчанию действует `--cache=on`. Команда `./build/toyisa-fixtures build/examples` заново создаёт этот образ и другие тестовые бинарники.

## Замеры

```sh
./build/toyisa-bench
./build/toyisa-bench --workload=crc --cache=both --samples=21
```

`fib` выполняет миллион итераций, `crc` вычисляет CRC-8/SMBus на 4096 байтах, `conflict` выполняет миллион итераций с переходами между `0x0100` и `0x1100`. Вход CRC генерируется через `xorshift32` с начальным состоянием `1`. Параметры CRC включают полином `0x07`, начальное значение `0`, обработку от старшего бита и финальный XOR `0`.

По умолчанию выполняются 11 замеров для каждого режима и нагрузки. Перед замерами бенчмарк сверяет результаты с эталоном, сравнивает регистры, `PC` и RAM двух режимов и считает исходы условных переходов. Прогрев и загрузка образа находятся вне таймера. Каждый замер начинается с пустого гостевого кэша. Отчёт показывает медиану и диапазон `нс/гостевую инструкцию`. Отношение `off/on` больше единицы означает выигрыш от кэша.


```sh
perf stat -e cycles,instructions,branches,branch-misses,cache-misses -- \
  ./build/toyisa-bench --workload=crc --cache=on --samples=101
perf stat -e cycles,instructions,branches,branch-misses,cache-misses -- \
  ./build/toyisa-bench --workload=crc --cache=off --samples=101
```

`perf` измеряет весь хостовый процесс, включая подготовку и диагностический запуск. Число гостевых промахов и исходы гостевых переходов печатает сам бенчмарк.

## Debug и санитайзеры

```sh
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug --parallel
ctest --test-dir build-debug --output-on-failure

cmake -S . -B build-sanitize -DCMAKE_BUILD_TYPE=Debug -DTOYISA_SANITIZERS=ON
cmake --build build-sanitize --parallel
ctest --test-dir build-sanitize --output-on-failure
```

CTest проверяет кодировки и эффекты всех 15 инструкций, обработку ошибок, инвалидацию кэша после `ST`, `ST!` и `STP`, коллизии, повторную загрузку образа и результаты Fib и CRC. Интеграционные тесты запускают raw-бинарник Фибоначчи через CLI в обоих режимах.
