#include <efi.h>
#include <efierr.h>
#include <efilib.h>
#include <stdbool.h>
#include <sys/types.h>
#include <wchar.h>
#include <xmmintrin.h>

#include "common.h"
#include "graphics.h"
#include "paddle.h"
#include "rand.h"
#include "time.h"
#include "x86_64/efibind.h"

#define STATUS_N_SET 35
#define STATUS_N_CLEAR 8

void print_efi_info();
void set_debug_marker(EFI_HANDLE image_handle);
EFI_STATUS read_key(EFI_INPUT_KEY *key);
EFI_STATUS check_key(EFI_INPUT_KEY *key, bool clear_on_exist);
void main_loop();
void EFIAPI timer_callback(EFI_EVENT event, void *context);
bool ball_scored(bbox_t *ball, size_t width);
void draw_scores(int left, int right, size_t width, size_t height);

void handle_movement(int *left, int *right);
void render(
    int *left_score,
    int *right_score,
    size_t width,
    size_t height,
    bbox_t *ball,
    paddle_t *paddle_left,
    paddle_t *paddle_right,
    double *fps_accum,
    int *fps,
    uint64_t *frames
);

static void init_sse();

EFI_STATUS EFIAPI efi_main(
    EFI_HANDLE image_handle,
    EFI_SYSTEM_TABLE *system_table
) {
    InitializeLib(image_handle, system_table);
    set_debug_marker(image_handle);
    print_efi_info();
    init_sse();

    EFI_STATUS status;
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop;
    status = graphics_acquire(&gop);
    if (EFI_ERROR(status))
        die(L"Failed to setup GOP!", status);

    status = graphics_allocate_backing(gop);
    if (EFI_ERROR(status))
        die(L"Failed to allocate graphics backing!", status);

    graphics_set_context(gop);

    Print(
        L"Graphics Initialized: %upx by %upx display\n",
        graphics_width(),
        graphics_height()
    );

    Print(L"Calibrating the TSC...");
    calibrate_tsc();
    Print(L" done\n");

    main_loop();

    EFI_INPUT_KEY key;
    status = read_key(&key);
    if (EFI_ERROR(status))
        die(L"Failed to read key!", status);

    uefi_call_wrapper(gRT->ResetSystem, 4, EfiResetWarm, 0, NULL);

    return EFI_SUCCESS;
}

void main_loop() {
    int BALL_SPEED = 7;
    int BALL_MIN = 5;
    size_t width = graphics_width();
    size_t height = graphics_height();
    size_t size = height * 0.03;
    size_t paddle_width = 30;
    size_t paddle_size = height * 0.2;
    size_t paddle_offset = 50;
    float paddle_start_top = (float) height / 2 - (float) paddle_size / 2;
    int left_score = 0;
    int right_score = 0;

    seed_rand(ticks_now());

    bbox_t ball = {
        .left = (float) width / 2 - (float) size / 2,
        .top = (float) height / 2 - (float) size / 2,
        .width = size,
        .height = size,
    };
    float vx = rand_range(-BALL_SPEED, BALL_SPEED, BALL_MIN, -BALL_MIN);
    float vy = rand_range(-BALL_SPEED, BALL_SPEED, BALL_MIN, -BALL_MIN);

    paddle_t paddle_left = paddle_new(
        paddle_offset,
        paddle_start_top,
        paddle_width,
        paddle_size
    );
    paddle_t paddle_right = paddle_new(
        width - paddle_offset - paddle_width,
        paddle_start_top,
        paddle_width,
        paddle_size
    );
    int paddle_left_move = 0;
    int paddle_right_move = 0;
    float PADDLE_SPEED = (float) height / 100;

    EFI_STATUS status;

    uint64_t last_tick = ticks_now();
    uint64_t frames = 0;
    double fps_accum = 0;
    int fps = 60;

    while (left_score < 10 && right_score < 10) {
        double dt = (float) (get_delta(&last_tick, false) / 16.6667);
        frames++;
        fps_accum += get_delta(&last_tick, true);

        handle_movement(&paddle_left_move, &paddle_right_move);
        paddle_left.box.top = clamp_f(
            0, height - paddle_size,
            paddle_left.box.top + (float) paddle_left_move * PADDLE_SPEED * dt
        );
        paddle_right.box.top = clamp_f(
            0, height - paddle_size,
            paddle_right.box.top + (float) paddle_right_move * PADDLE_SPEED * dt
        );

        render(
            &left_score, &right_score,
            width, height,
            &ball, &paddle_left, &paddle_right,
            &fps_accum, &fps, &frames
        );

        ball.left += vx * dt;
        ball.top += vy * dt;

        if (ball_scored(&ball, width)) {
            left_score += ball.left > ((float) width / 2);
            right_score += ball.left < ((float) width / 2);

            ball.left = ((float) width / 2) - (ball.width / 2);
            ball.top = ((float) height / 2) - (ball.height / 2);

            vx = rand_range(-BALL_SPEED, BALL_SPEED, BALL_MIN, -BALL_MIN);
            vy = rand_range(-BALL_SPEED, BALL_SPEED, BALL_MIN, -BALL_MIN);
        }

        // Basic walls
        if (ball.top + size >= height || ball.top <= 0) {
            ball.top = ball.top <= 0 ? 0 : height - size;
            vy *= -1;
        }

        // Paddles
        unsigned int left_overlap = overlaps(&ball, &paddle_left.box);
        unsigned int right_overlap = overlaps(&ball, &paddle_right.box);
        unsigned int left_hit =
            (left_overlap & OVERLAP_X) && (left_overlap & OVERLAP_Y);
        unsigned int right_hit =
            (right_overlap & OVERLAP_X) && (right_overlap & OVERLAP_Y);
        int collision = left_hit || right_hit;

        if (collision) {
            vx *= -1;
            vy *= -1;
        }

        status = graphics_present();
        if (EFI_ERROR(status))
            die(L"Fatal error! Could not present frame!", status);

        uint64_t time = get_delta(&last_tick, false);
        if (time - last_tick < 17)
            sleep(time - last_tick);
    }

    // Do a final render for the win/lose scores
    render(
        &left_score, &right_score,
        width, height,
        &ball, &paddle_left, &paddle_right,
        &fps_accum, &fps, &frames
    );

    unsigned char restart_msg[] = "Play again? Press any key to restart";
    graphics_text(
        (width / 2) - (font.Width * 2 * sizeof(restart_msg) / 2),
        height - font.Height * 2,
        restart_msg,
        2,
        COLOR_LIGHT_BLUE
    );
    graphics_present();
}

