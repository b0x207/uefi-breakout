#ifndef COMMON_H_
#define COMMON_H_

#include <efi.h>
#include <wchar.h>

#include "../fonts/10x20.h"
#include "time.h"

#define BALL_COLOR COLOR_WHITE

void hcf();
void die(const wchar_t *msg, EFI_STATUS status);
void die_statusless(const wchar_t *msg);

float clamp_f(float min, float max, float value);

extern const struct bitmap_font font;

#endif // COMMON_H_
