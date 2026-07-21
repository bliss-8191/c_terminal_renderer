# C Terminal Renderer

Uses built-in library calls, terminal control sequences, and unicode block characters to draw colorful graphics.

Characters used for display:
`▀`, `▄`, `█`, ` `(space).
The program sets the background and foreground colors as little as possible within the chosen limitation to always write to the whole screen, do no cursor jumps, and not use special save/restore control sequences.

This was developed on Linux using [foot](https://codeberg.org/dnkl/foot) terminal. It may work on macOS.

![GIF of colorful pixelated sphere](./terminal_graphic.gif)

### Modifying

The `fragment` function outputs a color for each pixel (half character). `FragmentInput` gives you pixel positions and dimension info.

```C
typedef struct {
    int32_t ix;
    int32_t iy;
    int32_t width;
    int32_t height;
    float char_aspect;
} FragmentInput;

...

//////////////////////
/// USER RENDERING ///
//////////////////////

static Color4 fragment(FragmentInput in) {
    /* USER CODE HERE */
    return (Color4) { .r=0.0, .g=0.0, .b=0.0, .a=0.0 };
}
```

The following code can be placed at the top of `fragment` to give normalized aspect corrected pixel coordinates in the variables `x` and `y`.
It is normalized with respect to the y dimension (`y` ranges from -1 to 1).

```C
float raw_x = (float)(2 * in.ix) / (float)(in.width-1) - 1.0f;
float raw_y = (float)(2 * in.iy) / (float)(in.height-1) - 1.0f;
float x = raw_x * in.char_aspect * (float)in.width / (float)in.height;
float y = -raw_y;
```

### AI Usage Disclaimer

Much of the library usage for terminal control and flow control is based on information from or discovered with aid from large language models.<br>
Some of the less common control sequences like `[?2026h` and `[?2026l` (and most or all other sequences that contain `?`) were also found through LLM usage. <br>
Some bug finding may have been done with an LLM (I can't remember).

