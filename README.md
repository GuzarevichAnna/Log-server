# Log-server

Запуск программы:

```bash
./log_server --mode=foreground|background --log-file=...
```

Параметры `--mode` и `--log-file` необязательные, по умолчанию будет использовано `--mode=foreground` и `log-file=/var/tmp/log_server_log.txt`.

## Базовый тестовый сценарий
Проделать следующие шаги для каждого из режимов (foreground и background):
1. Между всеми действиями ждать 20-40 секунд, чтобы убедиться, что диагностическое сообщение печатается на всех этапах работы программы (оно должно печататься каждые 20 секунд).
2. Послать данные в канал из другого процесса через cat (вводя данные как в терминале, так и из файла). Ожидаемое поведение: log_server сразу дублирует данные в консоль (в режиме foreground) либо в лог-файл (в режиме background). При закрытии писателя без завершающего перевода строки log_server добавляет перевод строки в свой вывод. После закрытия писателя log_server продолжает ждать данные и при появлении нового писателя продолжает выводить поступающие данные. При существовании одновременно нескольких активных писателей log_server выводит данные от них всех в порядке поступления данных в канал.
3. Послать серверу сигнал SIGTERM (через утилиту kill) (в разные моменты: когда в канал никто не пишет, когда есть активный открытый писатель). Ожидаемое поведение: log_server выводит сообщение о том, что получен SIGTERM, печатает статистики и завершает работу. Файл канала удаляется.
4. Послать сигнал SIGINT (попробовать через kill, а для foreground также через Ctrl+C) (в разные моменты: когда в канал никто не пишет, когда есть активный открытый писатель). Ожидаемое поведение: log_server выводит сообщение о том, что получен SIGINT, в случае активного писателя дочитывает данные, пока писатель не закроется, затем печатает статистики и завершает работу. Файл канала удаляется.
5. Послать SIGQUIT (попробоватьчерез kill, а для foreground также черезCtrl+\). Ожидаемое поведение: программа никак не реагирует на этот сигнал и продолжает работу.
6. Послать SIGUSR1 (в разные моменты: когда в канал никто не пишет, когда есть активный открытый писатель). Ожидаемое поведение: выводятся статистики, затем log_server продолжает дублировать в свой лог всё, что пишут в канал, как и до получения сигнала.
7. Только для запуска в foreground: послать сигнал SIGHUP (попробовать через kill, а для foreground также посредством зактрытия терминала) (в разные моменты: когда в канал никто не пишет, когда есть активный открытый писатель). Ожидаемое поведение: log_server печатает в консоль "Daemonizing" (если сигнал был послан через kill), затем открепляется от консоли, в лог-файле появляется сообщение о том, что программа демонизировалась из-за получения сигнала SIGHUP, выводятся статистики. Повторить пункты 1-6, убедиться, что всё работает, как в foreground, только сервер пишет не в консоль, а в файл.
8. Послать демонизированной программе SIGHUP. Ожидаемое поведение: программа никак не реагирует на этот сигнал.
9. Послать программе SIGKILL. Ожидаемое поведение: программа завершается сразу, не выводя дополнительных сообщений. Файл канала не удаляется.  

### Результат работы программы на базовом тестовом сценарии

Приложен только вывод для foreground, для background аналогично

```bash
anna@kvadra:~/SPBU/OS/lab7$ ./log_server 
Diagnostics message: waiting for data
Diagnostics message: waiting for data
writer_1_msg_1
Diagnostics message: waiting for data
writer_1_msg_2
Diagnostics message: waiting for data
data_from_file_1
Diagnostics message: waiting for data
Diagnostics message: waiting for data
writer_2_msg_1_no_newline
Diagnostics message: waiting for data
writer_3_msg_1
Diagnostics message: waiting for data
Diagnostics message: waiting for data
parallel_writer_msg1
writer_3_msg_2
Diagnostics message: waiting for data
Diagnostics message: waiting for data
Received SIGTERM while opening FIFO, stopping now
Statistics:
        messages count = 4
        messages total length = 122
        alarms count = 11
anna@kvadra:~/SPBU/OS/lab7$ ./log_server 
Diagnostics message: waiting for data
writer_1_msg_1
Diagnostics message: waiting for data
^CReceived SIGINT while reading from FIFO, continuing reading to the end of FIFO, then stopping
Diagnostics message: waiting for data
writer_1_msg_2
Statistics:
        messages count = 1
        messages total length = 30
        alarms count = 3
anna@kvadra:~/SPBU/OS/lab7$ ./log_server 
Diagnostics message: waiting for data
writer_1_msg_1
^CReceived SIGINT while reading from FIFO, continuing reading to the end of FIFO, then stopping
Diagnostics message: waiting for data
writer_1_msg_2
Diagnostics message: waiting for data
writer_2_msg_1
Diagnostics message: waiting for data
writer_2_msg_2
Statistics:
        messages count = 1
        messages total length = 60
        alarms count = 4
anna@kvadra:~/SPBU/OS/lab7$ ./log_server 
^\
Diagnostics message: waiting for data
^\Diagnostics message: waiting for data
Diagnostics message: waiting for data
Statistics:
        messages count = 0
        messages total length = 0
        alarms count = 3
Statistics:
        messages count = 0
        messages total length = 0
        alarms count = 3
Diagnostics message: waiting for data
writer_1_msg_1
Statistics:
        messages count = 1
        messages total length = 15
        alarms count = 4
Diagnostics message: waiting for data
Daemonizing
```

Далее программа писала в лог-файл:

```bash
Daemonization requested by SIGHUP
Statistics:
        messages count = 1
        messages total length = 15
        alarms count = 5
Diagnostics message: waiting for data
Diagnostics message: waiting for data
Diagnostics message: waiting for data
Statistics:
        messages count = 1
        messages total length = 15
        alarms count = 8
Diagnostics message: waiting for data
```
## Дополнительные тестовые сценарии:
1. Послать SIGINT при активном писателе, а затем SIGTERM до того, как писатель закроется. Ожидаемое поведение: после SIGINT программа выводит сообщение о получении SIGINT, продлжает читать данные, но при получении SIGTERM сразу завершается с сообщением о получении SIGTERM и выводом статистик, не дочитывая данные.
2. Отправить большое количество байт в канал (например `dd if=/dev/urandom of=/var/tmp/log_server_fifo bs=20M count=1`), проверить, что программа не ломается и после логирования данных продолжает нормально выводить диагностические сообщения. Вывести статистики и убедиться, что `messages total lenth` ранвно количеству отправленных в канал байт, а также что `alarm count` увеличился (можно предварительно в коде увеличить частоту алармов, чтобы удобнее было отследить, что они не теряются даже при активном потоке данных).

## Сложности и хитрости
Особых сложностей и хитростей не было. Единственное, что меня смущает в моей реализации, -- это то, что программа может навечно заблокироваться в open, если ей пришел SIGTERM или SIGINT сразу перед входом в open и больше никто не собирается писать в fifo. Я попыталась миниизировать вероятность этого, поставив проверки флагов `received_sigterm` и `received_sigint` прямо перед open, но всё же эти проверки происходят не атомарно с вызовом open. Я не нашла простых способов решить эту проблему и оставила, как есть, потому что вероятность того, что сигнал попадет в этот маленький промежуток, достаточно мала, и при тестировании такого ни разу не произошло.
