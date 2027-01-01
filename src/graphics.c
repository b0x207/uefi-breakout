#include <efi.h>
#include <efierr.h>
#include <efilib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "common.h"
#include "efiprot.h"
#include "graphics.h"

static int graphics_glyph(
    unsigned char c,
    size_t x,
    size_t y,
    unsigned int scale,
    uint32_t color
);

/**
 * Sets the pixel located at (x, y) to the specified value
 */
static inline void graphics_set(size_t x, size_t y, uint32_t pixel);

GraphicsContext GRAPHICS_CONTEXT = {
    .gop = NULL,
    .back_fb = NULL,
    .stride = 0
};

EFI_STATUS graphics_acquire(EFI_GRAPHICS_OUTPUT_PROTOCOL **gop) {
    EFI_STATUS status;

    status = uefi_call_wrapper(
        gBS->LocateProtocol,
        3,
        &gEfiGraphicsOutputProtocolGuid,
        NULL,
        (void**) gop
    );
    if (EFI_ERROR(status))
        return status;

    // The only supported format is 32-bit BGR
    EFI_GRAPHICS_PIXEL_FORMAT format = (*gop)->Mode->Info->PixelFormat;
    if (format != PixelBlueGreenRedReserved8BitPerColor) {
        Print(
            L"[err] GOP presented an unsupported pixel format: number %d\n",
            format
        );
        return EFI_UNSUPPORTED;
    }

    EFI_PIXEL_BITMASK bitmask = (*gop)->Mode->Info->PixelInformation;
    Print(L"[dbg] Bitmask:\n");
    Print(L"[dbg] B: 0x%x\n", bitmask.BlueMask);
    Print(L"[dbg] G: 0x%x\n", bitmask.GreenMask);
    Print(L"[dbg] R: 0x%x\n", bitmask.RedMask);
    Print(L"[dbg] r: 0x%x\n", bitmask.ReservedMask);

    return EFI_SUCCESS;
}

EFI_STATUS graphics_allocate_backing(EFI_GRAPHICS_OUTPUT_PROTOCOL *gop) {
    if (!gop)
        return EFI_INVALID_PARAMETER;

    EFI_STATUS status = uefi_call_wrapper(
        gBS->AllocatePool,
        3,
        EfiBootServicesData,
        sizeof(PixelBGR)
            * gop->Mode->Info->HorizontalResolution
            * gop->Mode->Info->VerticalResolution,
        &GRAPHICS_CONTEXT.back_fb
    );
    if (EFI_ERROR(status))
        return status;

    return EFI_SUCCESS;
}

void graphics_set_context(EFI_GRAPHICS_OUTPUT_PROTOCOL *gop) {
    GRAPHICS_CONTEXT.gop = gop;
    GRAPHICS_CONTEXT.fb = gop->Mode->FrameBufferBase;
    GRAPHICS_CONTEXT.stride = gop->Mode->Info->PixelsPerScanLine;
    GRAPHICS_CONTEXT.width = gop->Mode->Info->HorizontalResolution;
    GRAPHICS_CONTEXT.height = gop->Mode->Info->VerticalResolution;

    if (gop->Mode->Info->PixelFormat != PixelBlueGreenRedReserved8BitPerColor)
        die_statusless(
            L"Attempted to set the graphics context with the wrong format"
        );
}

bool graphics_context_valid() {
    return GRAPHICS_CONTEXT.gop != NULL && GRAPHICS_CONTEXT.back_fb != NULL;
}

EFI_STATUS graphics_present() {
    if (!graphics_context_valid())
        die_statusless(L"Invalid/missing graphics context");

    EFI_STATUS status = uefi_call_wrapper(
        GRAPHICS_CONTEXT.gop->Blt,
        10,
        GRAPHICS_CONTEXT.gop,
        GRAPHICS_CONTEXT.back_fb,
        EfiBltBufferToVideo,
        0, 0, // The whole thing. If needed, implement damage tracking instead.
        0, 0,
        GRAPHICS_CONTEXT.width,
        GRAPHICS_CONTEXT.height,
        0
    );

    return status;
}

size_t graphics_width() {
    if (!graphics_context_valid())
        die_statusless(L"Invalid/missing graphics context");

    return GRAPHICS_CONTEXT.gop->Mode->Info->HorizontalResolution;
}

size_t graphics_height() {
    if (!graphics_context_valid())
        die_statusless(L"Invalid/missing graphics context");

    return GRAPHICS_CONTEXT.gop->Mode->Info->VerticalResolution;
}

static inline void graphics_set(size_t x, size_t y, uint32_t pixel) {
    uint32_t *p = (uint32_t *) GRAPHICS_CONTEXT.back_fb
                   + y * GRAPHICS_CONTEXT.stride
                   + x;
    *p = pixel;
}

void graphics_clear(uint32_t color) {
    uint32_t *p = (uint32_t *) GRAPHICS_CONTEXT.back_fb;
    size_t n = graphics_width() * graphics_height();
    for (size_t i = 0; i < n; i++)
        p[i] = color;
}

void graphics_rect(
    size_t x,
    size_t y,
    size_t width,
    size_t height,
    uint32_t color
) {
    for (int i = x; i < x + width; i++) {
        for (int j = y; j < y + height; j++) {
            graphics_set(i, j, color);
        }
    }
}

void graphics_text(
    size_t x,
    size_t y,
    unsigned char *text,
    unsigned int scale,
    uint32_t color
) {
    size_t len = AsciiStrLen(text);

    size_t offset = 0;
    for (size_t i = 0; i < len; i++) {
        char c = text[i];
        int advance = graphics_glyph(text[i], x + offset, y, scale, color);
        if (advance < 0)
            advance = font.Width;

        offset += advance;
    }
}

int graphics_glyph(
    unsigned char c,
    size_t x,
    size_t y,
    unsigned int scale,
    uint32_t color
) {
    size_t idx;
    for (idx = 0; idx < font.Chars; idx++) {
        if (font.Index[idx] == c)
            break;
    }
    if (idx == font.Chars) {
        Print(L"Failed to find corresponding glyph for '%c'!\n", c);
        return -1;
    }

    const size_t stride = (font.Width + 7) / 8;
    const uint8_t *g = font.Bitmap + idx * font.Height * stride;

    for (size_t row = 0; row < font.Height; row++) {
        for (size_t col = 0; col < font.Width; col++) {
            uint8_t byte = g[row * stride + (col / 8)];

            // Since we are drawing from left to right, we must also select the
            // bit starting from the MSB
            uint8_t bitmask = 0x80 >> (col % 8);

            if (byte & bitmask)
                graphics_rect(x + col * scale, y + row * scale, scale, scale,
                              color);
        }
    }

    return font.Widths[idx] * scale;
}
