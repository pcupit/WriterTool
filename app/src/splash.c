#include "splash.h"
#include "core_internal.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>

#ifndef WRITEROS_FONT_DIR
#define WRITEROS_FONT_DIR "/usr/share/writeros/fonts"
#endif

typedef struct {
    float x, y;
} point;

enum {
    SPINE_STEPS = 90,
    SHOOT_STEPS = 30,
    PRIMARY_SHOOTS = 6,
    MAX_STEMS = 1 + PRIMARY_SHOOTS * 4,
    MAX_LEAVES = 1 + PRIMARY_SHOOTS * 9,
    MAX_FLOWERS = 1 + PRIMARY_SHOOTS * 2,
    PAINT_INTERVAL_MS = 42,
    LAST_BLOOM = 14000,
    GROWTH_TIMELINE = 15000
};

static const float tau = 6.2831853f;

typedef struct {
    point knots[SPINE_STEPS + 1];
    unsigned steps;
    float width;
    uint32_t start, end;
} stem;

typedef struct {
    point base;
    float angle, length, breadth;
    uint32_t start;
    unsigned shade;
} leaf;

typedef struct {
    point base;
    float angle, radius, depth;
    uint32_t start;
    bool red;
} flower;

typedef struct {
    lv_timer_t *timer;
    uint32_t seed, started, duration_ms;
    float width, height, scale;
    stem stems[MAX_STEMS];
    leaf leaves[MAX_LEAVES];
    flower flowers[MAX_FLOWERS];
    size_t stem_count, leaf_count, flower_count;
} vine;

static float between(vine *plant, float low, float high)
{
    plant->seed ^= plant->seed << 13U;
    plant->seed ^= plant->seed >> 17U;
    plant->seed ^= plant->seed << 5U;
    return low + (high - low) * ((float)(plant->seed >> 8U) / 16777216.0f);
}

static point mix(point from, point to, float fraction)
{
    return (point){from.x + (to.x - from.x) * fraction, from.y + (to.y - from.y) * fraction};
}

static point polar(point base, float angle, float length)
{
    return (point){base.x + cosf(angle) * length, base.y + sinf(angle) * length};
}

static float direction(point from, point to)
{
    return atan2f(to.y - from.y, to.x - from.x);
}

static float clamp(float value, float low, float high)
{
    return fminf(fmaxf(value, low), high);
}

static uint32_t reached(const stem *shoot, unsigned knot)
{
    return shoot->start + (shoot->end - shoot->start) * knot / shoot->steps;
}

static point in_frame(const vine *plant, point where)
{
    float margin = 0.055f * plant->scale;
    return (point){clamp(where.x, margin, plant->width - margin),
                   clamp(where.y, margin, plant->height - margin)};
}

static point cubic(point base, point first, point second, point tip, float t)
{
    float inverse = 1.0f - t;
    float b0 = inverse * inverse * inverse;
    float b1 = 3.0f * inverse * inverse * t;
    float b2 = 3.0f * inverse * t * t;
    float b3 = t * t * t;
    return (point){b0 * base.x + b1 * first.x + b2 * second.x + b3 * tip.x,
                   b0 * base.y + b1 * first.y + b2 * second.y + b3 * tip.y};
}

static void add_leaf(vine *plant, const stem *shoot, unsigned knot, float side, float scale)
{
    point base = shoot->knots[knot];
    float angle = direction(shoot->knots[knot - 1U], base) + side * between(plant, 0.67f, 1.55f);
    plant->leaves[plant->leaf_count++] = (leaf){
        .base = base,
        .angle = angle,
        .length = scale * between(plant, 0.77f, 1.24f),
        .breadth = between(plant, 0.23f, 0.41f),
        .start = reached(shoot, knot) + (uint32_t)between(plant, 110.0f, 500.0f),
        .shade = (unsigned)between(plant, 0.0f, 3.0f),
    };
}

static void add_flower(vine *plant, const stem *shoot)
{
    size_t index = plant->flower_count++;
    uint32_t opening = 11500U + (uint32_t)between(plant, 0.0f, 1370.0f);
    plant->flowers[index] = (flower){
        .base = shoot->knots[shoot->steps],
        .angle = between(plant, 0.0f, tau),
        .radius = plant->scale * between(plant, 0.018f, 0.028f),
        .depth = between(plant, 0.64f, 0.95f),
        .start = opening < shoot->end ? shoot->end : opening,
        .red = (index % 2U) == 0U,
    };
}

