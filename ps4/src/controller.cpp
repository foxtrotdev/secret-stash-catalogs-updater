#include <string.h>
#include <orbis/libkernel.h>
#include "controller.h"

static uint64_t ctrl_now_ms(void)
{
    static uint64_t freq = 0;
    if (freq == 0) freq = sceKernelGetProcessTimeCounterFrequency();
    uint64_t cnt = sceKernelGetProcessTimeCounter();
    if (freq == 0) return cnt;
    return (cnt / freq) * 1000ull + ((cnt % freq) * 1000ull) / freq;
}

Controller::Controller()
{
    pad = -1;
    userID = -1;
    buttons = 0;
    prevButtons = 0;
    repeatAtMs = 0;
    heldMask = 0;
    memset(&padData, 0, sizeof(padData));
}

bool Controller::Init(int controllerUserID)
{
    if (scePadInit() != 0) return false;

    if (controllerUserID < 0) {
        OrbisUserServiceInitializeParams param;
        memset(&param, 0, sizeof(param));
        param.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
        if (sceUserServiceInitialize(&param) < 0) {
            /* keep going: user id may still resolve below */
        }
        if (sceUserServiceGetInitialUser(&userID) < 0) userID = -1;
    } else {
        userID = controllerUserID;
    }

    int candidates[5];
    int count = 0;
    if (userID >= 0) candidates[count++] = userID;
    for (int i = 0; i < 4 && count < 5; ++i)
        if (i != userID) candidates[count++] = i;

    for (int i = 0; i < count && pad < 0; ++i) {
        pad = scePadOpen(candidates[i], 0, 0, NULL);
        if (pad >= 0) userID = candidates[i];
    }
    return pad >= 0;
}

void Controller::Poll()
{
    prevButtons = buttons;
    if (pad < 0) {
        buttons = 0;
        return;
    }
    memset(&padData, 0, sizeof(padData));
    if (scePadReadState(pad, &padData) < 0) {
        buttons = 0;
        return;
    }
    buttons = padData.buttons;
}

bool Controller::Pressed(uint32_t mask) const
{
    return (buttons & mask) != 0 && (prevButtons & mask) == 0;
}

bool Controller::Held(uint32_t mask) const
{
    return (buttons & mask) != 0;
}

/* Edge fires immediately; holding repeats after 400ms, every 80ms. */
bool Controller::Repeat(uint32_t mask)
{
    if ((buttons & mask) == 0) {
        if (heldMask == mask) heldMask = 0;
        return false;
    }
    uint64_t now = ctrl_now_ms();
    if ((prevButtons & mask) == 0 || heldMask != mask) {
        heldMask = mask;
        repeatAtMs = now + 400;
        return true;
    }
    if (now >= repeatAtMs) {
        repeatAtMs = now + 80;
        return true;
    }
    return false;
}
