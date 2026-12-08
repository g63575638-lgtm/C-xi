# Справочник функций (генерируется: `python3 tools/gen_docs.py`)

Сигнатура: `имя(типы параметров) -> результат`. Подключение: `#add модуль;`.

Базовые встроенные функции (`print`, `println`, `show`, `ask`, `len`, `random`, `push`/`pop` для списков и т.д.) доступны с `#add core;` и описаны в [standard-library.md](standard-library.md). Модуль `keyboard` — псевдоним `keyboards`.


## core  (75 функций)

```
eprint(str)
eprintln(str)
flush()
read_all() -> str
to_int(str) -> i64
to_float(str) -> f64
to_bool(str) -> bool
to_int_or(str, i64) -> i64
to_float_or(str, f64) -> f64
is_int(str) -> bool
is_number(str) -> bool
parse_int(str, i64) -> i64
to_hex(i64) -> str
to_bin(i64) -> str
to_oct(i64) -> str
to_base(i64, i64) -> str
code_of(char) -> i64
char_of(i64) -> char
from_code(i64) -> str
abort()
cxi_version() -> str
bench(fn()) -> f64
ask_yes(str) -> bool
ask_int(str) -> i64
ask_float(str) -> f64
assets_dir(str)
asset(str) -> str
asset_exists(str) -> bool
asset_embedded(str) -> bool
asset_text(str) -> str
asset_size(str) -> i64
asset_bytes(str) -> list<i64>
asset_list() -> list<str>
asset_extract(str, str) -> str
asset_open(str)
to_int(f64) -> i64
to_int(bool) -> i64
to_int(char) -> i64
to_float(i64) -> f64
to_float(bool) -> f64
to_bool(i64) -> bool
to_bool(f64) -> bool
to_char(i64) -> char
round_int(f64) -> i64
floor_int(f64) -> i64
ceil_int(f64) -> i64
to_fixed(f64, i64) -> str
bool_str(bool) -> str
yes_no(bool) -> str
assert_eq(i64, i64)
assert_eq(f64, f64)
assert_eq(str, str)
assert_eq(bool, bool)
assert_near(f64, f64, f64)
assert_ne(i64, i64)
assert_ne(str, str)
panic(str)
todo()
unreachable()
stdin_lines() -> list<str>
read_line_or(str) -> str
read_ints() -> list<i64>
read_floats() -> list<f64>
input_has_data() -> bool
hash_i64(i64) -> i64
hash_combine(i64, i64) -> i64
int_max() -> i64
int_min() -> i64
float_max() -> f64
float_epsilon() -> f64
nan() -> f64
inf() -> f64
is_finite(f64) -> bool
safe_div(f64, f64, f64) -> f64
sign_str(f64) -> str
```

## term  (55 функций, 13 констант)

```
red(str) -> str
green(str) -> str
yellow(str) -> str
blue(str) -> str
magenta(str) -> str
cyan(str) -> str
white(str) -> str
gray(str) -> str
bold(str) -> str
dim(str) -> str
italic(str) -> str
underline(str) -> str
blink(str) -> str
invert(str) -> str
strike(str) -> str
rgb(str, i64, i64, i64) -> str
bg_rgb(str, i64, i64, i64) -> str
style(str, str) -> str
strip_ansi(str) -> str
visible_length(str) -> i64
cursor_to(i64, i64)
cursor_up(i64)
cursor_down(i64)
cursor_right(i64)
cursor_left(i64)
hide_cursor()
show_cursor()
save_cursor()
restore_cursor()
clear_line()
clear_screen()
clear_below()
alt_screen(bool)
set_title(str)
beep()
term_reset()
term_width() -> i64
term_height() -> i64
is_tty() -> bool
raw_mode(bool)
getch() -> i64
getch_timeout(i64) -> i64
kbhit() -> bool
key_name(i64) -> str
read_password(str) -> str
progress_bar(f64, i64) -> str
spinner(i64) -> str
hr(i64, str) -> str
box(str, str) -> str
table(list<list<str>>) -> str
center_text(str, i64) -> str
typewriter(str, i64)
rainbow(str) -> str
banner(str) -> str
menu(str, list<str>) -> i64
```

Константы: `KEY_UP`, `KEY_DOWN`, `KEY_RIGHT`, `KEY_LEFT`, `KEY_HOME`, `KEY_END`, `KEY_DELETE`, `KEY_PAGEUP`, `KEY_PAGEDOWN`, `KEY_ENTER`, `KEY_ESC`, `KEY_TAB`, `KEY_BACKSPACE`

## math  (245 функций, 4 констант)

