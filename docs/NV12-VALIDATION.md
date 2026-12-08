# NV12: двухминутный замер 7 декабря 2026

По просьбе пользователя новая сборка оставлена на Orange Pi: ядро
6.18.57-nv12-exp3, экспериментальный frame-tap-video, SFT_DIRECT_NV12=1,
SFT_PARALLEL=0. Выбор сохраняется после перезагрузки через boot links и
systemd drop-in nv12.conf. Штатное ядро и production binary сохранены.
SysDVR 1.3.1 не изменён; check-legacy.py и git diff --check проходят.

## Методика

Реальный поток 1920x1080 / 30 FPS. После загрузки и прогрева собраны
120 снимков ALSA с паузой 1 секунда (интервал немного больше 120 с из-за
накладных расходов команд); 24 окна по 150 видеокадров, примерно 120 с.
Начало 18:38:39 по часам платы (UTC; 21:38:39 Москва).
Видеометрики идут от получения пакета клиентом, не от момента захвата
на Switch. vblank — момент обновления HDMI, не измерение панели.

| Показатель | Результат |
| --- | ---: |
| Получение → подача кадра HDMI, среднее | 6.143 мс |
| Среднее p95 отдельных окон обработки | 6.517 мс |
| Получение → vblank, среднее | 12.549 мс |
| Среднее p95 отдельных окон до vblank | 13.599 мс |
| Максимум до vblank | 28.63 мс |
| Разница средних: ожидание после обработки до vblank | 6.406 мс |
| FPS декодирования, 10-секундные окна | 30.00 |
| Интервалы показа >42 мс | 23 из 3600 (0.64%) |
| Максимальный интервал показа | 83.33 мс |
| Температура в конце | 63.323 °C |

Показатели p95 усреднены по окнам; это не общий p95 всех кадров.
6.14 мс подтверждают ранее измеренные ~6.18 мс прямого NV12.
Предыдущие GPU-контроли: ~13.49 мс обработки, выигрыш около7.34 мс.
Сравнение до vblank между разными запусками зависит от фазы развёртки:
не приписывать весь выигрыш этой величины оптимизации.

## Звук и ошибки

120 из120 снимков ALSA: RUNNING. Очередь ALSA в среднем42.192 мс,
минимум26.833, максимум50.000 мс при48кГц. Это только очередь на
выходе платы, не полная задержка звука от Switch и не проверка A/V
синхронизации акустическим измерением. Размер ALSA-буфера не менялся.

Для получения итоговых счётчиков клиент один раз штатно остановлен и
сразу запущен снова. Полная сессия со стартом/прогревом длиннее самого
двухминутного окна:4929 декодировано,4923 показано,6 устаревших кадров
пропущено;4929 аудиопакетов. failed=0; underruns=0; write_errors=0;
audio_queue_overflows=0; stale_audio_bytes=0; один стартовый reanchor.
Максимум вызова записи аудио50.168мс не является задержкой звука.
Нет отказа NV12 atomic commit / отката на GPU / аварийного завершения.
В dmesg есть загрузочные pinctrl сообщения для UART/SPI/MMC; ошибок
видеодекодирования/DRM в ходе теста не обнаружено.

23 длинных интервала — реальные нерегулярности показа, не скрывать их
под формулировкой «ошибок нет». Причина этим тестом не установлена.
После намеренного перезапуска изменилось соотношение фаз к vblank:
в одном последующем окне21/150 интервалов >42мс, максимум83.33мс.
Этот хвост не входит в двухминутные итоги; требует отдельного анализа
плавности и не означает доказанную полную стабильность нового режима.

## Состояние после теста

Фаза completed, NV12-клиент снова active. Защитный откат отключён после
успешной проверки; marker удалён. Таймер при необходимости возвращён
к180с, но disabled. Новая сборка оставлена согласно просьбе пользователя.
Первый запуск откатился на stock: Wi-Fi не дал вовремя подтвердить
проверку. Повтор сделан автономным, сохранил результаты на самой плате.
Никакие модули HDMI/USB не выгружались, /lib -> usr/lib не изменялся.

## Current CPU sample

A subsequent30.002s `/proc/stat` and process CPU-tick sample of the same
1080p30 NV12 worker measured4.566% of one core for the client, and1.618%
busy across all four cores for the entire system (including the client).
These use different denominators; client share of all four cores is1.142%.
RSS76140KiB (~74.36MiB), MemAvailable1297692KiB (~1267.3MiB),
CmaFree66676KiB (~65.11MiB), temperature61.703°C.
This is a30-second descriptive sample, not a controlled CPU benchmark.

Raw measurements are retained in the owner's local working-folder research
notes. Summary values here omit board addresses and private configuration.
No release defaults, Switch package or frozen SysDVR implementation changed.

## Follow-up: GPU/NV12/GPU and ten-minute NV12, 2026-12-07

Same USB/decoder/audio process; synchronous presentation throughout. SIGUSR2
changed only the video path. Three ~120-second phases were followed by a
600-second NV12 phase. No clock/HDMI mode/USB controller changes were made by
the test. The board wall clock corrected during measurement; metrics use
CLOCK_MONOTONIC. The original controller's wall-clock phase labels therefore
must not be used to infer test duration.