void handle_movement(int *left, int *right) {
    EFI_INPUT_KEY key;
    EFI_STATUS status = check_key(&key, true);
    if (status != EFI_NOT_READY && EFI_ERROR(status))
        die(L"Failed to check key state!", status);

    if (status != EFI_NOT_READY) {
        switch (key.UnicodeChar) {
            case L'q':
                *left = -1;
                break;
            case L'e':
                *left = 1;
                break;
            case L'w':
                *left = 0;
                break;
            case L'i':
                *right = -1;
                break;
            case L'p':
                *right = 1;
                break;
            case L'o':
                *right = 0;
                break;
        }
    }
}

void render(
    int *left_score,
    int *right_score,
    size_t width,
    size_t height,
    bbox_t *ball,
    paddle_t *paddle_left,
    paddle_t *paddle_right,
    double *fps_accum,
    int *fps,
    uint64_t *frames
) {
    graphics_clear(COLOR_BLACK);
    draw_scores(*left_score, *right_score, width, height);
    if (*fps_accum >= 500.0) {
        *fps = (int)(*frames * 1000.0 / *fps_accum);
        *frames = 0;
        *fps_accum = 0.0;
    }

#ifdef ENABLE_FPS_DISPLAY
    unsigned char msg[16];
    AsciiSPrint(msg, sizeof(msg), (const CHAR8*) "FPS: %d", *fps);
    graphics_text(0, 0, msg, 1, COLOR_GREEN);
#endif

    graphics_rect((size_t) ball->left, (size_t) ball->top,
                  (size_t) ball->width, (size_t) ball->height, BALL_COLOR);
    graphics_rect(
        (size_t) paddle_left->box.left,
        (size_t) paddle_left->box.top,
        paddle_left->box.width,
        paddle_left->box.height,
        COLOR_WHITE
    );
    graphics_rect(
        (size_t) paddle_right->box.left,
        (size_t) paddle_right->box.top,
        paddle_right->box.width,
        paddle_right->box.height,
        COLOR_WHITE
    );
}

static void init_sse() {
    // Ensure that the host actually supports SSE. This should be the case,
    // however, if the CFLAGS have been modified, a build might not target a
    // valid system.
    volatile uint32_t edx;
    __asm__ volatile(
        "mov 0x1, %%eax  \n\t"
        "cpuid           \n\t"
        "mov %%edx, %0     \n\t"
        : "=r" (edx) : : "eax", "ebx", "ecx", "edx"
    );
    if (edx & 1<<25)
        die_statusless(L"This CPU does not support SSE!");

    // Read Vol 3A Ch. 2 pg. 15 for more info on the control register layouts
    volatile uint64_t cr0;
    __asm__ volatile("mov %%cr0, %0" : "=r" (cr0));
    cr0 &= 0xFFFFFFFFFFFFFFFB; // Disable emulation of x87 instructions
    cr0 |= 0x2;                // Enable coprocessor monitoring
    __asm__ volatile("mov %0, %%cr0" : : "r" (cr0));

    // Really make sure or crash now
    __m128 a = _mm_set_ps(1.0f, 2.0f, 3.0f, 4.0f);
    __m128 b = _mm_set_ps(1.0f, 2.0f, 3.0f, 4.0f);
    __m128 c = _mm_add_ps(a, b);
}

