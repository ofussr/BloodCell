# Повторяемая сборка в исходном дереве Blood

Этот путь использован при проверке 0.1.0. Нужен компилятор и исходники Blood одного выпуска v0.0.26. Получите их с официального https://github.com/anomalyco/blood/releases/tag/v0.0.26.

1. В отдельной копии исходников Blood создайте apps/bloodcell (не перезаписывайте существующий проект).
2. Скопируйте туда main.blood, model.blood, layout.blood, fixture.blood, native.blood, scan_api.blood, live.blood и package.blood, а также каталог scanner/ целиком.
3. Только в копии package.blood удалите по два обозначения `source: .Blood` (с предшествующими запятыми) и поле `allow_callbacks: ["blood_ui_live_relayout_cb"]` с запятой. Локальные члены workspace Blood не используют внешний источник и разрешение внешнего callback.
4. Выполните из корня Blood:

```
blood check bloodcell
blood test apps/bloodcell
blood build bloodcell.main -o BloodCell
```

Для Windows выходной файл BloodCell.exe. На Linux для нестандартного расположения wgpu-native используйте описанный upstream в pkg/ui/README.md Clang wrapper и BLOOD_CC. Для сборки с полноценным графическим хостом необходимы графические зависимости. Headless-заглушки могут пройти тесты, но не позволяют открыть окно.

Рабочий интерфейс 0.1.0 использует динамическое дерево; не передавайте приложению произвольные параметры запуска. Для тестирования без окна используйте blood test. В приложении не должно быть режима сохранения PNG.

## Windows

Обычный Windows PowerShell без среды MSVC может дать повторяющуюся ошибку:
`refused external package ui ... concurrencysal.h resolves outside package root`.
Не изменяйте права или ограничения компилятора и не отключайте ExecutionPolicy.

Основной способ: запустить из папки проекта в PowerShell

```powershell
.\build-and-run.cmd
```

Командный файл находит Visual Studio с C++ инструментами через VSINSTALLDIR или штатный vswhere (независимо от диска установки), вызывает VsDevCmd.bat с x64 параметрами, проверяет наличие cl.exe и blood, выполняет блокировку зависимостей и сборку. Запускает приложение только при успешной сборке.

Ручной эквивалент: откройте «x64 Native Tools Command Prompt for Visual Studio» из меню «Пуск» и перейдите в каталог проекта. Не запускайте обычный PowerShell без среды MSVC.

В открывшейся командной строке CMD:

```cmd
blood pkg lock
blood build bloodcell.main --target x86_64-pc-windows-msvc -o BloodCell.exe && BloodCell.exe
```

Не запускать старый BloodCell.exe после неудачной сборки. Командный файл предназначен только для разработки, не изменяет ограничения записи самого приложения. Исполнение обновлённого универсального командного файла требует повторной проверки на Windows. Для воспроизводимости используйте Blood 0.0.26; package.lock создаётся штатной командой blood pkg lock, а не вручную.

## Linux: сборка из отдельного каталога проекта

Пользователь подтвердил компиляцию, запуск нативного окна и сканирование корневой файловой системы. При системной установке зависимостей не нужен `wgpu-clang` или `BLOOD_CC`.

Необходимы Blood v0.0.26, Clang 19+, драйвер Vulkan, wgpu-native v29 и заголовки Wayland, XCB, xkbcommon, FreeType, HarfBuzz и Fontconfig. См. [официальную документацию Blood v0.0.26](https://github.com/anomalyco/blood/blob/v0.0.26/README.md). При нестандартной установке wgpu-native может понадобиться [обёртка Clang](https://github.com/anomalyco/blood/blob/dev/pkg/ui/README.md#linux-install-wgpu-native-outside-the-system-search-paths).

Из каталога BloodCell:

```bash
mkdir -p "$HOME/.local/bin"
blood pkg lock &&
blood build bloodcell.main -o "$HOME/.local/bin/BloodCell" &&
"$HOME/.local/bin/BloodCell"
```

Если исходники на флешке FAT32 с параметром монтирования `showexec`, Linux может не разрешить запуск файла без расширения .exe непосредственно с этого носителя. На проверенной машине помог вывод бинарника в пользовательский каталог на системном диске. Не нужно перемонтировать флешку, менять её права или запускать приложение от root. Для повторного запуска достаточно `"$HOME/.local/bin/BloodCell"` (или `BloodCell`, если каталог добавлен в PATH).

Установка системных зависимостей может требовать прав администратора; сборка и запуск приложения — нет. Запись компилятором и средствами разработки не относится к политике запрета записи исполняемой программы.

## Отдельный тест сканера на Linux

Из каталога проекта выполните `python3 tests/check_scanner.py` (нужен C-компилятор). Выделенный тестовый вход собирается только при BC_TEST; в приложение не включается.