| Phase | GPU before | NV12 | GPU after | NV12 continuous |
| --- | ---: | ---: | ---: | ---: |
| Full 150-presentation windows | 24 | 24 | 24 | 120 |
| Arrival -> HDMI submission average, ms | 13.399 | 6.126 | 13.412 | 6.142 |
| Mean window p95 processing, ms | 13.805 | 6.287 | 13.830 | 6.322 |
| Arrival -> vblank average, ms | 21.911 | 17.728 | 19.413 | 13.796 |
| Arrival -> vblank maximum, ms | 39.84 | 24.62 | 33.06 | 27.47 |
| Display intervals >42 ms | 8/3599 | 6/3599 | 427/3599 | 645/17999 |
| Maximum display interval, ms | 66.67 | 66.67 | 83.34 | 133.33 |
| Input intervals >42 ms | 2/3604 | 6/3606 | 8/3605 | 30/18029 |

The approximately **7.28 ms / 54% processing reduction** is reproducible.
The vblank numbers remain phase-dependent. The ten-minute phase still had
3.58% of display intervals above42 ms; the input was much more regular.
Some 16.67/50 ms quantization is consistent with ready frames crossing refresh
boundaries, but no single cause of all uneven presentation is established.
This run does not establish perfectly even pacing, nor an end-to-end latency.
Input windows are10s; display windows are150 presentations, so counts do not
identify corresponding individual frames or align exactly at mode switches.

### Errors and audio: not a zero-error pass

Final counters across all four phases:29053 decoded,29014 shown,39 obsolete
presentations skipped, failed=0, no NV12 commit rejection or GPU fallback.
Audio: **2 underruns / 2 write errors**, queue overflows=0, reanchors=2
(includes initial anchor), stale prefix discarded=16384 bytes. These two counters
can describe the same recovery events; do not sum them as four separate faults.

Near the end of the continuous phase the audio timeline reports a135.669 ms gap;
the matching10s video-input window reports a135.777 ms maximum gap and only
0.148 ms maximum wait before decode. Whole-session USB-reader queue wait max
was0.042 ms. This provides no evidence of compressed-queue backpressure causing
that specific interruption. It does not distinguish Switch capture/encoding,
USB transport or host scheduling. It also does not locate both ALSA errors:
those totals were only printed at close. No runtime USB/DRM timeout or crash
was found in the captured kernel log.

All191 periodic ALSA samples were RUNNING despite the final underrun counters;
sparse polling is insufficient to prove uninterrupted audio. ALSA output queue
mean42.070 ms, range20.833–50.000 ms. This is not acoustic audio latency.

Continuous-phase120 resource samples: RSS75716 KiB (~73.94 MiB), CmaFree66676 KiB
(~65.11 MiB), both constant. Temperature59.597–61.703°C. Approximate process CPU
was5.05% of one core, from CPU ticks over nominal5s sampling intervals; sample
command overhead makes this an estimate. No memory-growth trend was observed.

### Result and saved evidence

The controller completed and restored the normal dock coordinator/Frame Tap
service; both were verified active. This is a completed measurement with audio
recoveries and uneven presentation, **not clean release acceptance**. The first
attempt started too soon after capture shutdown and exited without frames;
the coordinator recovered. A second start with an8s settling interval produced
the reported session. The existing fast-client-restart limitation remains.

Host build and5 CTest targets pass (LeakSanitizer disabled for sandbox ptrace);
the4 existing native ARM64 CTest targets also pass after the run. The frozen
SysDVR1.3.1 guard passes. No Switch module or stock kernel was replaced.
Raw logs, summaries and resource analysis are saved in the owner's local
`project-notes/release-2.1.0/run-2026-12-07/` directory. Remaining gates are in
[release readiness](RELEASE-2.1.0-READINESS.md).

After completion, the ordinary Frame Tap service streamed for another ~475s.
It then received LIBUSB_ERROR_NO_DEVICE; USB enumeration confirmed the Switch
was absent. The coordinator changed to the active waiting screen, with no
forced USB reset or board reboot. That later service reported1 additional
underrun/write recovery and is **separate from the controlled four-phase totals**.
The cause of console disappearance (sleep, cable, power or other) is not known.
Final board state: exp3 kernel retained, coordinator/waiting active, Switch absent.

## 2026-12-08 installer, cadence and final minute

[Full follow-up report](VALIDATION-2026-12-08.md): explicit kernel update/boot/
confirmation and a real accelerated userspace rollback timer passed on the
existing exp3 board. A 90-second frame trace identifies refresh-boundary cadence
pairs and bursty input; no buffering was added. The final separate 60-second
1080p30 run averaged 6.152 ms processing and 16.229 ms arrival-to-vblank, with
zero video/audio error counters and six 66.67 ms display intervals. This is a
bounded result, not proof that earlier rare gaps or all release gates are solved.

After that final benchmark, the restored normal worker logged one EPIPE/underrun.
The benchmark zero counters do not include this later event; rare audio
interruption remains open, with no buffering increase applied.
