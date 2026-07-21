
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <stdatomic.h>
#include <math.h>

#include <time.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <termios.h>
#include <fcntl.h>

////////////////////
/// CONTROL FLOW ///
////////////////////

static volatile sig_atomic_t caught_signal = 0;
static void sig_callback(sig_atomic_t sig) {
    caught_signal = sig;
}

//////////////////////
/// TIME AND SLEEP ///
//////////////////////

static uint64_t get_nanos() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return 1000000000ULL * ts.tv_sec + ts.tv_nsec;
}
static void sleep_nanos(uint64_t ns) {
    struct timespec ts;
    ts.tv_sec = ns / 1000000000;
    ts.tv_nsec = ns % 1000000000;
    nanosleep(&ts, NULL);
}

////////////////////////
/// MATH AND STRUCTS ///
////////////////////////

typedef struct {
    union {
        struct {
            int32_t x;
            int32_t y;
        };
        struct {
            int32_t width;
            int32_t height;
        };
    };
} IVec2;
typedef IVec2 IExtent2;
typedef struct {
    union {
        float data[4];
        struct {
            float x;
            float y;
            float z;
            float w;
        };
        struct {
            float r;
            float g;
            float b;
            float a;
        };
    };
} FVec4;
typedef FVec4 Color4;

typedef struct {
    union {
        uint8_t data[3];
        struct {
            uint8_t r;
            uint8_t g;
            uint8_t b;
        };
    };
} Color;
static bool ceq(Color a, Color b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

////////////////////////////////
/// TERMINAL QUERY & CONTROL ///
////////////////////////////////

// Used for terminal dimension and character size
typedef struct {
    IExtent2 extent;
    float char_aspect_ratio;
} TermDimensionInfo;

static TermDimensionInfo get_term_dimension_info() {
    struct winsize w;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &w) == -1) {
        fputs("Failed to get terminal dimensions\n", stderr);
        exit(-1);
    }
    float ratio;
    if (w.ws_xpixel > 0 && w.ws_ypixel > 0) {
        ratio = (float)(w.ws_xpixel * w.ws_row) / (float)(w.ws_ypixel * w.ws_col);
    } else {
        ratio = 0.5f;
    }
    return (TermDimensionInfo) {
        .extent = (IExtent2) {
            .width=w.ws_col,
            .height=w.ws_row,
        },
        .char_aspect_ratio = ratio,
    };
}
static struct termios saved_termios; // save settings before app changes them
static void set_termios() {
    struct termios new_termios;
    tcgetattr(STDIN_FILENO, &saved_termios);
    new_termios = saved_termios;
    new_termios.c_lflag &= ~ICANON;
    new_termios.c_lflag &= ~ECHO;
    new_termios.c_cc[VMIN] = 0;
    new_termios.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &new_termios);
}
static void restore_termios() {
    tcsetattr(STDIN_FILENO, TCSANOW, &saved_termios);
}


//////////
/// IO ///
//////////

static char getkey() {
    char c;
    if (read(STDIN_FILENO, &c, 1) == 1) {
        return c;
    } else {
        return '\0';
    }
}
typedef enum {
    EVENT_NONE,
    EVENT_KEY_PRESSED,
} EventType;
typedef struct {
    EventType type;
    union {
        char key;
    };
} Event;
Event poll_event() {
    char key = getkey();
    if (key != '\0') {
        return (Event) {
            .type = EVENT_KEY_PRESSED,
            .key = key,
        };
    }
    return (Event) {
        .type = EVENT_NONE,
    };
}

static void flush() {
    fflush(stdout);
}

/////////////////////////
/// CONTROL SEQUENCES ///
/////////////////////////

static void put_esc() {
    putchar(0x1b);
}

