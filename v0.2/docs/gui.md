# 2D GUI (`#add gui;`)

Полный список функций: [api.md](api.md#gui). Ниже — как устроено и как получить полную свободу.

## Основы

Любой объект — числовой дескриптор `i64`. Координаты — пиксели от левого верхнего угла окна (или родителя). Обработчики — именованные функции:

| Событие | Подпись обработчика |
| --- | --- |
| `on_click(id, fn)`, `on_press`, `on_change`, `on_hover`, `on_drop` | `fn(i64 id)` |
| `on_draw(canvas, fn)` | `fn(i64 id)` |
| `on_frame(fn)` | `fn(f64 dt)` — секунды с прошлого кадра |
| `after(мс, fn)`, `every(мс, fn)` | `fn()` |
| `on_mouse_down/up/move/wheel(fn)` | `fn(i64 кнопка)` (1 левая, 2 средняя, 3 правая; координаты — `mouse_x()`, `mouse_y()`) |

Текущее состояние можно хранить в глобальных `let` — они изменяемы и видны во всех подключённых файлах.

## Темы и стиль

`theme("aero" | "light" | "dark" | "minimal" | "glass" | "neon" | "retro" | "pastel" | "sunset" | "paper" | "maximal")` меняет внешний вид всего окна сразу, в том числе у уже созданных виджетов. Frutiger Aero (`"aero"`) — стеклянные кнопки, пузыри, небо с травой.

Чтобы сделать свою тему «с нуля»: `theme_color("accent", 0xFF5500)`, `theme_number("radius", 20.0)`, `theme_font("Georgia", 15.0)` (имена цветов смотрите в `std/gui/gui_part1.inc`, функция `applyTheme`).

Любой виджет: `set_bg`, `set_bg2` + `set_gradient`, `set_shadow(id, размытие, dx, dy, цвет)`, `set_radius`, `set_font_size`, `set_opacity`, `set_style(id, "ключ", число)`, `set_style_color(id, "ключ", цвет)`.

## Экраны и несколько файлов

```
screen("home"); use_screen("home");       // дальнейшие виджеты попадают на этот экран
…
show_screen("home");                       // или button_goto(кнопка, "home")
```

Каждый подключённый через `#connect` файл строит свой экран функцией `build_…()`; главный файл вызывает их и показывает первый. Образец — `examples/gui/app/`.

## Анимации

`animate(id, свойство, цель, мс, плавность)` — свойства `x`, `y`, `w`, `h`, `opacity`, `value`, `scroll`; плавность `linear`, `ease_in`, `ease_out`, `ease_in_out`, `bounce`, `elastic`, `back`. `animate_then(...)` вызывает функцию по окончании (цепочки анимаций). Для покадровых эффектов — `on_frame` и рисование на canvas.

## Canvas — рисуйте что угодно

`canvas(x, y, w, h)` + `on_draw`. Внутри обработчика: `canvas_use(id)`, `clear_canvas(цвет)`, `fill_color/stroke_color/line_width`, `fill_rect`, `fill_round_rect`, `fill_circle`, `rect`, `circle`, `line`, пути, `gradient_rect`, `radial_gradient`, `canvas_font`, `draw_text`, `draw_text_centered`, `draw_text_rotated`, `draw_image*`, `clip_rect/clip_reset`, `line_dash/line_cap/line_join`, `canvas_blend`. Положение мыши внутри холста: `local_mouse_x(id)`, `local_mouse_y(id)`. Шахматы (`examples/gui/chess.cxi`) целиком построены на этом.

## Перетаскивание

`set_draggable(id, true, ограничить_окном)` делает любой виджет перетаскиваемым; `on_drop(id, fn)` вызывается после отпускания. Для собственной логики — `mouse_dx()/mouse_dy()`, `mouse_lock(true)` (курсор захвачен, получаем относительные смещения — камера в 3D).

## Тестирование без экрана

```
CXI_GUI_HEADLESS=1 cxi run app.cxi       # окно не создаётся, но всё работает
inject_click(x, y); inject_key(…); screenshot("shot.png"); gui_quit();
```
`CXI_GUI_MAX_MS=3000` завершает программу через 3 секунды.
