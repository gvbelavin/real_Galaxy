# Real Galaxy

## Скриншоты

### Начальное распределение звёзд

![Начальное состояние галактики](docs/galaxy_early.jpg)

### Гравитационное возмущение

![Возмущённая галактика](docs/galaxy_perturbed.jpg)

### Спиральная структура

![Спиральная структура галактики](docs/galaxy_spiral.jpg)

## Управление

| Клавиша или действие | Функция |
|---|---|
| ЛКМ + движение мыши | Временный массивный объект в плоскости диска |
| ПКМ + движение мыши | Вращение камеры |
| Колесо мыши | Масштаб |
| `Пробел` | Сильное гравитационное возмущение |
| `C` | Кинематографический облёт камеры |
| `P` | Пауза |
| `R` | Новая галактика |
| `H` или `F1` | Показать справку |
| `Esc` | Выход |

## Запуск проекта в Windows

### Самый простой способ

Откройте папку проекта и запустите двойным щелчком:

```text
Run_RealGalaxy.cmd
```

Этот сценарий автоматически соберёт проект, если исполняемый файл отсутствует, а затем запустит программу.

Готовую сборку также можно запустить напрямую:

```text
build\RealGalaxyClarity.exe
```

### Сборка и запуск через терминал

Откройте `cmd` или PowerShell в корне проекта и выполните:

```bat
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\build.ps1" -Run
```

Сценарий создаст `build\RealGalaxyClarity.exe` и сразу запустит программу.

Только сборка без запуска:

```bat
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\build.ps1"
```

### Запуск свежей копии с GitHub

```bat
git clone https://github.com/gvbelavin/real_Galaxy.git
cd real_Galaxy
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ".\build.ps1" -Run
```

### Требования для сборки

- Windows x64;
- Zig 0.13.0;
- видеокарта и драйвер с поддержкой OpenGL.

Сценарий сборки ищет Zig в `.tools\zig-windows-x86_64-0.13.0\zig.exe`, в соседнем проекте `Real_water\.tools` или в системном `PATH`.

Для запуска уже собранного `RealGalaxyClarity.exe` Zig не требуется.
