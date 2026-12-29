#ifndef SSCU_CONTROLLER_H
#define SSCU_CONTROLLER_H

#include <stdint.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>

class Controller {
    int pad;
    int userID;
    uint32_t buttons;
    uint32_t prevButtons;
    uint64_t repeatAtMs;
    uint32_t heldMask;
    OrbisPadData padData;

public:
    Controller();
    bool Init(int controllerUserID);
    void Poll();
    bool Pressed(uint32_t mask) const;
    bool Held(uint32_t mask) const;
    bool Repeat(uint32_t mask);
};

#endif
