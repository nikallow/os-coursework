# os-coursework

Курсовой проект по ОС, вариант 30. Мгновенные и отложенные сообщения через POSIX shared memory.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/server
```

В отдельных терминалах:

```sh
./build/client --login user1
./build/client --login user2
```

`/send user2 Привет`, `/after 5s user2 Сообщение`, `/quit`.

Бенчмарк (при остановленном сервере): `python3 bench.py`.
