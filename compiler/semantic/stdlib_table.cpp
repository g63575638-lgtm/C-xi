#include "compiler/semantic/stdlib.h"
#include <utility>
#include <vector>

namespace cxi {

const std::map<std::string, std::string>& stdlibTable() {
    static std::map<std::string, std::string> table = {
        {"core", R"(
eprint(str) = cxi_eprint
eprintln(str) = cxi_eprintln
flush() = cxi_flush
read_all() -> str = cxi_read_all
to_int(str) -> i64 = cxi_to_int
to_float(str) -> f64 = cxi_to_float
to_bool(str) -> bool = cxi_to_bool
to_int_or(str, i64) -> i64 = cxi_to_int_or
to_float_or(str, f64) -> f64 = cxi_to_float_or
is_int(str) -> bool = cxi_is_int
is_number(str) -> bool = cxi_is_float
parse_int(str, i64) -> i64 = cxi_parse_int
to_hex(i64) -> str = cxi_to_hex
to_bin(i64) -> str = cxi_to_bin
to_oct(i64) -> str = cxi_to_oct
to_base(i64, i64) -> str = cxi_to_base
code_of(char) -> i64 = cxi_code_of
char_of(i64) -> char = cxi_char_of
from_code(i64) -> str = cxi_from_code
abort() = cxi_abort
cxi_version() -> str = cxi_version
bench(fn()) -> f64 = cxi_bench
ask_yes(str) -> bool = cxi_input_yes
ask_int(str) -> i64 = cxi_input_int
ask_float(str) -> f64 = cxi_input_float
)"},
        {"term", R"(
red(str) -> str = cxi_term_red
green(str) -> str = cxi_term_green
yellow(str) -> str = cxi_term_yellow
blue(str) -> str = cxi_term_blue
magenta(str) -> str = cxi_term_magenta
cyan(str) -> str = cxi_term_cyan
white(str) -> str = cxi_term_white
gray(str) -> str = cxi_term_gray
bold(str) -> str = cxi_term_bold
dim(str) -> str = cxi_term_dim
italic(str) -> str = cxi_term_italic
underline(str) -> str = cxi_term_underline
blink(str) -> str = cxi_term_blink
invert(str) -> str = cxi_term_invert
strike(str) -> str = cxi_term_strike
rgb(str, i64, i64, i64) -> str = cxi_term_rgb
bg_rgb(str, i64, i64, i64) -> str = cxi_term_bg_rgb
style(str, str) -> str = cxi_term_style
strip_ansi(str) -> str = cxi_term_strip
visible_length(str) -> i64 = cxi_term_visible_length
cursor_to(i64, i64) = cxi_term_cursor_to
cursor_up(i64) = cxi_term_cursor_up
cursor_down(i64) = cxi_term_cursor_down
cursor_right(i64) = cxi_term_cursor_right
cursor_left(i64) = cxi_term_cursor_left
hide_cursor() = cxi_term_cursor_hide
show_cursor() = cxi_term_cursor_show
save_cursor() = cxi_term_cursor_save
restore_cursor() = cxi_term_cursor_restore
clear_line() = cxi_term_clear_line
clear_screen() = cxi_term_clear_screen
clear_below() = cxi_term_clear_below
alt_screen(bool) = cxi_term_alt_screen
set_title(str) = cxi_term_set_title
beep() = cxi_term_beep
term_reset() = cxi_term_reset
term_width() -> i64 = cxi_term_width
term_height() -> i64 = cxi_term_height
is_tty() -> bool = cxi_term_is_tty
raw_mode(bool) = cxi_term_raw_mode
getch() -> i64 = cxi_term_getch
getch_timeout(i64) -> i64 = cxi_term_getch_timeout
kbhit() -> bool = cxi_term_kbhit
key_name(i64) -> str = cxi_term_key_name
read_password(str) -> str = cxi_term_read_password
progress_bar(f64, i64) -> str = cxi_term_progress_bar
spinner(i64) -> str = cxi_term_spinner
hr(i64, str) -> str = cxi_term_hr
box(str, str) -> str = cxi_term_box
table(list<list<str>>) -> str = cxi_term_table
center_text(str, i64) -> str = cxi_term_center_text
typewriter(str, i64) = cxi_term_typewriter
rainbow(str) -> str = cxi_term_rainbow
banner(str) -> str = cxi_term_banner
menu(str, list<str>) -> i64 = cxi_term_menu
const KEY_UP: i64 = 1001
const KEY_DOWN: i64 = 1002
const KEY_RIGHT: i64 = 1003
const KEY_LEFT: i64 = 1004
const KEY_HOME: i64 = 1005
const KEY_END: i64 = 1006
const KEY_DELETE: i64 = 1007
const KEY_PAGEUP: i64 = 1008
const KEY_PAGEDOWN: i64 = 1009
const KEY_ENTER: i64 = 10
const KEY_ESC: i64 = 27
const KEY_TAB: i64 = 9
const KEY_BACKSPACE: i64 = 127
)"},
        {"math", R"(
asin(f64) -> f64 = cxi_asin
acos(f64) -> f64 = cxi_acos
atan(f64) -> f64 = cxi_atan
atan2(f64, f64) -> f64 = cxi_atan2
sinh(f64) -> f64 = cxi_sinh
cosh(f64) -> f64 = cxi_cosh
tanh(f64) -> f64 = cxi_tanh
cbrt(f64) -> f64 = cxi_cbrt
trunc(f64) -> f64 = cxi_trunc
fract(f64) -> f64 = cxi_fract
ln(f64) -> f64 = cxi_ln
log(f64, f64) -> f64 = cxi_log_base
radians(f64) -> f64 = cxi_radians
degrees(f64) -> f64 = cxi_degrees
gcd(i64, i64) -> i64 = cxi_gcd
lcm(i64, i64) -> i64 = cxi_lcm
factorial(i64) -> i64 = cxi_factorial
fib(i64) -> i64 = cxi_fib
is_prime(i64) -> bool = cxi_is_prime
next_prime(i64) -> i64 = cxi_next_prime
powi(i64, i64) -> i64 = cxi_powi
powmod(i64, i64, i64) -> i64 = cxi_powmod
isqrt(i64) -> i64 = cxi_isqrt
digit_sum(i64) -> i64 = cxi_digit_sum
binomial(i64, i64) -> i64 = cxi_binomial
bit_and(i64, i64) -> i64 = cxi_bit_and
bit_or(i64, i64) -> i64 = cxi_bit_or
bit_xor(i64, i64) -> i64 = cxi_bit_xor
bit_not(i64) -> i64 = cxi_bit_not
bit_shl(i64, i64) -> i64 = cxi_bit_shl
bit_shr(i64, i64) -> i64 = cxi_bit_shr
popcount(i64) -> i64 = cxi_popcount
bit_test(i64, i64) -> bool = cxi_bit_test
smoothstep(f64, f64, f64) -> f64 = cxi_smoothstep
map_range(f64, f64, f64, f64, f64) -> f64 = cxi_map_range
inv_lerp(f64, f64, f64) -> f64 = cxi_inv_lerp
approach(f64, f64, f64) -> f64 = cxi_approach
approx_eq(f64, f64, f64) -> bool = cxi_approx_eq
round_to(f64, i64) -> f64 = cxi_round_to
mean(list<f64>) -> f64 = cxi_stat_mean
median(list<f64>) -> f64 = cxi_stat_median
variance(list<f64>) -> f64 = cxi_stat_variance
stddev(list<f64>) -> f64 = cxi_stat_stddev
percentile(list<f64>, f64) -> f64 = cxi_stat_percentile
const tau: f64 = 6.283185307179586
const phi: f64 = 1.618033988749895
const sqrt2: f64 = 1.4142135623730951
const infinity: f64 = 1e308
)"},
        {"text", R"(
char_count(str) -> i64 = cxi_text_count_chars
substr(str, i64, i64) -> str = cxi_text_substr
str_reverse(str) -> str = cxi_text_reverse
str_repeat(str, i64) -> str = cxi_text_repeat
pad_left(str, i64, str) -> str = cxi_text_pad_left
pad_right(str, i64, str) -> str = cxi_text_pad_right
center(str, i64, str) -> str = cxi_text_center
count_sub(str, str) -> i64 = cxi_text_count
capitalize(str) -> str = cxi_text_capitalize
title_case(str) -> str = cxi_text_title
swap_case(str) -> str = cxi_text_swapcase
trim_left(str) -> str = cxi_text_trim_left
trim_right(str) -> str = cxi_text_trim_right
strip_chars(str, str) -> str = cxi_text_strip_chars
lines(str) -> list<str> = cxi_text_lines
words(str) -> list<str> = cxi_text_words
chars(str) -> list<str> = cxi_text_chars
is_digit(char) -> bool = cxi_text_is_digit
is_alpha(char) -> bool = cxi_text_is_alpha
is_alnum(char) -> bool = cxi_text_is_alnum
is_space(char) -> bool = cxi_text_is_space
is_upper(char) -> bool = cxi_text_is_upper
is_lower(char) -> bool = cxi_text_is_lower
is_punct(char) -> bool = cxi_text_is_punct
upper_char(char) -> char = cxi_text_upper_char
lower_char(char) -> char = cxi_text_lower_char
all_digits(str) -> bool = cxi_text_all_digits
is_palindrome(str) -> bool = cxi_text_is_palindrome
format_float(f64, i64) -> str = cxi_text_format_f
thousands(i64) -> str = cxi_text_thousands
levenshtein(str, str) -> i64 = cxi_text_levenshtein
slugify(str) -> str = cxi_text_slugify
hex_encode(str) -> str = cxi_text_hex_encode
hex_decode(str) -> str = cxi_text_hex_decode
base64_encode(str) -> str = cxi_text_base64_encode
base64_decode(str) -> str = cxi_text_base64_decode
url_encode(str) -> str = cxi_text_url_encode
url_decode(str) -> str = cxi_text_url_decode
hash_text(str) -> i64 = cxi_text_hash
sha256(str) -> str = cxi_text_sha256
caesar(str, i64) -> str = cxi_text_caesar
roman(i64) -> str = cxi_text_roman
wrap_text(str, i64) -> str = cxi_text_wrap
truncate(str, i64, str) -> str = cxi_text_truncate
re_match(str, str) -> bool = cxi_text_re_match
re_find(str, str) -> str = cxi_text_re_find
re_find_all(str, str) -> list<str> = cxi_text_re_find_all
re_replace(str, str, str) -> str = cxi_text_re_replace
re_split(str, str) -> list<str> = cxi_text_re_split
)"},
        {"file", R"(
copy_file(str, str) = cxi_file_copy
move_file(str, str) = cxi_file_move
is_dir(str) -> bool = cxi_file_is_dir
is_file(str) -> bool = cxi_file_is_file
mkdirs(str) = cxi_file_mkdirs
rmtree(str) = cxi_file_rmtree
basename(str) -> str = cxi_file_basename
dirname(str) -> str = cxi_file_dirname
extension(str) -> str = cxi_file_extension
stem(str) -> str = cxi_file_stem
join_path(str, str) -> str = cxi_file_join
absolute_path(str) -> str = cxi_file_absolute
write_lines(str, list<str>) = cxi_file_write_lines
list_recursive(str) -> list<str> = cxi_file_list_recursive
list_sorted(str) -> list<str> = cxi_file_list_sorted
glob(str) -> list<str> = cxi_file_glob
temp_dir() -> str = cxi_file_temp_dir
home_dir() -> str = cxi_file_home_dir
temp_name(str) -> str = cxi_file_temp_name
mtime(str) -> i64 = cxi_file_mtime
line_count(str) -> i64 = cxi_file_line_count
)"},
        {"time", R"(
year() -> i64 = cxi_time_year
month() -> i64 = cxi_time_month
day() -> i64 = cxi_time_day
hour() -> i64 = cxi_time_hour
minute() -> i64 = cxi_time_minute
second() -> i64 = cxi_time_second
weekday() -> i64 = cxi_time_weekday
yearday() -> i64 = cxi_time_yearday
weekday_name(i64) -> str = cxi_time_weekday_name
month_name(i64) -> str = cxi_time_month_name
strftime(i64, str) -> str = cxi_time_strftime
now_fmt(str) -> str = cxi_time_now_fmt
make_time(i64, i64, i64, i64, i64, i64) -> i64 = cxi_time_make
is_leap(i64) -> bool = cxi_time_is_leap
days_in_month(i64, i64) -> i64 = cxi_time_days_in_month
duration_str(i64) -> str = cxi_time_duration
clock_ms() -> f64 = cxi_time_clock
)"},
        {"random", R"(
random_seed(i64) = cxi_random_seed
random_bool() -> bool = cxi_random_bool
chance(f64) -> bool = cxi_random_chance
random_normal(f64, f64) -> f64 = cxi_random_normal
random_str(i64) -> str = cxi_random_str
random_color() -> i64 = cxi_random_color
uuid() -> str = cxi_random_uuid
random_word() -> str = cxi_random_word
dice(i64) -> i64 = cxi_dice
)"},
        {"system", R"(
pid() -> i64 = cxi_sys_pid
hostname() -> str = cxi_sys_hostname
username() -> str = cxi_sys_username
home() -> str = cxi_sys_home
set_env(str, str) = cxi_sys_set_env
has_env(str) -> bool = cxi_sys_has_env
capture(str) -> str = cxi_sys_capture
which(str) -> bool = cxi_sys_which
spawn_process(str) = cxi_sys_spawn
open_url(str) = cxi_sys_open
notify(str, str) = cxi_sys_notify
arch() -> str = cxi_sys_arch
memory_mb() -> i64 = cxi_sys_memory_mb
is_root() -> bool = cxi_sys_is_root
clipboard_get() -> str = cxi_sys_clipboard_get
clipboard_set(str) = cxi_sys_clipboard_set
)"},
        {"json", R"(
json_valid(str) -> bool = cxi_json_valid
json_has(str, str) -> bool = cxi_json_has
json_get(str, str) -> str = cxi_json_get
json_get_raw(str, str) -> str = cxi_json_get_raw
json_get_int(str, str, i64) -> i64 = cxi_json_get_int
json_get_float(str, str, f64) -> f64 = cxi_json_get_float
json_get_bool(str, str, bool) -> bool = cxi_json_get_bool
json_type(str, str) -> str = cxi_json_type
json_len(str, str) -> i64 = cxi_json_len
json_keys(str, str) -> list<str> = cxi_json_keys
json_set(str, str, str) -> str = cxi_json_set
json_remove(str, str) -> str = cxi_json_remove
json_push(str, str, str) -> str = cxi_json_push
json_pretty(str) -> str = cxi_json_pretty
json_minify(str) -> str = cxi_json_minify
json_quote(str) -> str = cxi_json_quote
json_from_list(list<str>) -> str = cxi_json_from_list
)"},
        {"network", R"(
http_get(str) -> str = cxi_net_http_get
http_post(str, str, str) -> str = cxi_net_http_post
http_status(str) -> i64 = cxi_net_http_status
download(str, str) -> bool = cxi_net_download
host_ip(str) -> str = cxi_net_host_ip
local_ip() -> str = cxi_net_local_ip
tcp_connect(str, i64) -> i64 = cxi_net_tcp_connect
tcp_listen(i64) -> i64 = cxi_net_tcp_listen
tcp_accept(i64) -> i64 = cxi_net_tcp_accept
tcp_send(i64, str) -> i64 = cxi_net_tcp_send
tcp_recv(i64, i64) -> str = cxi_net_tcp_recv
tcp_recv_line(i64) -> str = cxi_net_tcp_recv_line
tcp_close(i64) = cxi_net_tcp_close
)"},
        {"thread", R"(
spawn(fn()) -> i64 = cxi_thread_spawn
spawn(fn(i64), i64) -> i64 = cxi_thread_spawn_arg
join(i64) = cxi_thread_join
join_all() = cxi_thread_join_all
thread_id() -> i64 = cxi_thread_id
yield_now() = cxi_thread_yield
mutex_new() -> i64 = cxi_mutex_new
lock(i64) = cxi_mutex_lock
unlock(i64) = cxi_mutex_unlock
try_lock(i64) -> bool = cxi_mutex_try_lock
counter_new(i64) -> i64 = cxi_counter_new
counter_add(i64, i64) -> i64 = cxi_counter_add
counter_get(i64) -> i64 = cxi_counter_get
counter_set(i64, i64) = cxi_counter_set
parallel_for(i64, fn(i64), i64) = cxi_parallel_for
)"},
#include "compiler/semantic/stdlib_gui.inc"
#include "compiler/semantic/stdlib_keyboards.inc"
#include "compiler/semantic/stdlib_assets.inc"
#if __has_include("compiler/semantic/stdlib_3d.inc")
#include "compiler/semantic/stdlib_3d.inc"
#endif
        {"array", R"(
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
range(i64, i64) -> list<i64> = cxi_range_2
range(i64, i64, i64) -> list<i64> = cxi_range
)"},
        {"collections", R"(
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
)"},
    };
    static bool merged = false;
    if (!merged) {
        merged = true;
        // Extra functions of existing modules and the newer modules (generated by tools/gen_sigs.py).
        static const std::vector<std::pair<std::string, std::string>> extras = {
#if __has_include("compiler/semantic/stdlib_core_more.inc")
#include "compiler/semantic/stdlib_core_more.inc"
#endif
#if __has_include("compiler/semantic/stdlib_math_more.inc")
#include "compiler/semantic/stdlib_math_more.inc"
#endif
#if __has_include("compiler/semantic/stdlib_text_more.inc")
#include "compiler/semantic/stdlib_text_more.inc"
#endif
#if __has_include("compiler/semantic/stdlib_file_more.inc")
#include "compiler/semantic/stdlib_file_more.inc"
#endif
#if __has_include("compiler/semantic/stdlib_time_more.inc")
#include "compiler/semantic/stdlib_time_more.inc"
#endif
#if __has_include("compiler/semantic/stdlib_system_more.inc")
#include "compiler/semantic/stdlib_system_more.inc"
#endif
#if __has_include("compiler/semantic/stdlib_array_more.inc")
#include "compiler/semantic/stdlib_array_more.inc"
#endif
#if __has_include("compiler/semantic/stdlib_assets_core.inc")
#include "compiler/semantic/stdlib_assets_core.inc"
#endif
#if __has_include("compiler/semantic/stdlib_color.inc")
#include "compiler/semantic/stdlib_color.inc"
#endif
#if __has_include("compiler/semantic/stdlib_audio.inc")
#include "compiler/semantic/stdlib_audio.inc"
#endif
#if __has_include("compiler/semantic/stdlib_game2d.inc")
#include "compiler/semantic/stdlib_game2d.inc"
#endif
        };
        for (const auto& e : extras) table[e.first] += e.second;
    }
    return table;
}

} // namespace cxi