```
asin(f64) -> f64
acos(f64) -> f64
atan(f64) -> f64
atan2(f64, f64) -> f64
sinh(f64) -> f64
cosh(f64) -> f64
tanh(f64) -> f64
cbrt(f64) -> f64
trunc(f64) -> f64
fract(f64) -> f64
ln(f64) -> f64
log(f64, f64) -> f64
radians(f64) -> f64
degrees(f64) -> f64
gcd(i64, i64) -> i64
lcm(i64, i64) -> i64
factorial(i64) -> i64
fib(i64) -> i64
is_prime(i64) -> bool
next_prime(i64) -> i64
powi(i64, i64) -> i64
powmod(i64, i64, i64) -> i64
isqrt(i64) -> i64
digit_sum(i64) -> i64
binomial(i64, i64) -> i64
bit_and(i64, i64) -> i64
bit_or(i64, i64) -> i64
bit_xor(i64, i64) -> i64
bit_not(i64) -> i64
bit_shl(i64, i64) -> i64
bit_shr(i64, i64) -> i64
popcount(i64) -> i64
bit_test(i64, i64) -> bool
smoothstep(f64, f64, f64) -> f64
map_range(f64, f64, f64, f64, f64) -> f64
inv_lerp(f64, f64, f64) -> f64
approach(f64, f64, f64) -> f64
approx_eq(f64, f64, f64) -> bool
round_to(f64, i64) -> f64
mean(list<f64>) -> f64
median(list<f64>) -> f64
variance(list<f64>) -> f64
stddev(list<f64>) -> f64
percentile(list<f64>, f64) -> f64
noise_seed(i64)
noise1(f64) -> f64
noise2(f64, f64) -> f64
noise3(f64, f64, f64) -> f64
perlin(f64, f64) -> f64
fbm2(f64, f64, i64, f64, f64) -> f64
fbm3(f64, f64, f64, i64, f64, f64) -> f64
ridged2(f64, f64, i64, f64, f64) -> f64
turbulence2(f64, f64, i64) -> f64
value_noise(f64, f64) -> f64
simplex(f64, f64) -> f64
cellular(f64, f64) -> f64
hash2(i64, i64) -> f64
hash3(i64, i64, i64) -> f64
product(list<f64>) -> f64
cumsum(list<f64>) -> list<f64>
diff(list<f64>) -> list<f64>
dot(list<f64>, list<f64>) -> f64
norm(list<f64>) -> f64
normalize(list<f64>) -> list<f64>
linspace(f64, f64, i64) -> list<f64>
arange(f64, f64, f64) -> list<f64>
histogram(list<f64>, i64) -> list<i64>
covariance(list<f64>, list<f64>) -> f64
correlation(list<f64>, list<f64>) -> f64
linreg_slope(list<f64>, list<f64>) -> f64
linreg_intercept(list<f64>, list<f64>) -> f64
moving_average(list<f64>, i64) -> list<f64>
interp(f64, list<f64>, list<f64>) -> f64
poly_eval(list<f64>, f64) -> f64
range_of(list<f64>) -> f64
zscore(f64, list<f64>) -> f64
argmax(list<f64>) -> i64
argmin(list<f64>) -> i64
polygon_area(list<f64>, list<f64>) -> f64
mode_of(list<i64>) -> i64
gcd_list(list<i64>) -> i64
lcm_list(list<i64>) -> i64
prime_factors(i64) -> list<i64>
divisors(i64) -> list<i64>
primes_upto(i64) -> list<i64>
digits(i64) -> list<i64>
from_digits(list<i64>) -> i64
integrate(fn(f64) -> f64, f64, f64, i64) -> f64
derivative(fn(f64) -> f64, f64) -> f64
find_root(fn(f64) -> f64, f64, f64) -> f64
minimize(fn(f64) -> f64, f64, f64) -> f64
sum_f(fn(f64) -> f64, i64, i64) -> f64
exp2(f64) -> f64
expm1(f64) -> f64
log1p(f64) -> f64
erf(f64) -> f64
erfc(f64) -> f64
gamma(f64) -> f64
lgamma(f64) -> f64
hypot3(f64, f64, f64) -> f64
copysign(f64, f64) -> f64
remainder(f64, f64) -> f64
fmin3(f64, f64, f64) -> f64
fmax3(f64, f64, f64) -> f64
min3(i64, i64, i64) -> i64
max3(i64, i64, i64) -> i64
sq(f64) -> f64
sq_i(i64) -> i64
inv_sqrt(f64) -> f64
sec(f64) -> f64
csc(f64) -> f64
cot(f64) -> f64
asinh(f64) -> f64
acosh(f64) -> f64
atanh(f64) -> f64
sind(f64) -> f64
cosd(f64) -> f64
tand(f64) -> f64
atan2d(f64, f64) -> f64
ceil_div(i64, i64) -> i64
floor_div(i64, i64) -> i64
mod_pos(i64, i64) -> i64
mod_posf(f64, f64) -> f64
abs_diff(i64, i64) -> i64
clamp01(f64) -> f64
saturate(f64) -> f64
step(f64, f64) -> f64
smootherstep(f64, f64, f64) -> f64
wrap(f64, f64, f64) -> f64
wrap_i(i64, i64, i64) -> i64
ping_pong(f64, f64) -> f64
lerp_clamped(f64, f64, f64) -> f64
lerp_angle(f64, f64, f64) -> f64
angle_diff(f64, f64) -> f64
normalize_angle(f64) -> f64
move_towards(f64, f64, f64) -> f64
damp(f64, f64, f64, f64) -> f64
exp_decay(f64, f64, f64, f64) -> f64
sign_nz(f64) -> f64
round_half_even(f64) -> f64
snap(f64, f64) -> f64
floor_to(f64, i64) -> f64
ceil_to(f64, i64) -> f64
ease_in_quad(f64) -> f64
ease_out_quad(f64) -> f64
ease_in_out_quad(f64) -> f64
ease_in_cubic(f64) -> f64
ease_out_cubic(f64) -> f64
ease_in_out_cubic(f64) -> f64
ease_in_quart(f64) -> f64
ease_out_quart(f64) -> f64
ease_in_out_quart(f64) -> f64
ease_in_quint(f64) -> f64
ease_out_quint(f64) -> f64
ease_in_sine(f64) -> f64
ease_out_sine(f64) -> f64
ease_in_out_sine(f64) -> f64
ease_in_expo(f64) -> f64
ease_out_expo(f64) -> f64
ease_in_out_expo(f64) -> f64
ease_in_circ(f64) -> f64
ease_out_circ(f64) -> f64
ease_in_back(f64) -> f64
ease_out_back(f64) -> f64
ease_in_out_back(f64) -> f64
ease_in_elastic(f64) -> f64
ease_out_elastic(f64) -> f64
ease_out_bounce(f64) -> f64
ease_in_bounce(f64) -> f64
ease_in_out_bounce(f64) -> f64
bezier2(f64, f64, f64, f64) -> f64
bezier3(f64, f64, f64, f64, f64) -> f64
catmull_rom(f64, f64, f64, f64, f64) -> f64
hermite(f64, f64, f64, f64, f64) -> f64
dist2(f64, f64, f64, f64) -> f64
dist3(f64, f64, f64, f64, f64, f64) -> f64
dot2(f64, f64, f64, f64) -> f64
dot3(f64, f64, f64, f64, f64, f64) -> f64
cross2(f64, f64, f64, f64) -> f64
len2(f64, f64) -> f64
len3(f64, f64, f64) -> f64
angle_of(f64, f64) -> f64
polar_x(f64, f64) -> f64
polar_y(f64, f64) -> f64
rotate_x(f64, f64, f64) -> f64
rotate_y(f64, f64, f64) -> f64
point_in_rect(f64, f64, f64, f64, f64, f64) -> bool
point_in_circle(f64, f64, f64, f64, f64) -> bool
rect_overlap(f64, f64, f64, f64, f64, f64, f64, f64) -> bool
circle_overlap(f64, f64, f64, f64, f64, f64) -> bool
circle_rect_overlap(f64, f64, f64, f64, f64, f64, f64) -> bool
dist_point_line(f64, f64, f64, f64, f64, f64) -> f64
triangle_area(f64, f64, f64) -> f64
circle_area(f64) -> f64
circle_perimeter(f64) -> f64
sphere_volume(f64) -> f64
sphere_area(f64) -> f64
cylinder_volume(f64, f64) -> f64
cone_volume(f64, f64) -> f64
ilog2(i64) -> i64
ilog10(i64) -> i64
clz(i64) -> i64
ctz(i64) -> i64
rotl(i64, i64) -> i64
rotr(i64, i64) -> i64
bit_set(i64, i64) -> i64
bit_clear(i64, i64) -> i64
bit_toggle(i64, i64) -> i64
bit_get(i64, i64) -> i64
is_pow2(i64) -> bool
next_pow2(i64) -> i64
prev_pow2(i64) -> i64
byte_swap(i64) -> i64
reverse_bits(i64) -> i64
gray_code(i64) -> i64
from_gray(i64) -> i64
icbrt(i64) -> i64
is_square(i64) -> bool
digit_count(i64) -> i64
reverse_digits(i64) -> i64
is_palindrome_num(i64) -> bool
digit_at(i64, i64) -> i64
triangular(i64) -> i64
catalan(i64) -> i64
lucas(i64) -> i64
perm(i64, i64) -> i64
collatz_steps(i64) -> i64
totient(i64) -> i64
mul_mod(i64, i64, i64) -> i64
mod_inverse(i64, i64) -> i64
is_perfect(i64) -> bool
prime_count(i64) -> i64
nth_prime(i64) -> i64
c_to_f(f64) -> f64
f_to_c(f64) -> f64
c_to_k(f64) -> f64
km_to_mi(f64) -> f64
mi_to_km(f64) -> f64
kg_to_lb(f64) -> f64
lb_to_kg(f64) -> f64
kmh_to_ms(f64) -> f64
ms_to_kmh(f64) -> f64
percent(f64, f64) -> f64
percent_change(f64, f64) -> f64
compound(f64, f64, f64, f64) -> f64
```