#ifdef DEBUG_ENABLED
void set_debug_marker(EFI_HANDLE image_handle) {
    EFI_LOADED_IMAGE *loaded_image = NULL;
    EFI_GUID guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;

    EFI_STATUS status = uefi_call_wrapper(
        gBS->HandleProtocol,
        3,
        image_handle,
        &guid,
        (void**) &loaded_image
    );

    if (EFI_ERROR(status))
        die(L"Failed to acquire image handle for debugging", status);

    Print(
        L"[dbg] Setting image base at 0x10008 to %p\n",
        loaded_image->ImageBase
    );
    // Set a basic marker for debugging to pick up
    volatile uint64_t *marker_ptr = (uint64_t*)0x10000;
    volatile uint64_t *image_base_ptr = (uint64_t*)0x10008;
    *image_base_ptr = (uint64_t)loaded_image->ImageBase;
    *marker_ptr = 0xDEADBEEF;
}
#else
void set_debug_marker(EFI_HANDLE image_handle) {}
#endif

void hcf() {
    if (!graphics_context_valid())
        Print(L"Entering halt & catch fire...\n");
    while(1);
}

void die(const wchar_t *msg, EFI_STATUS status) {
    Print(L"%s ERR: %r\n", msg, status);

#ifdef QUICK_DIE
    uefi_call_wrapper(
        gRT->ResetSystem,
        4,
        EfiResetShutdown,
        EFI_SUCCESS,
        0,
        NULL
    );
#endif

    hcf();
}

void die_statusless(const wchar_t *msg) {
    Print(L"%s\n", msg);

#ifdef QUICK_DIE
    uefi_call_wrapper(
        gRT->ResetSystem,
        4,
        EfiResetShutdown,
        EFI_SUCCESS,
        0,
        NULL
    );
#endif

    hcf();
}

void print_efi_info() {
    Print(
        L"Running on UEFI from %s at revision 0x%x\n",
        gST->FirmwareVendor,
        gST->FirmwareRevision
    );
}

/**
 * Read a single key.
 *
 * Note: there is no timeout.
 *
 * @returns EFI_SUCCESS unless there is an error in which case, the error is
 * returned to the caller.
 */
EFI_STATUS read_key(EFI_INPUT_KEY *key) {
    EFI_STATUS status;

    status = WaitForSingleEvent(gST->ConIn->WaitForKey, 0);
    if (EFI_ERROR(status))
        return status;

    status = uefi_call_wrapper(gST->ConIn->ReadKeyStroke, 2, gST->ConIn, key);

    return status;
}

/**
 * Check if any particular key is being pressed.
 *
 * If there is data, `key` will be set to it. If `clear_on_exist` is also true,
 * then the input device will be reset.
 *
 * @retval EFI_SUCCESS Success
 * @retval EFI_NOT_READY No key has been pressed yet
 * @retval * A forwarded error
 */
EFI_STATUS check_key(EFI_INPUT_KEY *key, bool clear_on_exist) {
    EFI_STATUS status = EFI_SUCCESS;

    status = uefi_call_wrapper(gBS->CheckEvent, 1, gST->ConIn->WaitForKey);
    if (status != EFI_SUCCESS)
        return status;

    status = uefi_call_wrapper(gST->ConIn->ReadKeyStroke, 2, gST->ConIn, key);
    if (status != EFI_SUCCESS)
        return status;

    status = uefi_call_wrapper(gST->ConIn->Reset, 2, gST->ConIn, false);

    return status;
}

float clamp_f(float min, float max, float value) {
    if (value < min)
        value = min;
    else if (value > max)
        value = max;
    return value;
}

bool ball_scored(bbox_t *ball, size_t width) {
    return ball->left <= 0 || ball->left + ball->width >= width;
}

void draw_scores(int left, int right, size_t width, size_t height) {
    size_t font_scale = 15;
    size_t y = (height / 2) - (font.Height * font_scale / 2);
    size_t left_x = (width / 4) - (font.Width * font_scale / 2);
    size_t right_x = (3 * width / 4) - (font.Width * font_scale / 2);

    uint32_t left_color = COLOR_WHITE;
    uint32_t right_color = COLOR_WHITE;

    char *scores[] = {
        "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
        "W", "L"
    };

    if (left < 0) left = 0;
    if (right < 0) right = 0;

    if (left > 9) {
        left = 10;
        right = 11;
        left_color = COLOR_GREEN;
        right_color = COLOR_RED;
    } else if (right > 9) {
        right = 10;
        left = 11;
        right_color = COLOR_GREEN;
        left_color = COLOR_RED;
    }

    graphics_text(left_x, y, (unsigned char *) scores[left], font_scale,
                  left_color);
    graphics_text(right_x, y, (unsigned char *) scores[right], font_scale,
                  right_color);
}