static stem *fork_stem(vine *plant, const stem *parent, unsigned knot,
                       float side, float length, bool curl)
{
    stem *shoot = &plant->stems[plant->stem_count++];
    point base = parent->knots[knot];
    float tangent = direction(parent->knots[knot - 1U], base);
    float turn = between(plant, 0.78f, 1.55f);
    float heading = tangent + side * turn;
    point first = in_frame(plant, polar(base, heading, 0.70f * length));
    float tip_heading = curl ? heading + side * 1.95f : heading + side * between(plant, -0.76f, 0.62f);
    point tip = in_frame(plant, polar(base, tip_heading, length * (curl ? 0.48f : 0.90f)));
    float bend = curl ? 2.52f : between(plant, 0.6f, 1.65f);
    point second = in_frame(plant, polar(tip, tip_heading + side * bend, 0.71f * length));
    shoot->steps = SHOOT_STEPS;
    shoot->width = parent->width * (curl ? 0.38f : 0.61f);
    shoot->start = reached(parent, knot) + (uint32_t)between(plant, 75.0f, 280.0f);
    shoot->end = shoot->start + (uint32_t)(980.0f + 5100.0f * length / plant->scale);
    for(unsigned index = 0; index <= shoot->steps; ++index) {
        shoot->knots[index] = cubic(base, first, second, tip, (float)index / (float)shoot->steps);
    }
    return shoot;
}

