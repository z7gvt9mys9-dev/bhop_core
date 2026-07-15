# bhop_core

Standalone MetaMod-плагин VIP-банихопа для **Counter-Strike 2** (Linux, C++/Source2SDK).
Без зависимостей от чужих фреймворков: не нужны utils/menus, cookies, sql_mm и gamedata-сигнатуры.

## Что делает

Игрокам с выдачей включается автобхоп: зажатый пробел — серия прыжков без потери
скорости, разгон стрейфами A/D (физика воздуха движка), горизонтальная скорость
ограничена `max_speed`.

Плавность на реальном пинге обеспечивают:
- персональная отправка клиенту `sv_autobunnyhopping 1` (`CNETMsg_SetConVar`) —
  клиентский предикшн выполняет автопрыжок сам, без «стоп на земле → толчок»;
- компенсация трения тика приземления (восстановление горизонтальной скорости);
- обнуление стамины с сетевой нотификацией (chain NetworkStateChanged через
  `__m_pChainEntity`, как в CS2Fixes).

Ограничения по ТЗ: в warmup выключен; включается через `freeze_delay` секунд после
конца freeze time; урон **от врага** отключает бхоп на `hurt_delay` секунд.

## Команды (консоль сервера)

| Команда | Действие |
|---|---|
| `vip_bhop <steamid64> <1\|0>` | Выдать/снять бхоп (игрок должен быть онлайн; выдача живёт до дисконнекта) |
| `bhop_status` | Текущий конфиг, окно активности, маска выдачи |
| `bhop_reload` | Перечитать `configs/bhop.ini` без рестарта |

Интеграция с VIP-плагином (CounterStrikeSharp) — см. [ИНТЕГРАЦИЯ_VIP.md](ИНТЕГРАЦИЯ_VIP.md).

## Конфигурация

`addons/bhop_core/configs/bhop.ini` — режим (1 = подброс velocity, единственный рабочий
в subtick-CS2; 2 = m_bOldJumpPressed, мёртв в текущем движке), `jump_velocity`,
`max_speed`, `freeze_delay`, `hurt_delay`, `block_warmup`, `client_predict`, `debug`.
Отсутствие файла не фатально — дефолты соответствуют ТЗ.

Для разгона выше ~1.1×maxspeed движка серверу нужен `sv_enablebunnyhopping 1` в
`server.cfg`.

## Сборка

Нужны [AMBuild](https://github.com/alliedmodders/ambuild),
[metamod-source](https://github.com/alliedmodders/metamod-source) и
[hl2sdk (ветка cs2)](https://github.com/alliedmodders/hl2sdk):

```bash
mkdir -p build_linux && cd build_linux
python3 ../configure.py --enable-optimize --sdks=cs2 --targets=x86_64 \
  --hl2sdk-root=<deps> --hl2sdk-manifests=<deps>/hl2sdk-manifests \
  --mms_path=<deps>/metamod-source
ambuild
```

Готовая структура для сервера — в `build_linux/package/`
(`addons/bhop_core/**` + `addons/metamod/bhop_core.vdf`).

## Ключевые техники

- `IGameEventManager2` и `CGameEntitySystem` захватываются DVP-хуками через vtable,
  найденную RTTI-сканом ELF (`vtable_finder.cpp`) — без gamedata.
- Поля сущностей — рантайм-оффсеты через ISchemaSystem (`schema.cpp`), включая
  chain-networked записи полей компонентов пешки.
- Кнопки читаются из `m_pMovementServices → m_nButtons → m_pButtonStates`.

## Лицензия

GPL v3.
