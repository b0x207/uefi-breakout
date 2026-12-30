#ifndef _PADDLE_H_
#define _PADDLE_H_

#include <stdbool.h>

typedef struct {
    float top;
    float left;
    float width;
    float height;
} bbox_t;

typedef struct {
    bbox_t box;
} paddle_t;

paddle_t paddle_new(float left, float top, float width, float height);

#define OVERLAP_X (1u << 0)
#define OVERLAP_Y (1u << 1)

/**
 * Test for overlap between two bounding boxes.
 *
 * Returns a bitmask of OVERLAP_X / OVERLAP_Y indicating which axes overlap.
*/
unsigned int overlaps(bbox_t *a, bbox_t *b);

#endif // _PADDLE_H_
