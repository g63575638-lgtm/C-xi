# game2d — модуль 2D-игр

`#add game2d;` вместе с `#add gui;` (рисует на canvas). Спрайты, простая физика, тайловые карты, камера, частицы и лучи — игра в пару десятков строк.

```
#add core; #add gui; #add game2d; #add keyboards;
fn main() {
    window("Игра", 800, 500);
    canvas(0, 0, 800, 500);
    game_start(800, 500);                 // размер мира
    game_gravity(0.0, 900.0);
    let пол = sprite_box(400.0, 470.0, 800.0, 40.0, 0x44AA55);  sprite_static(пол, true);
    let герой = sprite_box(100.0, 100.0, 32.0, 48.0, 0xFFC93C); sprite_dynamic(герой, true);
    on_frame(кадр);  gui_run();
}
fn кадр(f64 dt) { game_step(dt); game_draw(); }
```

## Тела

* **static** (`sprite_static`) — неподвижные стены и платформы; **dynamic** (`sprite_dynamic`) — гравитация, столкновения, толчки; по умолчанию спрайт *kinematic*: двигается своей скоростью и не отталкивается.
* Формы: `sprite_box(x, y, w, h, цвет)`, `sprite_circle(x, y, r, цвет)`, `sprite_image(путь, x, y, w, h)` (картинка, в том числе из `#addasset`), `sprite_sheet` + `sprite_animate` для кадров.
* Физика: `sprite_bounce`, `sprite_friction`, `sprite_mass`, `sprite_drag`, `sprite_gravity_scale`, `sprite_impulse`, `sprite_force`, `sprite_jump(id, скорость)` (прыгает, только если стоит на земле), `sprite_on_ground/on_wall/on_ceiling`.
* **sensor** (`sprite_sensor(id, true)`) — монетки и зоны: касание фиксируется, но не толкает.
* Теги и события: `sprite_set_tag`, `sprite_touching_tag(id, "coin")`, `sprite_touching(a, b)`, `collision_count/a/b/nx/ny`.
* Запросы: `sprite_at(x, y)`, `sprite_distance`, `ray_cast`, `line_of_sight`, `sprite_move_towards`, `sprite_look_at`.

## Тайлы

```
tilemap_load("....\n.##.\n####\n", 32.0);   // # = плитка 1, '1'..'9' = плитки 1..9
tile_color(1, 0x5B7B4A);  tile_solid(2, false);
let точки = tilemap_marks(текст, "C", 32.0); // центры всех букв C (x, y, x, y, …): монеты, враги, старт
```
Или `tilemap(cols, rows, размер)`, `tile_set`, `tile_fill`, `tile_get`, `tile_at_world`.

## Камера, частицы, мир

`cam_follow(id, плавность)`, `cam_pos`, `cam_zoom`, `cam_clamp(true)`, `cam_shake(сила, секунды)`, `screen_to_world_x/y`; `particles_burst`, `particles_spray`, `particles_gravity`; `game_bounds(true)` (не выпускать за мир), `game_pause`, `game_time_scale` (замедление), `game_debug(true)` (рамки столкновений), `game_background`, `game_no_background` (рисовать свой фон), `game_random`, `game_seed`.

Физика — AABB и круги, импульсный решатель с итерациями; тела не вращаются (`sprite_set_angle/spin` — только вид). Рассчитано на сотни тел. Примеры: `examples/game2d/platformer.cxi`, шаблон `cxi new игра --game2d`.