Константы: `tau`, `phi`, `sqrt2`, `infinity`

## text  (129 функций)

```
char_count(str) -> i64
substr(str, i64, i64) -> str
str_reverse(str) -> str
str_repeat(str, i64) -> str
pad_left(str, i64, str) -> str
pad_right(str, i64, str) -> str
center(str, i64, str) -> str
count_sub(str, str) -> i64
capitalize(str) -> str
title_case(str) -> str
swap_case(str) -> str
trim_left(str) -> str
trim_right(str) -> str
strip_chars(str, str) -> str
lines(str) -> list<str>
words(str) -> list<str>
chars(str) -> list<str>
is_digit(char) -> bool
is_alpha(char) -> bool
is_alnum(char) -> bool
is_space(char) -> bool
is_upper(char) -> bool
is_lower(char) -> bool
is_punct(char) -> bool
upper_char(char) -> char
lower_char(char) -> char
all_digits(str) -> bool
is_palindrome(str) -> bool
format_float(f64, i64) -> str
thousands(i64) -> str
levenshtein(str, str) -> i64
slugify(str) -> str
hex_encode(str) -> str
hex_decode(str) -> str
base64_encode(str) -> str
base64_decode(str) -> str
url_encode(str) -> str
url_decode(str) -> str
hash_text(str) -> i64
sha256(str) -> str
caesar(str, i64) -> str
roman(i64) -> str
wrap_text(str, i64) -> str
truncate(str, i64, str) -> str
re_match(str, str) -> bool
re_find(str, str) -> str
re_find_all(str, str) -> list<str>
re_replace(str, str, str) -> str
re_split(str, str) -> list<str>
find_from(str, str, i64) -> i64
rfind(str, str) -> i64
find_any(str, str) -> i64
count_char(str, char) -> i64
left(str, i64) -> str
right(str, i64) -> str
mid(str, i64, i64) -> str
char_at(str, i64) -> str
before(str, str) -> str
after(str, str) -> str
before_last(str, str) -> str
after_last(str, str) -> str
between(str, str, str) -> str
replace_first(str, str, str) -> str
replace_last(str, str, str) -> str
remove_prefix(str, str) -> str
remove_suffix(str, str) -> str
ensure_prefix(str, str) -> str
ensure_suffix(str, str) -> str
trim_chars(str, str) -> str
starts_any(str, list<str>) -> bool
ends_any(str, list<str>) -> bool
contains_any(str, list<str>) -> bool
contains_all(str, list<str>) -> bool
common_prefix(str, str) -> str
common_suffix(str, str) -> str
longest_common_prefix(list<str>) -> str
is_blank(str) -> bool
is_hex(str) -> bool
is_ident(str) -> bool
is_ascii(str) -> bool
is_upper_str(str) -> bool
is_lower_str(str) -> bool
is_anagram(str, str) -> bool
is_email(str) -> bool
is_url(str) -> bool
is_numeric_str(str) -> bool
camel_case(str) -> str
pascal_case(str) -> str
snake_case(str) -> str
kebab_case(str) -> str
const_case(str) -> str
sentence_case(str) -> str
acronym(str) -> str
reverse_words(str) -> str
word_count(str) -> i64
sort_chars(str) -> str
dedupe_chars(str) -> str
replace_char(str, char, char) -> str
remove_chars(str, str) -> str
keep_chars(str, str) -> str
zfill(str, i64) -> str
int_width(i64, i64) -> str
ordinal(i64) -> str
plural(i64, str) -> str
human_size(i64) -> str
format_money(f64, str) -> str
format_percent(f64, i64) -> str
format_sci(f64, i64) -> str
format_fixed(f64, i64, i64) -> str
bar(f64, f64, i64) -> str
progress_bar(f64, i64) -> str
sparkline(list<f64>) -> str
indent(str, i64) -> str
dedent(str) -> str
template_fill(str, list<str>, list<str>) -> str
escape(str) -> str
unescape(str) -> str
html_escape(str) -> str
html_unescape(str) -> str
crc32(str) -> i64
fnv1a(str) -> i64
rot13(str) -> str
to_binary_str(str) -> str
morse(str) -> str
hamming(str, str) -> i64
similarity(str, str) -> f64
soundex(str) -> str
utf8_length(str) -> i64
repeat_join(str, i64, str) -> str
```

## file  (51 функций)

```
copy_file(str, str)
move_file(str, str)
is_dir(str) -> bool
is_file(str) -> bool
mkdirs(str)
rmtree(str)
basename(str) -> str
dirname(str) -> str
extension(str) -> str
stem(str) -> str
join_path(str, str) -> str
absolute_path(str) -> str
write_lines(str, list<str>)
list_recursive(str) -> list<str>
list_sorted(str) -> list<str>
glob(str) -> list<str>
temp_dir() -> str
home_dir() -> str
temp_name(str) -> str
mtime(str) -> i64
line_count(str) -> i64
read_bytes(str) -> list<i64>
write_bytes(str, list<i64>)
read_or(str, str) -> str
write_atomic(str, str)
touch(str)
head(str, i64) -> list<str>
tail(str, i64) -> list<str>
is_symlink(str) -> bool
is_readable(str) -> bool
is_writable(str) -> bool
is_executable(str) -> bool
make_executable(str)
file_mode(str) -> i64
set_file_mode(str, i64)
change_ext(str, str) -> str
normalize_path(str) -> str
relative_path(str, str) -> str
is_absolute(str) -> bool
same_file(str, str) -> bool
file_age(str) -> f64
dir_size(str) -> i64
count_files(str) -> i64
disk_free(str) -> i64
disk_total(str) -> i64
chdir_to(str) -> bool
list_dirs(str) -> list<str>
list_files(str) -> list<str>
find_files(str, str) -> list<str>
file_hash(str) -> i64
replace_in_file(str, str, str) -> i64
```

## time  (47 функций)

