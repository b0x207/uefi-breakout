#include "paddle.h"

paddle_t paddle_new(float left, float top, float width, float height) {
    return (paddle_t) {
        .box = {
            .left = left,
            .top = top,
            .width = width,
            .height = height,
        }
    };
}

unsigned int overlaps(bbox_t *a, bbox_t *b) {
    unsigned int r = 0;

    if (a->left < b->left + b->width && a->left + a->width > b->left)
        r |= OVERLAP_X;
    if (a->top < b->top + b->height && a->top + a->height > b->top)
        r |= OVERLAP_Y;

    return r;
}
