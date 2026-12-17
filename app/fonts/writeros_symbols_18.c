/*******************************************************************************
 * Size: 18 px
 * Bpp: 2
 * Opts: --no-compress --no-prefilter --no-kerning --bpp 2 --size 18 --font DejaVuSans.ttf --range 0xa7,0xb7,0x2013,0x2014,0x2018,0x2019,0x201c,0x201d,0x2026,0x25cf --format lvgl --lv-include lvgl/lvgl.h --output writeros_symbols_18.c
 ******************************************************************************/

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
#include "lvgl.h"
#else
#include "lvgl/lvgl.h"
#endif

#ifndef WRITEROS_SYMBOLS_18
#define WRITEROS_SYMBOLS_18 1
#endif

#if WRITEROS_SYMBOLS_18

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+00A7 "§" */
    0x7, 0xf8, 0x7, 0x96, 0x2, 0xc0, 0x0, 0x78,
    0x0, 0xf, 0xc0, 0xb, 0x7e, 0x3, 0x42, 0xe0,
    0xd0, 0x2c, 0x2d, 0x7, 0x2, 0xf7, 0x80, 0xf,
    0xc0, 0x0, 0xb4, 0x0, 0xe, 0x5, 0xb, 0x41,
    0xff, 0x80, 0x0, 0x0,

    /* U+00B7 "·" */
    0x0, 0xf3, 0xc0,

    /* U+2013 "–" */
    0x0, 0x0, 0xf, 0xff, 0xc0, 0x0, 0x0,

    /* U+2014 "—" */
    0x0, 0x0, 0x0, 0x0, 0x3, 0xff, 0xff, 0xff,
    0xfc, 0x0, 0x0, 0x0, 0x0, 0x0,

    /* U+2018 "‘" */
    0x1c, 0x38, 0x74, 0x74, 0x10,

    /* U+2019 "’" */
    0x2c, 0x3c, 0x38, 0x70, 0x0,

    /* U+201C "“" */
    0x1c, 0x28, 0xe0, 0xd7, 0x4b, 0x1d, 0x3c, 0x10,
    0x10,

    /* U+201D "”" */
    0x3c, 0x38, 0xf0, 0xe3, 0x87, 0x1c, 0x28, 0x0,
    0x0,

    /* U+2026 "…" */
    0x0, 0x0, 0x0, 0xf, 0x0, 0xf0, 0xf, 0xf0,
    0xf, 0x0, 0xf0,

    /* U+25CF "●" */
    0x0, 0x6, 0x90, 0x0, 0x2, 0xff, 0xf8, 0x0,
    0x3f, 0xff, 0xf8, 0x3, 0xff, 0xff, 0xf8, 0x1f,
    0xff, 0xff, 0xf0, 0xff, 0xff, 0xff, 0xd3, 0xff,
    0xff, 0xff, 0x8f, 0xff, 0xff, 0xfe, 0x3f, 0xff,
    0xff, 0xf8, 0xbf, 0xff, 0xff, 0xd0, 0xff, 0xff,
    0xff, 0x1, 0xff, 0xff, 0xf0, 0x2, 0xff, 0xff,
    0x40, 0x0, 0xbf, 0xe0, 0x0, 0x0, 0x0, 0x0,
    0x0
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 144, .box_w = 9, .box_h = 16, .ofs_x = 0, .ofs_y = -3},
    {.bitmap_index = 36, .adv_w = 92, .box_w = 3, .box_h = 3, .ofs_x = 1, .ofs_y = 5},
    {.bitmap_index = 39, .adv_w = 144, .box_w = 9, .box_h = 3, .ofs_x = 0, .ofs_y = 3},
    {.bitmap_index = 46, .adv_w = 288, .box_w = 18, .box_h = 3, .ofs_x = 0, .ofs_y = 3},
    {.bitmap_index = 60, .adv_w = 92, .box_w = 4, .box_h = 5, .ofs_x = 1, .ofs_y = 8},
    {.bitmap_index = 65, .adv_w = 92, .box_w = 4, .box_h = 5, .ofs_x = 1, .ofs_y = 8},
    {.bitmap_index = 70, .adv_w = 149, .box_w = 7, .box_h = 5, .ofs_x = 1, .ofs_y = 8},
    {.bitmap_index = 79, .adv_w = 149, .box_w = 7, .box_h = 5, .ofs_x = 1, .ofs_y = 8},
    {.bitmap_index = 88, .adv_w = 288, .box_w = 14, .box_h = 3, .ofs_x = 2, .ofs_y = 0},
    {.bitmap_index = 99, .adv_w = 251, .box_w = 15, .box_h = 15, .ofs_x = 0, .ofs_y = -3}
};

/*---------------------
 *  CHARACTER MAPPING
 *--------------------*/

static const uint16_t unicode_list_0[] = {
    0x0, 0x10, 0x1f6c, 0x1f6d, 0x1f71, 0x1f72, 0x1f75, 0x1f76,
    0x1f7f, 0x2528
};

/*Collect the unicode lists and glyph_id offsets*/
static const lv_font_fmt_txt_cmap_t cmaps[] =
{
    {
        .range_start = 167, .range_length = 9513, .glyph_id_start = 1,
        .unicode_list = unicode_list_0, .glyph_id_ofs_list = NULL, .list_length = 10, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY
    }
};



/*--------------------
 *  ALL CUSTOM DATA
 *--------------------*/

#if LVGL_VERSION_MAJOR == 8
/*Store all the custom data of the font*/
static  lv_font_fmt_txt_glyph_cache_t cache;
#endif

#if LVGL_VERSION_MAJOR >= 8
static const lv_font_fmt_txt_dsc_t font_dsc = {
#else
static lv_font_fmt_txt_dsc_t font_dsc = {
#endif
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = 1,
    .bpp = 2,
    .kern_classes = 0,
    .bitmap_format = 0,
#if LVGL_VERSION_MAJOR == 8
    .cache = &cache
#endif
};



/*-----------------
 *  PUBLIC FONT
 *----------------*/

/*Initialize a public general font descriptor*/
#if LVGL_VERSION_MAJOR >= 8
const lv_font_t writeros_symbols_18 = {
#else
lv_font_t writeros_symbols_18 = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 16,          /*The maximum line height required by the font*/
    .base_line = 3,             /*Baseline measured from the bottom of the line*/
#if !(LVGL_VERSION_MAJOR == 6 && LVGL_VERSION_MINOR == 0)
    .subpx = LV_FONT_SUBPX_NONE,
#endif
#if LV_VERSION_CHECK(7, 4, 0) || LVGL_VERSION_MAJOR >= 8
    .underline_position = -1,
    .underline_thickness = 1,
#endif
    .dsc = &font_dsc,          /*The custom font data. Will be accessed by `get_glyph_bitmap/dsc` */
#if LV_VERSION_CHECK(8, 2, 0) || LVGL_VERSION_MAJOR >= 9
    .fallback = NULL,
#endif
    .user_data = NULL,
};



#endif /*#if WRITEROS_SYMBOLS_18*/