static void grow_vine(vine *plant)
{
    unsigned edge = (unsigned)between(plant, 0.0f, 4.0f);
    bool horizontal = edge < 2U;
    bool reverse = (edge % 2U) != 0U;
    float length = horizontal ? plant->width : plant->height;
    float span = horizontal ? plant->height : plant->width;
    float origin = between(plant, 0.15f, 0.85f);
    float lane = origin < 0.5f ? between(plant, 0.20f, 0.32f) : between(plant, 0.68f, 0.80f);
    float phase = between(plant, 0.0f, tau);
    float wave = between(plant, 0.14f, 0.22f);
    float turns = between(plant, 1.12f, 1.52f);

    stem *spine = &plant->stems[plant->stem_count++];
    spine->steps = SPINE_STEPS;
    spine->width = 0.013f * plant->scale;
    spine->start = 140U;
    spine->end = 9400U;
    for(unsigned index = 0; index <= spine->steps; ++index) {
        float progress = (float)index / (float)spine->steps;
        float angle = phase + turns * tau * progress;
        float along = length * (0.88f * progress + 0.09f * cosf(angle) * sinf(progress * 3.14159f));
        float across = span * (lane + (origin - lane) * (1.0f - progress) * (1.0f - progress) +
                               wave * sinf(angle) * sinf(progress * 1.5708f));
        if(reverse) along = length - along;
        spine->knots[index] = horizontal ? (point){along, across} : (point){across, along};
    }

    float side = between(plant, 0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f;
    for(unsigned index = 0; index < PRIMARY_SHOOTS; ++index) {
        unsigned knot = 15U + index * 10U + (unsigned)between(plant, 0.0f, 6.0f);
        stem *branch = fork_stem(plant, spine, knot, side, between(plant, 0.19f, 0.36f) * plant->scale, false);
        add_leaf(plant, spine, knot - 3U, -side, 0.059f * plant->scale);
        add_leaf(plant, spine, knot + 1U, side, 0.044f * plant->scale);
        add_leaf(plant, branch, 6U, side, 0.056f * plant->scale);
        add_leaf(plant, branch, 13U, -side, 0.050f * plant->scale);
        add_leaf(plant, branch, 24U, side, 0.047f * plant->scale);
        for(unsigned fork = 0; fork < 2U; ++fork) {
            float twig_side = fork == 0U ? -side : side;
            unsigned joint = 12U + 9U * fork + (unsigned)between(plant, 0.0f, 4.0f);
            stem *twig = fork_stem(plant, branch, joint, twig_side,
                                  between(plant, 0.085f, 0.155f) * plant->scale, false);
            add_leaf(plant, twig, 10U, -twig_side, 0.040f * plant->scale);
            add_leaf(plant, twig, 19U, twig_side, 0.036f * plant->scale);
            if(fork == index % 2U || between(plant, 0.0f, 1.0f) < 0.24f) add_flower(plant, twig);
        }
        if(index % 2U == 0U) {
            (void)fork_stem(plant, spine, knot + 1U, -side,
                            between(plant, 0.10f, 0.18f) * plant->scale, true);
        }
        side = -side;
    }
    add_leaf(plant, spine, 81U, side, 0.049f * plant->scale);
    add_flower(plant, spine);
}

static float progress_at(uint32_t now, uint32_t start, uint32_t duration)
{
    if(now <= start) return 0.0f;
    return fminf(1.0f, (float)(now - start) / (float)duration);
}

static lv_point_precise_t screen_point(point p)
{
    return (lv_point_precise_t){(int32_t)lroundf(p.x), (int32_t)lroundf(p.y)};
}

static void stroke(lv_layer_t *layer, point from, point to, float width, uint32_t colour)
{
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.p1 = screen_point(from);
    line.p2 = screen_point(to);
    line.width = (int32_t)fmaxf(1.0f, roundf(width));
    line.color = lv_color_hex(colour);
    line.round_start = 1;
    line.round_end = 1;
    lv_draw_line(layer, &line);
}

static void paint_stem(lv_layer_t *layer, const stem *shoot, uint32_t now)
{
    float grown = progress_at(now, shoot->start, shoot->end - shoot->start) * (float)shoot->steps;
    for(unsigned index = 0; index < shoot->steps && (float)index < grown; ++index) {
        point base = shoot->knots[index];
        point tip = mix(base, shoot->knots[index + 1U], fminf(1.0f, grown - (float)index));
        float width = shoot->width * (1.0f - 0.78f * (float)index / (float)shoot->steps);
        stroke(layer, base, tip, width, width >= 1.6f ? 0x63402e : 0x8c6446);
    }
    /* Paint the whole highlight after the bark so segment joints stay smooth. */
    for(unsigned index = 0; index < shoot->steps && (float)index < grown; ++index) {
        float width = shoot->width * (1.0f - 0.78f * (float)index / (float)shoot->steps);
        if(width < 1.6f) break;
        point base = shoot->knots[index];
        point tip = mix(base, shoot->knots[index + 1U], fminf(1.0f, grown - (float)index));
        float offset = width * 0.17f;
        base.x -= offset;
        base.y -= offset;
        tip.x -= offset;
        tip.y -= offset;
        stroke(layer, base, tip, width * 0.42f, width >= 3.0f ? 0xb48256 : 0x8c6446);
    }
}

static void facet(lv_layer_t *layer, point root, point left, point right, uint32_t colour)
{
    lv_draw_triangle_dsc_t triangle;
    lv_draw_triangle_dsc_init(&triangle);
    triangle.p[0] = screen_point(root);
    triangle.p[1] = screen_point(left);
    triangle.p[2] = screen_point(right);
    triangle.color = lv_color_hex(colour);
    lv_draw_triangle(layer, &triangle);
}

static point from_axes(point base, point axis, float along, float across)
{
    return (point){base.x + axis.x * along - axis.y * across,
                   base.y + axis.y * along + axis.x * across};
}

/* Two convex halves form a curved silhouette with a fold along the centre. */
static void paint_blade(lv_layer_t *layer, point base, point axis, float length,
                        float breadth, bool petal, uint32_t light, uint32_t shade)
{
    point tip = from_axes(base, axis, length, 0.0f);
    point middle = mix(base, tip, 0.48f);
    for(int side = -1; side <= 1; side += 2) {
        float wide = breadth * (float)side;
        point first = from_axes(base, axis, length * (petal ? 0.44f : 0.23f), wide);
        point second = from_axes(base, axis, length * (petal ? 0.85f : 0.56f), wide * 0.88f);
        point last = base;
        uint32_t colour = side < 0 ? light : shade;
        for(unsigned index = 1; index <= 6U; ++index) {
            point next = cubic(base, first, second, tip, (float)index / 6.0f);
            facet(layer, middle, last, next, colour);
            last = next;
        }
    }
}

static void paint_leaf(lv_layer_t *layer, const leaf *blade, uint32_t now)
{
    static const uint32_t light[] = {0x86a655, 0x68945b, 0x9eae68};
    static const uint32_t shade[] = {0x557745, 0x48774e, 0x688644};
    float open = progress_at(now, blade->start, 850U);
    if(open == 0.0f) return;
    float angle = blade->angle + 0.48f * (1.0f - open);
    point axis = {cosf(angle), sinf(angle)};
    float length = blade->length * open;
    float width = length * blade->breadth * (0.4f + 0.6f * open);
    point base = from_axes(blade->base, axis, 0.16f * length, 0.0f);
    stroke(layer, blade->base, base, length * 0.035f, 0x728044);
    paint_blade(layer, base, axis, length, width, false, light[blade->shade], shade[blade->shade]);
    stroke(layer, base, from_axes(base, axis, 0.89f * length, 0.0f), length * 0.020f, 0x9aa768);
    if(length >= 19.0f) {
        for(unsigned index = 1U; index <= 2U; ++index) {
            float along = length * (0.12f + 0.19f * (float)index);
            point vein = from_axes(base, axis, along, 0.0f);
            stroke(layer, vein, from_axes(base, axis, along + length * 0.12f, -0.42f * width), 1.0f, 0x879d60);
            stroke(layer, vein, from_axes(base, axis, along + length * 0.12f, 0.42f * width), 1.0f, 0x698951);
        }
    }
}

static void dot(lv_layer_t *layer, point center, float radius, uint32_t colour)
{
    lv_draw_rect_dsc_t disc;
    lv_draw_rect_dsc_init(&disc);
    disc.bg_color = lv_color_hex(colour);
    disc.radius = LV_RADIUS_CIRCLE;
    lv_area_t bounds = {(int32_t)lroundf(center.x - radius), (int32_t)lroundf(center.y - radius),
                        (int32_t)lroundf(center.x + radius), (int32_t)lroundf(center.y + radius)};
    lv_draw_rect(layer, &disc, &bounds);
}

static void paint_flower(lv_layer_t *layer, const flower *bloom, uint32_t now)
{
    float open = progress_at(now, bloom->start, 1080U);
    if(open == 0.0f) return;
    float radius = bloom->radius * (0.18f + 0.82f * open);
    for(unsigned index = 0; index < 5U; ++index) {
        float angle = bloom->angle + (float)index * tau / 5.0f + 0.32f * (1.0f - open);
        point direction_xy = {cosf(angle), sinf(angle)};
        point axis = {direction_xy.x, direction_xy.y * bloom->depth};
        float length = radius * (0.90f + 0.12f * sinf(3.2f * (float)index + bloom->angle));
        float breadth = radius * (0.26f + 0.47f * open);
        uint32_t light = bloom->red ? 0xe56967 : 0xfff8e8;
        uint32_t shade = bloom->red ? 0xa53647 : 0xd6c3b8;
        paint_blade(layer, bloom->base, axis, length, breadth, true, light, shade);
    }
    dot(layer, bloom->base, radius * 0.19f, bloom->red ? 0x7a352d : 0x9b7650);
    for(unsigned index = 0; index < 5U; ++index) {
        point pollen = polar(bloom->base, (float)index * tau / 5.0f, radius * 0.11f);
        dot(layer, pollen, radius * 0.044f, 0xe3b75c);
    }
}

static uint32_t growth_time(const vine *plant)
{
    return (uint32_t)((uint64_t)lv_tick_elaps(plant->started) * GROWTH_TIMELINE / plant->duration_ms);
}

static void splash_event(lv_event_t *event)
{
    vine *plant = lv_event_get_user_data(event);
    if(lv_event_get_code(event) == LV_EVENT_DELETE) {
        if(plant->timer != NULL) lv_timer_delete(plant->timer);
        free(plant);
        return;
    }
    lv_layer_t *layer = lv_event_get_layer(event);
    uint32_t now = growth_time(plant);
    for(size_t index = 0; index < plant->stem_count; ++index) paint_stem(layer, &plant->stems[index], now);
    for(size_t index = 0; index < plant->leaf_count; ++index) paint_leaf(layer, &plant->leaves[index], now);
    for(size_t index = 0; index < plant->flower_count; ++index) paint_flower(layer, &plant->flowers[index], now);
}

static void repaint(lv_timer_t *timer)
{
    lv_obj_t *art = lv_timer_get_user_data(timer);
    lv_obj_invalidate(art);
    vine *plant = lv_obj_get_user_data(art);
    if(growth_time(plant) >= LAST_BLOOM) lv_timer_pause(timer);
}

static int32_t title_width(const char *title, const lv_font_t *font)
{
    int32_t width = 0;
    for(size_t index = 0U; title[index] != '\0'; ++index) {
        width += lv_font_get_glyph_width(font, (uint32_t)(unsigned char)title[index],
                                         (uint32_t)(unsigned char)title[index + 1U]);
    }
    return width;
}

static void delete_wordmark_font(lv_event_t *event)
{
    lv_obj_t *label = lv_event_get_current_target_obj(event);
    lv_tiny_ttf_destroy(lv_obj_get_user_data(label));
    free(lv_event_get_user_data(event));
}

static void size_wordmark(lv_obj_t *label, int32_t available)
{
    static const char title[] = "WriterOS";
    lv_label_set_text_static(label, title);
    char *bytes;
    size_t length;
    writeros_error error;
    if(writeros_file_read(WRITEROS_FONT_DIR "/DejaVuSans.ttf", 2U * 1024U * 1024U, &bytes, &length, &error) == 0) {
        lv_font_t *font = lv_tiny_ttf_create_data_ex(bytes, length, 96, LV_FONT_KERNING_NORMAL, 32U);
        if(font != NULL) {
            int32_t width = title_width(title, font);
            if(width > available) lv_tiny_ttf_set_size(font, LV_MAX(1, 96 * available / width));
            lv_obj_set_style_text_font(label, font, 0);
            lv_obj_set_user_data(label, font);
            lv_obj_add_event_cb(label, delete_wordmark_font, LV_EVENT_DELETE, bytes);
            return;
        }
        free(bytes);
    }

    /* Keep the title readable if the shipped scalable font cannot be loaded. */
    lv_obj_set_style_text_font(label, &lv_font_montserrat_48, 0);
}

lv_obj_t *writeros_splash_create(lv_display_t *display, uint32_t seed, uint32_t duration_ms)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x303531), 0);
    lv_obj_set_style_bg_grad_color(screen, lv_color_hex(0x232925), 0);
    lv_obj_set_style_bg_grad_dir(screen, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(screen, false);

    lv_obj_t *paper = lv_obj_create(screen);
    lv_obj_remove_style_all(paper);
    int32_t width = lv_display_get_horizontal_resolution(display);
    int32_t height = lv_display_get_vertical_resolution(display);
    int32_t paper_width = width * 76 / 100;
    int32_t paper_height = height * 74 / 100;
    lv_obj_set_size(paper, paper_width, paper_height);
    lv_obj_set_scrollable(paper, false);
    lv_obj_set_style_bg_color(paper, lv_color_hex(0xfffdf6), 0);
    lv_obj_set_style_bg_opa(paper, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(paper, 5, 0);
    lv_obj_set_style_shadow_width(paper, 24, 0);
    lv_obj_set_style_shadow_opa(paper, LV_OPA_40, 0);
    lv_obj_set_pos(paper, (width - paper_width) / 2, (height - paper_height) / 2);

    /* Paint the lettering first so the vine can cross the glyphs as it grows. */
    lv_obj_t *wordmark = lv_label_create(paper);
    lv_obj_set_style_text_color(wordmark, lv_color_hex(0x222e27), 0);
    size_wordmark(wordmark, LV_MAX(1, paper_width - 32));
    lv_obj_center(wordmark);

    vine *plant = calloc(1, sizeof(*plant));
    if(plant != NULL) {
        plant->width = (float)paper_width;
        plant->height = (float)paper_height;
        plant->scale = fminf(plant->width, plant->height);
        plant->seed = seed == 0U ? 1U : seed;
        plant->duration_ms = duration_ms > 0U ? duration_ms : 1U;
        grow_vine(plant);

        /* Draw tasks use screen coordinates. The paper clips all of the artwork to its bounds. */
        float x = (float)((width - paper_width) / 2);
        float y = (float)((height - paper_height) / 2);
        for(size_t index = 0U; index < plant->stem_count; ++index) {
            stem *shoot = &plant->stems[index];
            for(unsigned knot = 0U; knot <= shoot->steps; ++knot) {
                shoot->knots[knot].x += x;
                shoot->knots[knot].y += y;
            }
        }
        for(size_t index = 0U; index < plant->leaf_count; ++index) {
            plant->leaves[index].base.x += x;
            plant->leaves[index].base.y += y;
        }
        for(size_t index = 0U; index < plant->flower_count; ++index) {
            plant->flowers[index].base.x += x;
            plant->flowers[index].base.y += y;
        }
        lv_obj_t *art = lv_obj_create(paper);
        lv_obj_remove_style_all(art);
        lv_obj_set_size(art, LV_PCT(100), LV_PCT(100));
        lv_obj_set_scrollable(art, false);
        lv_obj_center(art);
        lv_obj_set_user_data(art, plant);
        lv_obj_add_event_cb(art, splash_event, LV_EVENT_DRAW_MAIN, plant);
        lv_obj_add_event_cb(art, splash_event, LV_EVENT_DELETE, plant);
        plant->started = lv_tick_get();
        plant->timer = lv_timer_create(repaint, PAINT_INTERVAL_MS, art);
    }

    return screen;
}
