# refal2c Guardian — прозрачная защита дистрибутива

Этот каталог содержит рабочий механизм защиты линейки `refal2c` + PCC-судей
(L5–L9): водяные знаки сборок, манифест хэшей, лицензионный гейт для закрытых
сборок и минимальные уведомления о запуске/событиях для сборок, где владелец
заранее настроил endpoint.

## Состав

| Файл | Назначение |
|---|---|
| `license_guard.py` | идентичность сборки, проверка манифеста, entitlement, очередь событий, CLI |
| `stamp_distribution.py` | штамповка копии дистрибутива: ID сборки/получателя + `BUILD_MANIFEST.json` + строка реестра |
| `telemetry_receiver.py` | приёмник событий на чистом stdlib: пишет JSONL-лог и печатает `GUARDIAN-EVENT ...` |
| `GUARDIAN_NOTICE.md` | текст уведомления для дистрибутива |
| `tests/test_license_guard.py` | юнит-тесты ядра |

## Быстрый старт

### Публичная сборка (без телеметрии и без лицензионного гейта)

```bash
python3 stamp_distribution.py \
  --src /tmp/karliukou-double/bench/refal2c \
  --dst /tmp/refal2c-public-2026.12.26 \
  --build-id 2026.12.26-public \
  --distribution-id public \
  --recipient-id public \
  --registry ~/guardian-registry.jsonl
```

В такой сборке программы не отправляют сетевых запросов. Идентичность видна
в `license_guard.py`, в заголовках сгенерированного C/Go и в манифесте.

### Лицензионная сборка одному получателю

1. Поднимается приёмник (на своём HTTPS-хосте или за reverse-proxy):

```bash
GUARDIAN_TELEMETRY_TOKEN='длинный-случайный-токен' \
GUARDIAN_WEBHOOK_URL='https://.../твой-webhook' \
python3 telemetry_receiver.py --host 127.0.0.1 --port 8765 \
  --log /var/log/refal2c-guardian.jsonl
```

2. Штампуется сборка получателя:

```bash
REFAL2C_TELEMETRY_TOKEN='тот-же-токен' python3 stamp_distribution.py \
  --src bench/refal2c --dst /tmp/refal2c-licensee42 \
  --build-id 2026.12.26-rel1 --distribution-id rel1 \
  --recipient-id licensee42 --licensee-id licensee42 \
  --license-required \
  --telemetry-endpoint https://твой-хост/event \
  --registry ~/guardian-registry.jsonl
```

3. Выдаётся подписанное entitlement (секрет только на стороне владельца):

```bash
REFAL2C_LICENSE_HMAC_SECRET='секрет-выдачи' \
python3 license_guard.py issue-license \
  --license-id LIC-2026-0042 --licensee-id licensee42 \
  --distribution-id rel1 --build-id 2026.12.26-rel1 \
  --expires-at 2027-12-26T00:00:00Z \
  --output licensee42.entitlement.json
```

Проверка в сборке получателя:

```bash
REFAL2C_LICENSE_FILE=licensee42.entitlement.json \
REFAL2C_LICENSE_HMAC_SECRET='секрет-проверки-в-окружении-получателя' \
python3 license_guard.py check-license
```

> Честное замечание: HMAC-секрет проверки должен как-то попасть в среду
> запуска; кто им владеет, тот может подписать своё entitlement. Для жёсткой
> коммерции лучше асимметричная подпись (публичный ключ в сборке, приватный у
> владельца) — интерфейс `verify_entitlement` это допускает, конкретная
> криптосистема подключается отдельно. Для публичных сборок гейт выключен и
> секрет не нужен.

## Что отправляется приёмнику

Только allow-listed поля: время, имя компонента (`refal2c`, `pcc_fn_judge` и
т.п.), событие (`start`, `generate`), версия, build/distribution/recipient ID
и пара технических полей (`target`, `input_mode` для генератора). Никаких
имён файлов, путей, исходников и входных данных.

Без настроенного endpoint `notify()` — no-op. Если endpoint недоступен,
событие кладётся в локальную очередь
(`~/.cache/refal2c/guardian-events.jsonl`) и отправится при следующем
успешном заходе. `REFAL2C_NO_TELEMETRY=1` полностью отключает отправку.

## Проверка целостности копии

```bash
python3 license_guard.py verify-manifest --base /tmp/refal2c-public-2026.12.26
```

Изменённые или пропавшие файлы из манифеста завершат запуск программ линейки
с понятной лицензионной ошибкой. Для локальной разработки — явный обход
`REFAL2C_GUARDIAN_ALLOW_MANIFEST_MISMATCH=1`.

## Границы механизма

* Это provenance и подотчётность, а не абсолютная защита от копирования:
  владелец машины может вырезать проверку из открытой копии.
* Токен телеметрии в штампованной сборке читаем её держателем — это метка
  маршрутизации для приёмника, а не секрет.
* Без интернета уведомление не уйдёт; оно встанет в очередь до следующего
  сетевого запуска.
* Механизм не меняет лицензии исходного репозитория (Apache-2.0 / CC BY /
  legacy-области в `LICENSE-POLICY.md`): лицензионный гейт включается только
  для специально штампованных закрытых сборок.
