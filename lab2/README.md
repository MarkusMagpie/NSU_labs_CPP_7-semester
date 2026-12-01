## Сборка

```bash
cd ~/Desktop/NSU_labs_CPP_7-semester/lab2
rm -rf build && mkdir build && cd build
cmake .. -DWITH_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build . -j"$(nproc)"
```

Из каталога `build` запуск программы и тестов:

```bash
./bank
ctest --output-on-failure
```

## Демонстрационный сценарий 1

В `examples/demo1.txt` находятся начальные таблицы и события одного банковского дня.
Сценарий показывает:
- два обращения к одному рабочему месту: Bob ждет, пока Alice закончит две услуги;
- запросы баланса и заявку Alice на дебетовую карту;
- начисление дневных процентов по вкладу Alice при закрытии дня;
- дневную статистику рабочего места и журнал перевода с лицевого счета банка.

Запуск программы:
```bash
./bank < ../examples/demo1.txt
```
Вывод:
```
1 # 10:5 # Balance of 101 # 1000.000
1 # 10:15 # Debit Card Application Received
1 # 10:20 # Balance of 102 # 2000.000
1 # 19:0 # 900 -> 101 # 1.000
1 # Client Manager # 1 # 2
```