static void clear() {
    put_esc();
    fputs("[2J", stdout);
}
static void enable_alternative_buffer() {
    put_esc();
    fputs("[?1049h", stdout);
}
static void disable_alternative_buffer() {
    put_esc();
    fputs("[?1049l", stdout);
}
static void enable_linewrap() {
    put_esc();
    fputs("[?7h", stdout);
}
static void disable_linewrap() {
    put_esc();
    fputs("[?7l", stdout);
}
static void show_cursor() {
    put_esc();
    fputs("[?25h", stdout);
}
static void hide_cursor() {
    put_esc();
    fputs("[?25l", stdout);
}
static void reset_cursor() {
    put_esc();
    fputs("[H", stdout);
}
static void start_synchronized_output() {
    put_esc();
    fputs("[?2026h", stdout);
}
static void finish_synchronized_output() {
    put_esc();
    fputs("[?2026l", stdout);
}

static void put_decimal3(uint8_t n) {
    uint8_t chars[3] = {'\0', '\0', '\0'};
    for (int i = 0; i < 3; ++i) { // iterate least to most significant digit
        chars[i] = 0x30 + n % 10;
        n /= 10;
        if (!n) break;
    }
    for (int i = 2; i >= 0; --i) { // iterate most to least significant digit
        if (chars[i] != '\0') {
            putchar(chars[i]);
        }
    }
}
static void set_rgb(Color color, bool foreground) {
    put_esc();
    putchar('[');
    if (foreground) {
        putchar('3');
    } else {
        putchar('4');
    }
    putchar('8');
    putchar(';');
    putchar('2');
    for (int i = 0; i < 3; ++i) {
        putchar(';');
        put_decimal3(color.data[i]);
    }
    putchar('m');
}

/////////////////
/// MAIN INIT ///
/////////////////

static void end();
static void begin() {
    signal(SIGINT, sig_callback);
    signal(SIGTERM, sig_callback);
    signal(SIGSEGV, sig_callback);
    setvbuf(stdin, NULL, _IONBF, 0);
    atexit(end);
    set_termios();
    flush();
    hide_cursor();
    disable_linewrap();
    enable_alternative_buffer();
    reset_cursor();
    flush();
}
static void end() {
    restore_termios();
    disable_alternative_buffer();
    enable_linewrap();
    show_cursor();
    flush();
    if (caught_signal) {
        signal(caught_signal, SIG_DFL);
        raise(caught_signal);
    }
}

///////////////
/// DISPLAY ///
///////////////

typedef enum {
    DISPLAY_CHAR_TYPE_NONE = 1, // no foreground ' ' (space)
    DISPLAY_CHAR_TYPE_FULL = 2, // full foreground '█'
    DISPLAY_CHAR_TYPE_UPPER_HALF = 4, // upper half foreground `▀`
    DISPLAY_CHAR_TYPE_LOWER_HALF = 8, // lower half foreground `▄`
} DisplayCharType;
static void put_block_char(DisplayCharType ty) {
    if (ty == DISPLAY_CHAR_TYPE_NONE) {
        putchar(' ');
    } else {
        putchar(0xe2);
        putchar(0x96);
        switch (ty) {
            case DISPLAY_CHAR_TYPE_FULL: putchar(0x88); break;
            case DISPLAY_CHAR_TYPE_UPPER_HALF: putchar(0x80); break;
            case DISPLAY_CHAR_TYPE_LOWER_HALF: putchar(0x84); break;
        }
    }
}

