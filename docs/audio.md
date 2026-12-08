# audio — звук

`#add audio;`. Воспроизведение делает системный проигрыватель, поэтому модуль не требует библиотек: macOS — `afplay` (mp3, wav, aac, m4a, flac), Linux — первый найденный из `paplay`, `mpg123`, `ffplay`, `mpv`, `play` (sox), `cvlc`, `aplay`. `audio_backend()` покажет, что используется; `CXI_AUDIO=off` выключает звук.

```
#add core; #add audio;
#addasset (sounds/);                       // файлы встраиваются в программу
fn main() {
    music_loop("sounds/theme.mp3");        // фоновая музыка по кругу
    let прыжок = sound_load("sounds/jump.wav");
    sound_play(прыжок);                    // можно много раз подряд
    sfx_coin();                            // готовые эффекты без файлов: coin jump hit explosion powerup laser click win lose blip step splash
}
```

* Файлы: `sound_load`, `sound_play/play_volume/loop/stop`, `sound_volume`, `sound_playing`, `play_file(путь)`; музыка (один трек): `music_play`, `music_loop`, `music_stop`, `music_volume`, `music_playing`; `audio_master_volume`, `audio_mute`, `audio_stop_all`.
* Синтез: `sound_tone(Гц, мс, громкость)`, `sound_synth(волна, f0, f1, мс, громк., attack, release)` (волны 0 синус, 1 квадрат, 2 пила, 3 треугольник, 4 шум), `sound_noise`, `sound_melody(список_частот, мс_на_ноту, волна, громк.)`, `note_freq(midi)`, `sound_save(id, "файл.wav")`, `sfx("coin")`.
* Файлы можно подключать через `#connect`-стиль: `#addasset (sounds/*.mp3);` — и вызывать `sound_load("sounds/x.mp3")`; найдется и на диске, и во встроенных.

Ограничения: это не аудиодвижок реального времени — задержка старта звука равна запуску проигрывателя (десятки миллисекунд), смешивание делает система. Высота тона (`sound_pitch`) работает только на macOS (`afplay -r`). Не проверено на реальном Mac.