```
year() -> i64
month() -> i64
day() -> i64
hour() -> i64
minute() -> i64
second() -> i64
weekday() -> i64
yearday() -> i64
weekday_name(i64) -> str
month_name(i64) -> str
strftime(i64, str) -> str
now_fmt(str) -> str
make_time(i64, i64, i64, i64, i64, i64) -> i64
is_leap(i64) -> bool
days_in_month(i64, i64) -> i64
duration_str(i64) -> str
clock_ms() -> f64
unix_s() -> i64
unix_ms() -> i64
time_ns() -> i64
time_us() -> i64
clock_s() -> f64
sleep_s(f64)
sleep_us(i64)
stopwatch_start()
stopwatch_ms() -> f64
days_from_civil(i64, i64, i64) -> i64
date_to_ms(i64, i64, i64) -> i64
year_of(i64) -> i64
month_of(i64) -> i64
day_of(i64) -> i64
weekday_of(i64, i64, i64) -> i64
add_days(i64, i64) -> i64
add_hours(i64, i64) -> i64
add_minutes(i64, i64) -> i64
add_months(i64, i64) -> i64
diff_days(i64, i64) -> i64
diff_seconds(i64, i64) -> f64
is_weekend(i64) -> bool
week_of_year(i64, i64, i64) -> i64
quarter_of(i64) -> i64
iso8601(i64) -> str
parse_date(str) -> i64
human_duration(i64) -> str
clock_str(f64) -> str
utc_offset_minutes() -> i64
time_ago(i64) -> str
```

## random  (9 функций)

```
random_seed(i64)
random_bool() -> bool
chance(f64) -> bool
random_normal(f64, f64) -> f64
random_str(i64) -> str
random_color() -> i64
uuid() -> str
random_word() -> str
dice(i64) -> i64
```

## system  (42 функций)

```
pid() -> i64
hostname() -> str
username() -> str
home() -> str
set_env(str, str)
has_env(str) -> bool
capture(str) -> str
which(str) -> bool
spawn_process(str)
open_url(str)
notify(str, str)
arch() -> str
memory_mb() -> i64
is_root() -> bool
clipboard_get() -> str
clipboard_set(str)
env_or(str, str) -> str
env_all() -> list<str>
unset_env(str)
env_int(str, i64) -> i64
env_bool(str) -> bool
os_name() -> str
os_release() -> str
machine() -> str
is_mac() -> bool
is_linux() -> bool
cpu_threads() -> i64
parent_pid() -> i64
user_id() -> i64
cpu_time_ms() -> f64
peak_memory_mb() -> f64
run_capture(str) -> str
run_lines(str) -> list<str>
run_ok(str) -> bool
kill_pid(i64) -> bool
is_running(i64) -> bool
beep()
bell()
tty_width() -> i64
is_stdin_tty() -> bool
is_stdout_tty() -> bool
exit_with(i64, str)
```

## json  (17 функций)

```
json_valid(str) -> bool
json_has(str, str) -> bool
json_get(str, str) -> str
json_get_raw(str, str) -> str
json_get_int(str, str, i64) -> i64
json_get_float(str, str, f64) -> f64
json_get_bool(str, str, bool) -> bool
json_type(str, str) -> str
json_len(str, str) -> i64
json_keys(str, str) -> list<str>
json_set(str, str, str) -> str
json_remove(str, str) -> str
json_push(str, str, str) -> str
json_pretty(str) -> str
json_minify(str) -> str
json_quote(str) -> str
json_from_list(list<str>) -> str
```

## network  (13 функций)

```
http_get(str) -> str
http_post(str, str, str) -> str
http_status(str) -> i64
download(str, str) -> bool
host_ip(str) -> str
local_ip() -> str
tcp_connect(str, i64) -> i64
tcp_listen(i64) -> i64
tcp_accept(i64) -> i64
tcp_send(i64, str) -> i64
tcp_recv(i64, i64) -> str
tcp_recv_line(i64) -> str
tcp_close(i64)
```

## thread  (15 функций)

```
spawn(fn()) -> i64
spawn(fn(i64), i64) -> i64
join(i64)
join_all()
thread_id() -> i64
yield_now()
mutex_new() -> i64
lock(i64)
unlock(i64)
try_lock(i64) -> bool
counter_new(i64) -> i64
counter_add(i64, i64) -> i64
counter_get(i64) -> i64
counter_set(i64, i64)
parallel_for(i64, fn(i64), i64)
```

## array  (64 функций)

```
poly contains
poly index_of
poly count_of
poly first
poly last
poly slice
poly take
poly drop
poly concat
poly copy
poly fill
poly swap
poly rotate
poly unique
poly sorted
poly reversed
poly sum
poly average
poly min_of
poly max_of
poly apply
poly filter
poly reduce
poly any
poly all
poly count_if
poly find_if
poly for_each
poly sort_by
range(i64, i64) -> list<i64>
range(i64, i64, i64) -> list<i64>
join_ints(list<i64>, str) -> str
join_floats(list<f64>, str) -> str
split_ints(str, str) -> list<i64>
split_floats(str, str) -> list<f64>
ints_of(list<str>) -> list<i64>
floats_of(list<str>) -> list<f64>
strs_of(list<i64>) -> list<str>
repeat_ints(i64, i64) -> list<i64>
repeat_floats(f64, i64) -> list<f64>
repeat_strs(str, i64) -> list<str>
sorted_desc(list<i64>) -> list<i64>
sorted_desc_f(list<f64>) -> list<f64>
sorted_strs(list<str>) -> list<str>
sorted_strs_nocase(list<str>) -> list<str>
unique_strs(list<str>) -> list<str>
shuffled(list<i64>) -> list<i64>
shuffled_strs(list<str>) -> list<str>
sample_ints(list<i64>, i64) -> list<i64>
pick_str(list<str>) -> str
pick_int(list<i64>) -> i64
pick_float(list<f64>) -> f64
chunk_ints(list<i64>, i64) -> list<i64>
index_of_str(list<str>, str) -> i64
count_str(list<str>, str) -> i64
longest_str(list<str>) -> str
shortest_str(list<str>) -> str
join_lines(list<str>) -> str
prefix_sums(list<i64>) -> list<i64>
range_f(f64, f64, f64) -> list<f64>
is_sorted_ints(list<i64>) -> bool
is_sorted_floats(list<f64>) -> bool
binary_search_ints(list<i64>, i64) -> i64
lower_bound_ints(list<i64>, i64) -> i64
```

## collections  (19 функций)

```
poly map
poly set
poly stack
poly queue
poly deque
poly put
poly get
poly get_or
poly has
poly add
poly erase
poly keys
poly values
poly set_union
poly set_intersect
poly set_diff
poly clear
poly copy
poly length
```

## 3d  (216 функций)