typedef struct {
    bool known; // whether the previous state is known
    Color foreground;
    Color background;
} PixelDisplayState;
/// Display two pixels in one character of space on the screen
/// This will re-use colors already set in the `display_state` parameter.
/// This will update `display_state` parameter according to new terminal state.
static void display_pixel_pair(Color upper, Color lower, PixelDisplayState *display_state) {
    // initial state - don't know the state of terminal colors
    if (!display_state->known) {
        display_state->foreground = upper;
        display_state->background = lower;
        set_rgb(display_state->foreground, true);
        set_rgb(display_state->background, false);
        put_block_char(DISPLAY_CHAR_TYPE_UPPER_HALF);
        return;
    }

    if (ceq(upper, lower)) { // upper/lower color match => can use full or empty
        if (ceq(upper, display_state->background)) { // background matches
            put_block_char(DISPLAY_CHAR_TYPE_NONE);
        } else if (ceq(upper, display_state->foreground)) { // foreground matches
            put_block_char(DISPLAY_CHAR_TYPE_FULL);
        } else { // neither matches
            set_rgb(upper, false);
            display_state->background = upper;
            put_block_char(DISPLAY_CHAR_TYPE_NONE); // prefer spaces
        }
    } else { // upper/lower color mismatch => must use half
        bool upper_fg = ceq(upper, display_state->foreground);
        bool upper_bg = ceq(upper, display_state->background);
        bool lower_fg = ceq(lower, display_state->foreground);
        bool lower_bg = ceq(lower, display_state->background);
        if (upper_fg && lower_bg) { // both match
            put_block_char(DISPLAY_CHAR_TYPE_UPPER_HALF);
        } else if (upper_bg && lower_fg) { // both match
            put_block_char(DISPLAY_CHAR_TYPE_LOWER_HALF);
        } else if (upper_fg) { // one matches
            set_rgb(lower, false);
            display_state->background = lower;
            put_block_char(DISPLAY_CHAR_TYPE_UPPER_HALF);
        } else if (upper_bg) { // one matches
            set_rgb(lower, true);
            display_state->foreground = lower;
            put_block_char(DISPLAY_CHAR_TYPE_LOWER_HALF);
        } else if (lower_fg) { // one matches
            set_rgb(upper, false);
            display_state->background = upper;
            put_block_char(DISPLAY_CHAR_TYPE_LOWER_HALF);
        } else if (lower_fg) { // one matches
            set_rgb(upper, true);
            display_state->foreground = upper;
            put_block_char(DISPLAY_CHAR_TYPE_UPPER_HALF);
        } else { // nothing matches => need to set foregound and background
            display_state->foreground = upper;
            display_state->background = lower;
            set_rgb(display_state->foreground, true);
            set_rgb(display_state->background, false);
            put_block_char(DISPLAY_CHAR_TYPE_UPPER_HALF);
        }
    }
}

typedef struct {
    Color4 upper;
    Color4 lower;
} PixelPair;

static uint8_t color_float_to_u8(float in) {
    in = in * 256.0f;
    if (in <= 0.0f) {
        return 0;
    } else if (in >= 255.0f) {
        return 255;
    } else {
        return in;
    }
}
static Color color4_to_color(Color4 in) {
    return (Color) {
        .r = color_float_to_u8(in.r),
        .g = color_float_to_u8(in.g),
        .b = color_float_to_u8(in.b),
    };
}

typedef struct {
    IExtent2 extent;
    float char_aspect;
    PixelPair *data;
    char *stdout_buf;
} Framebuffer;
static Framebuffer create_framebuffer(TermDimensionInfo dimension_info) {
    Framebuffer fb;
    fb.extent = dimension_info.extent;
    fb.char_aspect = dimension_info.char_aspect_ratio;
    fb.data = malloc(fb.extent.width * fb.extent.height * sizeof(PixelPair));
    if (fb.data == NULL) {
        fputs("Failed to allocate memory for framebuffer\n", stderr);
        exit(-1);
    }
    const size_t MAX_PIXEL_PAIR_BYTES = 41;
    size_t stdout_buf_size = 0;
    stdout_buf_size += fb.extent.width * fb.extent.height * MAX_PIXEL_PAIR_BYTES;
    stdout_buf_size += fb.extent.height;
    stdout_buf_size += 4096;
    fb.stdout_buf = malloc(stdout_buf_size);
    if (fb.stdout_buf == NULL) {
        setvbuf(stdout, NULL, _IOFBF, BUFSIZ);
    } else {
        setvbuf(stdout, fb.stdout_buf, _IOFBF, stdout_buf_size);
    }
    return fb;
}
static void destroy_framebuffer(Framebuffer fb) {
    if (fb.stdout_buf != NULL) {
        setvbuf(stdout, NULL, _IOFBF, BUFSIZ);
        free(fb.stdout_buf);
    }
    free(fb.data);
}
static PixelDisplayState pixel_display_state = {0};
static void display_framebuffer(Framebuffer fb) {
    start_synchronized_output();
    reset_cursor();
    for (PixelPair *row = fb.data; row < fb.data + fb.extent.width*fb.extent.height; row += fb.extent.width) {
        for (PixelPair *px = row; px < row + fb.extent.width; ++px) {
            display_pixel_pair(color4_to_color(px->upper), color4_to_color(px->lower), &pixel_display_state);
        }
        if (row < fb.data + fb.extent.width*(fb.extent.height-1)) { // newline on all but last row
            putchar('\n');
        }
    }
    finish_synchronized_output();
    flush(); // flush after finish_synchronized_output becuase it is buffered too
}

