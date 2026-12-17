/*******************************************************************************
 * Size: 14 px
 * Bpp: 2
 * Opts: --no-compress --no-prefilter --no-kerning --bpp 2 --size 14 --font DejaVuSans.ttf --range 0xa7,0xb7,0x2013,0x2014,0x2018,0x2019,0x201c,0x201d,0x2026,0x25cf --format lvgl --lv-include lvgl/lvgl.h --output writeros_symbols_14.c
 ******************************************************************************/

#ifdef LV_LVGL_H_INCLUDE_SIMPLE
#include "lvgl.h"
#else
#include "lvgl/lvgl.h"
#endif

#ifndef WRITEROS_SYMBOLS_14
#define WRITEROS_SYMBOLS_14 1
#endif

#if WRITEROS_SYMBOLS_14

/*-----------------
 *    BITMAPS
 *----------------*/

/*Store the image of the glyphs*/
static LV_ATTRIBUTE_LARGE_CONST const uint8_t glyph_bitmap[] = {
    /* U+00A7 "§" */
    0xf, 0xd0, 0xe0, 0x43, 0x80, 0x7, 0x80, 0x36,
    0xd1, 0xc1, 0xc3, 0x43, 0x43, 0x9c, 0x2, 0xd0,
    0x2, 0xc1, 0xb, 0xb, 0xf0,

    /* U+00B7 "·" */
    0x6b,

    /* U+2013 "–" */
    0x7f, 0xf4,

    /* U+2014 "—" */
    0x7f, 0xff, 0xff, 0xd0,

    /* U+2018 "‘" */
    0x31, 0xce, 0x14,

    /* U+2019 "’" */
    0x31, 0xc9, 0x0,

    /* U+201C "“" */
    0x30, 0xdc, 0xae, 0x35, 0x44,

    /* U+201D "”" */
    0x71, 0xdc, 0xba, 0x35, 0x4,

    /* U+2026 "…" */
    0x70, 0x28, 0xd, 0x70, 0x28, 0xd,

    /* U+25CF "●" */
    0x0, 0xbf, 0x40, 0xb, 0xff, 0xe0, 0x1f, 0xff,
    0xf8, 0x3f, 0xff, 0xfc, 0x3f, 0xff, 0xfd, 0x3f,
    0xff, 0xfd, 0x3f, 0xff, 0xfd, 0x2f, 0xff, 0xfc,
    0xf, 0xff, 0xf4, 0x7, 0xff, 0xd0, 0x0, 0x6a,
    0x0
};


/*---------------------
 *  GLYPH DESCRIPTION
 *--------------------*/

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,
    {.bitmap_index = 0, .adv_w = 112, .box_w = 7, .box_h = 12, .ofs_x = 0, .ofs_y = -2},
    {.bitmap_index = 21, .adv_w = 71, .box_w = 2, .box_h = 2, .ofs_x = 1, .ofs_y = 4},
    {.bitmap_index = 22, .adv_w = 112, .box_w = 7, .box_h = 1, .ofs_x = 0, .ofs_y = 3},
    {.bitmap_index = 24, .adv_w = 224, .box_w = 14, .box_h = 1, .ofs_x = 0, .ofs_y = 3},
    {.bitmap_index = 28, .adv_w = 71, .box_w = 3, .box_h = 4, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 31, .adv_w = 71, .box_w = 3, .box_h = 4, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 34, .adv_w = 116, .box_w = 5, .box_h = 4, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 39, .adv_w = 116, .box_w = 5, .box_h = 4, .ofs_x = 1, .ofs_y = 6},
    {.bitmap_index = 44, .adv_w = 224, .box_w = 12, .box_h = 2, .ofs_x = 1, .ofs_y = 0},
    {.bitmap_index = 50, .adv_w = 195, .box_w = 12, .box_h = 11, .ofs_x = 0, .ofs_y = -2}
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
const lv_font_t writeros_symbols_14 = {
#else
lv_font_t writeros_symbols_14 = {
#endif
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,    /*Function pointer to get glyph's data*/
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,    /*Function pointer to get glyph's bitmap*/
    .line_height = 12,          /*The maximum line height required by the font*/
    .base_line = 2,             /*Baseline measured from the bottom of the line*/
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



#endif /*#if WRITEROS_SYMBOLS_14*/