```
scene(i64, i64) -> i64
scene_destroy(i64)
scene_size(i64, i64, i64)
scene_background(i64, i64)
scene_sky(i64, i64, i64)
scene_ambient(i64, i64)
scene_quality(i64, i64)
scene_fog(i64, i64, f64, f64)
scene_fog_off(i64)
scene_culling(i64, bool)
scene_gravity(i64, f64, f64, f64)
scene_floor(i64, f64, bool)
scene_speed(i64, f64)
scene_pause(i64, bool)
scene_time(i64) -> f64
scene_step(i64, f64)
scene_on_collide(i64, fn(i64, i64))
scene_attach(i64, i64)
scene_detach(i64)
camera(i64, f64, f64, f64, f64, f64, f64)
camera_fov(i64, f64)
camera_clip(i64, f64, f64)
camera_orthographic(i64, bool, f64)
camera_orbit(i64, f64, f64, f64, f64, f64, f64)
camera_move(i64, f64, f64, f64)
camera_x(i64) -> f64
camera_y(i64) -> f64
camera_z(i64) -> f64
camera_fps(i64, f64, f64, f64, f64, f64)
camera_look(i64, f64, f64)
camera_walk(i64, f64, f64, f64)
camera_yaw(i64) -> f64
camera_pitch(i64) -> f64
camera_follow(i64, i64, f64, f64, f64, f64)
camera_follow_off(i64)
light_direction(i64, f64, f64, f64, i64, f64)
light_point(i64, f64, f64, f64, i64, f64) -> i64
light_move(i64, f64, f64, f64)
light_color(i64, i64, f64)
light_remove(i64)
lights_clear(i64)
texture_load(str) -> i64
texture_new(i64, i64, i64) -> i64
texture_checker(i64, i64, i64, i64) -> i64
texture_set_pixel(i64, i64, i64, i64)
texture_get_pixel(i64, i64, i64) -> i64
texture_width(i64) -> i64
texture_height(i64) -> i64
texture_smooth(i64, bool)
texture_destroy(i64)
cube(i64, f64) -> i64
box(i64, f64, f64, f64) -> i64
sphere(i64, f64, i64) -> i64
plane(i64, f64, f64) -> i64
quad(i64, f64, f64) -> i64
sprite(i64, i64, f64, f64) -> i64
cylinder(i64, f64, f64, i64) -> i64
cone(i64, f64, f64, i64) -> i64
torus(i64, f64, f64, i64) -> i64
pyramid(i64, f64, f64) -> i64
load_obj(i64, str) -> i64
mesh_new(i64) -> i64
mesh_vertex(i64, f64, f64, f64) -> i64
mesh_uv(i64, i64, f64, f64)
mesh_triangle(i64, i64, i64, i64)
mesh_finish(i64)
object_destroy(i64)
object_clone(i64) -> i64
objects_clear(i64)
object_count(i64) -> i64
triangle_count(i64) -> i64
objects(i64) -> list<i64>
object_position(i64, f64, f64, f64)
object_rotation(i64, f64, f64, f64)
object_scale(i64, f64, f64, f64)
object_scale_all(i64, f64)
object_move(i64, f64, f64, f64)
object_rotate(i64, f64, f64, f64)
object_forward(i64, f64)
object_look_at(i64, f64, f64, f64)
object_x(i64) -> f64
object_y(i64) -> f64
object_z(i64) -> f64
object_rot_x(i64) -> f64
object_rot_y(i64) -> f64
object_rot_z(i64) -> f64
object_color(i64, i64)
object_checker(i64, i64, i64, f64)
object_texture(i64, i64)
object_texture_repeat(i64, f64, f64)
object_visible(i64, bool)
object_wireframe(i64, bool)
object_flat(i64, bool)
object_unlit(i64, bool)
object_double_sided(i64, bool)
object_shininess(i64, f64, f64)
object_opacity(i64, f64)
object_billboard(i64, bool)
object_shadow(i64, bool)
object_name(i64, str)
object_name_of(i64) -> str
find(i64, str) -> i64
object_parent(i64, i64)
object_velocity(i64, f64, f64, f64)
object_spin(i64, f64, f64, f64)
object_push(i64, f64, f64, f64)
object_vx(i64) -> f64
object_vy(i64) -> f64
object_vz(i64) -> f64
object_dynamic(i64, bool)
object_solid(i64, bool)
object_bounce(i64, f64)
object_friction(i64, f64)
object_on_ground(i64) -> bool
object_move_to(i64, f64, f64, f64, f64, i64)
object_rotate_to(i64, f64, f64, f64, f64, i64)
object_scale_to(i64, f64, f64, f64, f64, i64)
object_moving(i64) -> bool
touching(i64, i64) -> bool
distance(i64, i64) -> f64
object_size_x(i64) -> f64
object_size_y(i64) -> f64
object_size_z(i64) -> f64
raycast(i64, f64, f64, f64, f64, f64, f64, f64) -> i64
line3d(i64, f64, f64, f64, f64, f64, f64, i64)
lines_clear(i64)
axes(i64, f64)
grid(i64, f64, i64, i64)
render(i64)
render_to_canvas(i64, i64)
save_image(i64, str) -> bool
pixel(i64, i64, i64) -> i64
pick(i64, i64, i64) -> i64
scene_width(i64) -> i64
scene_height(i64) -> i64
project_x(i64, f64, f64, f64) -> f64
project_y(i64, f64, f64, f64) -> f64
skybox_cube(i64, i64, i64, i64, i64, i64, i64)
skybox_panorama(i64, i64)
skybox_procedural(i64, i64, i64, i64)
skybox_clouds(i64, f64, f64)
skybox_sun(i64, i64, f64)
skybox_brightness(i64, f64)
skybox_seed(i64, i64)
skybox_off(i64)
scene_sun(i64, f64, f64, i64, f64)
texture_noise(i64, i64, f64, i64, i64, i64, i64) -> i64
texture_gradient(i64, i64, i64, i64) -> i64
texture_from_function(i64, i64, fn(f64, f64) -> i64) -> i64
texture_copy(i64) -> i64
mesh_vertex_count(i64) -> i64
mesh_vertex_color(i64, i64, i64)
mesh_set_vertex(i64, i64, f64, f64, f64)
mesh_vertex_x(i64, i64) -> f64
mesh_vertex_y(i64, i64) -> f64
mesh_vertex_z(i64, i64) -> f64
mesh_update(i64)
terrain(i64, f64, f64, i64, f64, f64, i64, i64) -> i64
terrain_from_list(i64, list<f64>, i64, i64, f64, f64) -> i64
terrain_height(i64, f64, f64) -> f64
terrain_set_height(i64, i64, i64, f64)
terrain_get_height(i64, i64, i64) -> f64
terrain_cols(i64) -> i64
terrain_rows(i64) -> i64
terrain_update(i64)
terrain_palette(i64, i64, i64, i64, i64, i64)
terrain_water_level(i64, f64)
terrain_snow_line(i64, f64)
water(i64, f64, f64, f64, i64, f64) -> i64
object_shader(i64, fn(f64, f64, f64, f64, f64) -> i64)
object_shader_off(i64)
object_emissive(i64, i64, f64)
scene_sky_shader(i64, fn(f64, f64) -> i64)
scene_screen_shader(i64, fn(f64, f64) -> i64)
scene_post_shader(i64, fn(i64, f64, f64, f64) -> i64)
shader_scale(i64, i64)
shaders_off(i64)
shader_time() -> f64
shader_width() -> i64
shader_height() -> i64
shader_eye_x() -> f64
shader_eye_y() -> f64
shader_eye_z() -> f64
shader_ray_x(f64, f64) -> f64
shader_ray_y(f64, f64) -> f64
shader_ray_z(f64, f64) -> f64
shader_color(f64, f64) -> i64
shader_depth(f64, f64) -> f64
post_bloom(i64, f64, f64)
post_vignette(i64, f64)
post_grade(i64, f64, f64, f64)
post_tint(i64, i64, f64)
post_tonemap(i64, f64)
post_pixelate(i64, i64)
post_scanlines(i64, f64)
post_chromatic(i64, f64)
post_blur(i64, i64)
post_grain(i64, f64)
post_outline(i64, i64, f64, i64)
post_godrays(i64, f64, f64)
post_off(i64)
particles_burst(i64, f64, f64, f64, i64, i64, f64, f64, f64)
particles_spray(i64, f64, f64, f64, f64, f64, f64, f64, i64, i64, i64, f64, f64, f64)
emitter(i64, f64, f64, f64, f64, i64, f64, f64, f64) -> i64
emitter_pos(i64, f64, f64, f64)
emitter_attach(i64, i64)
emitter_direction(i64, f64, f64, f64, f64)
emitter_colors(i64, i64, i64)
emitter_rate(i64, f64)
emitter_gravity(i64, f64)
emitter_on(i64, bool)
emitter_destroy(i64)
particles_gravity(i64, f64)
particles_additive(i64, bool)
particles_clear(i64)
particles_count(i64) -> i64
```