/////////////////
/// RENDERING ///
/////////////////

typedef struct {
    int32_t ix;
    int32_t iy;
    int32_t width;
    int32_t height;
    float char_aspect;
} FragmentInput;
static void draw_framebuffer(Color4 (*fragment)(FragmentInput), Framebuffer fb) {
    int32_t iy = 0;
    for (PixelPair *row = fb.data; row < fb.data + fb.extent.width*fb.extent.height; row += fb.extent.width) {
        int32_t ix = 0;
        for (PixelPair *px = row; px < row + fb.extent.width; ++px) {
            FragmentInput in = {
                .ix = ix,
                .iy = 2 * iy,
                .width = fb.extent.width,
                .height = fb.extent.height * 2,
                .char_aspect = 2.0 * fb.char_aspect,
            };
            px->upper = fragment(in);
            in.iy += 1;
            px->lower = fragment(in);
            ++ix;
        }
        ++iy;
    }
}

//////////////////////
/// USER RENDERING ///
//////////////////////

float t = 0.0f;
float input_t = 1.0f;
static Color4 fragment(FragmentInput in) {
    float raw_x = (float)(2 * in.ix) / (float)(in.width-1) - 1.0f;
    float raw_y = (float)(2 * in.iy) / (float)(in.height-1) - 1.0f;
    float x = raw_x * in.char_aspect * (float)in.width / (float)in.height;
    float y = -raw_y;
    float st = ((1.1 + sinf(0.5*t))/2.1) * input_t;
    float dx = sinf(2.23 * 0.5*t);
    float dy = 0.2 * sinf(3.13*0.5*t);
    if ((x-dx)*(x-dx) + (y-dy)*(y-dy) < st*st) {
        return (Color4) { .r=x, .g=y, .b=1.0, .a=1.0 };
    } else {
        return (Color4) { .r=0.0, .g=0.0, .b=0.0, .a=0.0 };
    }
}

////////////
/// MAIN ///
////////////

static TermDimensionInfo term_dimensions;
static bool userexit = false; // clean exit

const uint64_t FRAMERATE_TARGET = 60;
uint64_t time_start;
uint64_t time_current;

int main(int argc, char **argv) {
    begin();
    term_dimensions = get_term_dimension_info();
    Framebuffer fb = create_framebuffer(term_dimensions);
    time_current = get_nanos();
    while (!caught_signal && !userexit) {
        {
            TermDimensionInfo new_dimensions = get_term_dimension_info();
            if (new_dimensions.extent.width != term_dimensions.extent.width ||
                    new_dimensions.extent.height != term_dimensions.extent.height ||
                    new_dimensions.char_aspect_ratio != term_dimensions.char_aspect_ratio) {
                term_dimensions = new_dimensions;
                destroy_framebuffer(fb);
                fb = create_framebuffer(term_dimensions);
            }
        }
        draw_framebuffer(fragment, fb);
        display_framebuffer(fb);
        if (caught_signal) break;
        time_start = time_current;
        time_current = get_nanos();
        int64_t to_sleep = 1000000000/(int64_t)FRAMERATE_TARGET - (int64_t)(time_current - time_start);
        if (to_sleep > 0) {
            sleep_nanos(to_sleep);
        }
        double dt = (double)(time_current - time_start) / 1.0e9;
        float t_prev = t;
        t += (float)dt;
        Event e;
        while ((e = poll_event()).type != 0) {
            switch (e.type) {
                case EVENT_NONE: break;
                case EVENT_KEY_PRESSED: {
                    switch (e.key) {
                        case 'q': userexit = true; break;
                        case 'w': input_t *= 1.1f; break;
                        case 's': input_t /= 1.1f; break;
                        default: break;
                    }
                    break;
                }
                default: break;
            }
        }
    }
    return 0;
}

