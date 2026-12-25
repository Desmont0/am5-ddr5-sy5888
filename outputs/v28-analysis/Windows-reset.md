# Как Windows 11 выбирает способ перезагрузки на этом ПК

## Результат

Наиболее вероятный первый штатный запрос сброса в изученной ветке HAL идёт гипервизору Microsoft. Механизм физического сброса платы за этой границей не установлен. Эксперименты D и E проверяют возможность воспроизвести симптом до запуска Windows. Сходство симптомов не доказывает тождество механизмов.

## Локальные данные

- Windows 11 Pro 25H2, сборка 26200.8246. Версия файла ntoskrnl.exe 10.0.26100.8246. SHA-256 701238DE5BA76F55ED65A874D16447DC491AB8D73ABF513AEE9A403BBEAF332B.
- Открытые символы Microsoft ntkrnlmp.pdb, идентификатор 04A313E5C86A0212FB000E449E728D8C1. GUID совпадает с записью отладки PE. Статический анализ файла с диска.
- BCD hypervisorlaunchtype Auto. Win32_ComputerSystem.HypervisorPresent = True. Win32_DeviceGuard.VirtualizationBasedSecurityStatus = 2. В журнале System есть Microsoft-Windows-Hyper-V-Hypervisor, событие 1 об успешном запуске.
- CPUID 40000000h сообщает Microsoft Hv. CPUID 40000001h EAX = 31237648h (Hv#1). CPUID 40000004h EAX = 00940D1Ch. Бит 4 равен единице. [Microsoft TLFS, Feature and Interface Discovery](https://learn.microsoft.com/en-us/virtualization/hyper-v-on-windows/tlfs/feature-discovery).

## Код этой сборки

RVA приведены относительно образа ядра. В HalpMiscGetParameters (0xC0E87A–0xC0E8BC) при наличии совместимого гипервизора бит 4 CPUID 40000004h управляет установкой HalpHvUsedForReboot. Проверка Hv#1 видна в HalpIsMicrosoftCompatibleHvLoaded. HalpShutdownReset вызывает HalReturnToFirmware(3), далее виден HalpReboot. Маршрут может включать дополнительные зарегистрированные обработчики и остановку других процессоров.

В HalpPowerWriteResetCommand после проверки обработчика и подготовки перезапуска на участке 0x543596–0x5435A8 проверяется HalpHvUsedForReboot и при ненулевом значении посылается запрос сброса гипервизору. При пропуске этой ветки либо возврате управления код далее может использовать регистр ACPI FADT, затем при соответствующих условиях контроллер клавиатуры и сброс UEFI. В изученной функции нет прямого выбора D или E. Данные BIOS 4016 о B2/BE характеризуют один путь, а не гарантированный выбор ОС.

## Ограничения

Не выполнялась трассировка последнего этапа сброса. Публичный PDB для локальной версии hvax64.exe по её идентификатору сервер Microsoft не выдал. Какие команды гипервизор отправляет аппаратуре, не подтверждено. В v28 до старта Windows гипервизор этой ОС не участвует. Параметры BCD, виртуализации и BIOS оставлены без изменений.