## assets  (10 функций)

```
assets_dir(str)
asset(str) -> str
asset_exists(str) -> bool
asset_embedded(str) -> bool
asset_text(str) -> str
asset_size(str) -> i64
asset_bytes(str) -> list<i64>
asset_list() -> list<str>
asset_extract(str, str) -> str
asset_open(str)
```

## audio  (42 функций)

```
audio_available() -> bool
audio_backend() -> str
audio_master_volume(f64)
audio_mute(bool)
audio_stop_all()
sound_load(str) -> i64
sound_destroy(i64)
sound_play(i64) -> i64
sound_play_volume(i64, f64) -> i64
sound_loop(i64) -> i64
sound_stop(i64)
channel_stop(i64)
channel_playing(i64) -> bool
sound_playing(i64) -> bool
sound_volume(i64, f64)
sound_pitch(i64, f64)
sound_length(i64) -> f64
play_file(str)
music_play(str)
music_loop(str)
music_stop()
music_playing() -> bool
music_volume(f64)
sound_synth(i64, f64, f64, f64, f64, f64, f64) -> i64
sound_tone(f64, f64, f64) -> i64
sound_noise(f64, f64) -> i64
sound_melody(list<f64>, f64, i64, f64) -> i64
note_freq(i64) -> f64
sound_save(i64, str)
sfx_coin()
sfx_jump()
sfx_hit()
sfx_explosion()
sfx_powerup()
sfx_laser()
sfx_click()
sfx_win()
sfx_lose()
sfx_blip()
sfx_step()
sfx_splash()
sfx(str) -> i64
```

## color  (39 функций)

```
rgb(i64, i64, i64) -> i64
rgba(i64, i64, i64, i64) -> i64
rgbf(f64, f64, f64) -> i64
hsv(f64, f64, f64) -> i64
hsl(f64, f64, f64) -> i64
color_r(i64) -> i64
color_g(i64) -> i64
color_b(i64) -> i64
color_a(i64) -> i64
with_alpha(i64, i64) -> i64
color_hue(i64) -> f64
color_saturation(i64) -> f64
color_value(i64) -> f64
color_mix(i64, i64, f64) -> i64
lighten(i64, f64) -> i64
darken(i64, f64) -> i64
saturate_color(i64, f64) -> i64
desaturate(i64, f64) -> i64
shift_hue(i64, f64) -> i64
complement(i64) -> i64
invert_color(i64) -> i64
grayscale(i64) -> i64
brightness(i64, f64) -> i64
contrast_color(i64, f64) -> i64
luminance(i64) -> f64
contrast_ratio(i64, i64) -> f64
text_color_for(i64) -> i64
color_distance(i64, i64) -> f64
color_hex(str) -> i64
color_to_hex(i64) -> str
color_name(str) -> i64
rainbow(i64, i64) -> i64
heatmap(f64) -> i64
viridis(f64) -> i64
plasma(f64) -> i64
fire(f64) -> i64
ice(f64) -> i64
sunset(f64) -> i64
terrain_color(f64) -> i64
```

## game2d  (118 функций)

```
game_start(f64, f64)
game_reset()
game_world(f64, f64)
game_world_width() -> f64
game_world_height() -> f64
game_gravity(f64, f64)
game_bounds(bool)
game_pause(bool)
game_paused() -> bool
game_time_scale(f64)
game_time() -> f64
game_background(i64)
game_no_background()
game_debug(bool)
game_seed(i64)
game_step(f64)
game_draw()
cam_pos(f64, f64)
cam_x() -> f64
cam_y() -> f64
cam_zoom(f64)
cam_get_zoom() -> f64
cam_follow(i64, f64)
cam_stop_follow()
cam_clamp(bool)
cam_shake(f64, f64)
screen_to_world_x(f64) -> f64
screen_to_world_y(f64) -> f64
world_to_screen_x(f64) -> f64
world_to_screen_y(f64) -> f64
sprite_box(f64, f64, f64, f64, i64) -> i64
sprite_circle(f64, f64, f64, i64) -> i64
sprite_image(str, f64, f64, f64, f64) -> i64
sprite_destroy(i64)
sprite_alive(i64) -> bool
sprites_clear()
sprite_count() -> i64
sprite_clone(i64) -> i64
sprite_lifetime(i64, f64)
sprite_x(i64) -> f64
sprite_y(i64) -> f64
sprite_width(i64) -> f64
sprite_height(i64) -> f64
sprite_vx(i64) -> f64
sprite_vy(i64) -> f64
sprite_speed(i64) -> f64
sprite_angle(i64) -> f64
sprite_set_pos(i64, f64, f64)
sprite_set_x(i64, f64)
sprite_set_y(i64, f64)
sprite_set_size(i64, f64, f64)
sprite_set_vel(i64, f64, f64)
sprite_set_vx(i64, f64)
sprite_set_vy(i64, f64)
sprite_set_angle(i64, f64)
sprite_set_spin(i64, f64)
sprite_set_color(i64, i64)
sprite_set_outline(i64, i64)
sprite_set_alpha(i64, f64)
sprite_set_layer(i64, i64)
sprite_set_label(i64, str)
sprite_set_tag(i64, str)
sprite_tag(i64) -> str
sprite_show(i64, bool)
sprite_move(i64, f64, f64)
sprite_dynamic(i64, bool)
sprite_static(i64, bool)
sprite_mass(i64, f64)
sprite_bounce(i64, f64)
sprite_friction(i64, f64)
sprite_gravity_scale(i64, f64)
sprite_drag(i64, f64)
sprite_solid(i64, bool)
sprite_sensor(i64, bool)
sprite_impulse(i64, f64, f64)
sprite_force(i64, f64, f64, f64)
sprite_jump(i64, f64) -> bool
sprite_on_ground(i64) -> bool
sprite_on_wall(i64) -> bool
sprite_on_ceiling(i64) -> bool
sprite_sheet(i64, str, i64, i64, i64)
sprite_frame(i64, i64)
sprite_animate(i64, i64, i64, f64)
sprite_distance(i64, i64) -> f64
sprite_overlaps(i64, i64) -> bool
sprite_at(f64, f64) -> i64
sprite_move_towards(i64, f64, f64, f64)
sprite_look_at(i64, f64, f64)
sprite_touching_any(i64) -> i64
sprite_touching(i64, i64) -> bool
sprite_touching_tag(i64, str) -> i64
collision_count() -> i64
collision_a(i64) -> i64
collision_b(i64) -> i64
collision_nx(i64) -> f64
collision_ny(i64) -> f64
tilemap(i64, i64, f64)
tile_set(i64, i64, i64)
tile_get(i64, i64) -> i64
tile_color(i64, i64)
tile_solid(i64, bool)
tile_fill(i64, i64, i64, i64, i64)
tile_at_world(f64, f64) -> i64
tilemap_cols() -> i64
tilemap_rows() -> i64
tile_size() -> f64
tilemap_load(str, f64)
tilemap_marks(str, str, f64) -> list<f64>
ray_cast(f64, f64, f64, f64) -> i64
ray_x() -> f64
ray_y() -> f64
line_of_sight(f64, f64, f64, f64) -> bool
particles_burst(f64, f64, i64, i64, f64, f64, f64)
particles_spray(f64, f64, i64, i64, f64, f64, f64, f64, f64)
particles_gravity(f64)
particles_clear()
particles_count() -> i64
game_random(f64, f64) -> f64
```

