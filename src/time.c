#include <efi.h>
#include <efierr.h>
#include <efilib.h>

#include "common.h"
#include "time.h"

static uint64_t ticks_per_ms;

uint64_t ticks_now() {
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t) hi << 32) | lo;
}

void calibrate_tsc() {
    uint64_t start = ticks_now();
    sleep(1000);
    ticks_per_ms = (ticks_now() - start) / 1000;
}

void sleep(uint64_t duration) {
    EFI_EVENT timer = NULL;
    EFI_STATUS status;

    status = uefi_call_wrapper(
        gBS->CreateEvent,
        5,
        EFI_EVENT_TIMER,
        TPL_NOTIFY,
        NULL,
        NULL,
        &timer
    );
    if (EFI_ERROR(status))
        die(L"Failed to create main graphics timer event!", status);

    status = uefi_call_wrapper(
        gBS->SetTimer,
        3,
        timer,
        TimerRelative,
        duration * DURATION_1MS
    );
    if (EFI_ERROR(status))
        die(L"Failed to set main graphics timer duration!", status);

    WaitForSingleEvent(timer, 0);
    uefi_call_wrapper(gBS->CloseEvent, 1, timer);
}

double get_delta(uint64_t *since, bool overwrite) {
    if (!since)
        die(L"Cannot call get_delta with NULL for since!", EFI_INVALID_PARAMETER);

    uint64_t now = ticks_now();
    double ms = (double)(now - *since) / (double)ticks_per_ms;

    if (overwrite)
        *since = now;

    return ms;
}