## gui  (279 функций, 41 констант)

```
window(str, i64, i64) -> i64
window_title(str)
window_size(i64, i64)
window_width() -> i64
window_height() -> i64
window_resizable(bool)
window_move(i64, i64)
window_fullscreen(bool)
gui_run()
gui_quit()
gui_step() -> bool
gui_available() -> bool
gui_headless(bool)
screenshot(str) -> bool
frame_count() -> i64
delta_time() -> f64
fps() -> f64
gui_time() -> f64
redraw()
theme(str)
theme_name() -> str
theme_color(str, i64)
theme_number(str, f64)
theme_font(str, f64)
background(i64, i64)
background_pattern(str)
background_image(str)
color(i64, i64, i64) -> i64
rgba(i64, i64, i64, i64) -> i64
hsl(f64, f64, f64) -> i64
color_hex(str) -> i64
color_mix(i64, i64, f64) -> i64
lighten(i64, f64) -> i64
darken(i64, f64) -> i64
with_alpha(i64, f64) -> i64
color_r(i64) -> i64
color_g(i64) -> i64
color_b(i64) -> i64
label(str, i64, i64) -> i64
heading(str, i64, i64) -> i64
button(str, i64, i64, i64, i64) -> i64
checkbox(str, i64, i64) -> i64
radio(str, str, i64, i64) -> i64
toggle(str, i64, i64) -> i64
slider(i64, i64, i64, f64, f64, f64) -> i64
progress(i64, i64, i64, i64) -> i64
textbox(i64, i64, i64, i64, str) -> i64
password(i64, i64, i64, i64, str) -> i64
textarea(i64, i64, i64, i64) -> i64
dropdown(i64, i64, i64, i64, list<str>) -> i64
listbox(i64, i64, i64, i64, list<str>) -> i64
image(str, i64, i64, i64, i64) -> i64
link(str, str, i64, i64) -> i64
panel(i64, i64, i64, i64) -> i64
separator(i64, i64, i64) -> i64
canvas(i64, i64, i64, i64) -> i64
number_input(i64, i64, i64, f64, f64, f64) -> i64
tabs(i64, i64, i64, i64, list<str>) -> i64
tab_panel(i64, i64) -> i64
set_text(i64, str)
get_text(i64) -> str
set_value(i64, f64)
get_value(i64) -> f64
set_range(i64, f64, f64, f64)
set_checked(i64, bool)
is_checked(i64) -> bool
set_selected(i64, i64)
get_selected(i64) -> i64
selected_text(i64) -> str
set_items(i64, list<str>)
add_item(i64, str)
remove_item(i64, i64)
clear_items(i64)
item_count(i64) -> i64
item_text(i64, i64) -> str
set_pos(i64, i64, i64)
set_size(i64, i64, i64)
set_bounds(i64, i64, i64, i64, i64)
get_x(i64) -> i64
get_y(i64) -> i64
get_width(i64) -> i64
get_height(i64) -> i64
set_visible(i64, bool)
is_visible(i64) -> bool
set_enabled(i64, bool)
is_enabled(i64) -> bool
set_tooltip(i64, str)
set_placeholder(i64, str)
set_readonly(i64, bool)
set_max_length(i64, i64)
set_parent(i64, i64)
destroy(i64)
destroy_children(i64)
raise_widget(i64)
lower_widget(i64)
focus_widget(i64)
has_focus(i64) -> bool
set_name(i64, str)
find_widget(str) -> i64
child_count(i64) -> i64
child_at(i64, i64) -> i64
parent_of(i64) -> i64
widget_kind(i64) -> str
set_bg(i64, i64)
set_bg2(i64, i64)
set_gradient(i64, i64, i64, bool)
set_fg(i64, i64)
set_accent(i64, i64)
set_border(i64, i64, f64)
set_radius(i64, f64)
set_shadow(i64, f64, f64, f64, i64)
no_shadow(i64)
set_gloss(i64, f64)
set_opacity(i64, f64)
set_font_size(i64, f64)
set_bold(i64, bool)
set_italic(i64, bool)
set_font(i64, str)
set_align(i64, str)
set_valign(i64, str)
set_padding(i64, f64)
set_wrap(i64, bool)
set_underline(i64, bool)
set_hover_color(i64, i64)
set_press_color(i64, i64)
set_image(i64, str)
set_image_fit(i64, str)
set_round_image(i64, bool, f64)
set_style(i64, str, f64)
set_style_color(i64, str, i64)
style_preset(i64, str)
set_layout(i64, str, f64, f64)
set_grid_columns(i64, i64)
set_layout_align(i64, str)
set_layout_stretch(i64, bool)
set_anchor(i64, str)
set_scrollable(i64, bool)
set_clip(i64, bool)
center_widget(i64)
center_x(i64)
center_y(i64)
fill_parent(i64, i64)
set_scroll(i64, f64)
on_event(i64, str, fn(i64))
on_click(i64, fn(i64))
on_change(i64, fn(i64))
on_hover(i64, fn(i64))
on_leave(i64, fn(i64))
on_press(i64, fn(i64))
on_release(i64, fn(i64))
on_double_click(i64, fn(i64))
on_right_click(i64, fn(i64))
on_enter(i64, fn(i64))
on_focus(i64, fn(i64))
on_blur(i64, fn(i64))
on_wheel(i64, fn(i64))
on_drag(i64, fn(i64))
on_move(i64, fn(i64))
on_draw(i64, fn(i64))
on_key(fn(i64))
on_key_up(fn(i64))
on_char(fn(i64))
on_frame(fn(f64))
on_resize(fn(i64))
on_close(fn(i64))
on_scroll(fn(i64))
after(i64, fn()) -> i64
every(i64, fn()) -> i64
cancel_timer(i64)
animate_then(i64, str, f64, i64, str, fn())
animate(i64, str, f64, i64, str)
fade_in(i64, i64)
fade_out(i64, i64)
slide_to(i64, i64, i64, i64)
stop_animations(i64)
screen(str)
use_screen(str)
show_screen(str)
current_screen() -> str
go_back()
on_screen_show(str, fn())
screen_exists(str) -> bool
remove_screen(str)
button_goto(i64, str)
button_back(i64)
button_quit(i64)
button_url(i64, str)
launch(str)
button_launch(i64, str)
mouse_x() -> i64
mouse_y() -> i64
mouse_down() -> bool
mouse_right_down() -> bool
key_down(i64) -> bool
shift_down() -> bool
ctrl_down() -> bool
last_key() -> i64
last_char() -> i64
wheel_delta() -> f64
local_mouse_x(i64) -> f64
local_mouse_y(i64) -> f64
is_hovered(i64) -> bool
inject_move(i64, i64)
inject_click(i64, i64)
inject_down(i64, i64)
inject_up(i64, i64)
inject_wheel(f64)
inject_key(i64)
inject_text(str)
message_box(str, str)
confirm(str, str) -> bool
prompt_box(str, str, str) -> str
choice_box(str, str, list<str>) -> i64
toast(str, i64)
canvas_use(i64)
fill_color(i64)
stroke_color(i64)
line_width(f64)
canvas_font(f64, str, bool)
clear_canvas(i64)
erase_canvas()
rect(f64, f64, f64, f64)
fill_rect(f64, f64, f64, f64)
round_rect(f64, f64, f64, f64, f64)
fill_round_rect(f64, f64, f64, f64, f64)
circle(f64, f64, f64)
fill_circle(f64, f64, f64)
ellipse(f64, f64, f64, f64)
fill_ellipse(f64, f64, f64, f64)
line(f64, f64, f64, f64)
triangle(f64, f64, f64, f64, f64, f64)
fill_triangle(f64, f64, f64, f64, f64, f64)
polyline(list<f64>)
polygon(list<f64>)
fill_polygon(list<f64>)
arc(f64, f64, f64, f64, f64)
fill_pie(f64, f64, f64, f64, f64)
bezier(f64, f64, f64, f64, f64, f64, f64, f64)
pixel(f64, f64, i64)
gradient_rect(f64, f64, f64, f64, i64, i64, bool)
radial_gradient(f64, f64, f64, i64, i64)
draw_text(str, f64, f64)
draw_text_centered(str, f64, f64)
text_width(str) -> f64
draw_image(str, f64, f64, f64, f64)
save_state()
restore_state()
translate(f64, f64)
rotate(f64)
scale(f64, f64)
canvas_alpha(f64)
canvas_save(str) -> bool
canvas_width() -> i64
canvas_height() -> i64
get_pixel(i64, i64) -> i64
set_draggable(i64, bool, bool)
on_drop(i64, fn(i64))
on_mouse_down(fn(i64))
on_mouse_up(fn(i64))
on_mouse_move(fn(i64))
on_mouse_wheel(fn(i64))
mouse_dx() -> f64
mouse_dy() -> f64
mouse_lock(bool)
mouse_locked() -> bool
set_cursor(str)
clipboard_set(str)
clipboard_get() -> str
image_width(str) -> i64
image_height(str) -> i64
draw_image_part(str, f64, f64, f64, f64, f64, f64, f64, f64)
draw_image_ex(str, f64, f64, f64, f64, f64, f64)
clip_rect(f64, f64, f64, f64)
clip_reset()
line_dash(f64, f64)
line_cap(str)
line_join(str)
canvas_blend(str)
draw_text_rotated(str, f64, f64, f64)
```

Константы: `WHITE`, `BLACK`, `RED`, `GREEN`, `BLUE`, `YELLOW`, `ORANGE`, `PURPLE`, `PINK`, `CYAN`, `GRAY`, `LIGHT_GRAY`, `DARK_GRAY`, `BROWN`, `TEAL`, `NAVY`, `LIME`, `GOLD`, `TRANSPARENT`, `KEY_UP`, `KEY_DOWN`, `KEY_RIGHT`, `KEY_LEFT`, `KEY_HOME`, `KEY_END`, `KEY_DELETE`, `KEY_PAGEUP`, `KEY_PAGEDOWN`, `KEY_ENTER`, `KEY_ESC`, `KEY_TAB`, `KEY_BACKSPACE`, `KEY_SPACE`, `KEY_F1`, `KEY_F2`, `KEY_F3`, `KEY_F4`, `KEY_F5`, `KEY_CTRL`, `KEY_SHIFT`, `KEY_ALT`

## keyboards  (25 функций, 48 констант)

```
keys_mode(str)
keys_start()
keys_stop()
keys_hold_ms(i64)
keys_background(bool)
key_down(i64) -> bool
key_pressed(i64) -> bool
key_released(i64) -> bool
any_key_down() -> bool
key_last() -> i64
keys_down() -> list<i64>
key_clear()
axis(i64, i64) -> i64
axis_x() -> i64
axis_y() -> i64
key_next() -> i64
key_wait_ms(i64) -> i64
key_wait() -> i64
key_on(i64, fn())
key_on_release(i64, fn())
key_on_any(fn(i64))
key_off_all()
keys_poll()
key(str) -> i64
key_name(i64) -> str
```

Константы: `KEY_A`, `KEY_B`, `KEY_C`, `KEY_D`, `KEY_E`, `KEY_F`, `KEY_G`, `KEY_H`, `KEY_I`, `KEY_J`, `KEY_K`, `KEY_L`, `KEY_M`, `KEY_N`, `KEY_O`, `KEY_P`, `KEY_Q`, `KEY_R`, `KEY_S`, `KEY_T`, `KEY_U`, `KEY_V`, `KEY_W`, `KEY_X`, `KEY_Y`, `KEY_Z`, `KEY_0`, `KEY_1`, `KEY_2`, `KEY_3`, `KEY_4`, `KEY_5`, `KEY_6`, `KEY_7`, `KEY_8`, `KEY_9`, `KEY_UP`, `KEY_DOWN`, `KEY_RIGHT`, `KEY_LEFT`, `KEY_ENTER`, `KEY_ESC`, `KEY_TAB`, `KEY_SPACE`, `KEY_BACKSPACE`, `KEY_SHIFT`, `KEY_CTRL`, `KEY_ALT`
